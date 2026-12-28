#include "usb_dev.h"

#include <string.h>

#include "config.h"
#include "ring.h"
#include "uid.h"
#include "usb_hw.h"

/* Standard requests (USB 2.0, table 9-4) */
#define REQ_GET_STATUS 0u
#define REQ_CLEAR_FEATURE 1u
#define REQ_SET_FEATURE 3u
#define REQ_SET_ADDRESS 5u
#define REQ_GET_DESCRIPTOR 6u
#define REQ_GET_CONFIGURATION 8u
#define REQ_SET_CONFIGURATION 9u
#define REQ_GET_INTERFACE 10u
#define REQ_SET_INTERFACE 11u

/* CDC PSTN requests */
#define CDC_SET_LINE_CODING 0x20u
#define CDC_GET_LINE_CODING 0x21u
#define CDC_SET_CONTROL_LINE_STATE 0x22u
#define CDC_SEND_BREAK 0x23u

#define DESC_DEVICE 1u
#define DESC_CONFIGURATION 2u
#define DESC_STRING 3u

#define TYPE_MASK 0x60u
#define TYPE_STANDARD 0x00u
#define TYPE_CLASS 0x20u
#define RECIPIENT_MASK 0x1Fu
#define RECIPIENT_DEVICE 0u
#define RECIPIENT_INTERFACE 1u
#define RECIPIENT_ENDPOINT 2u

#define EP_DATA_OUT 0x01u
#define EP_DATA_IN 0x81u
#define EP_NOTIFY_IN 0x82u

#define LINE_CODING_SIZE 7u

#define LO(x) ((uint8_t)((x)&0xFFu))
#define HI(x) ((uint8_t)(((x) >> 8) & 0xFFu))

static const uint8_t s_device_descriptor[18] = {
    18,          DESC_DEVICE,
    0x00,        0x02,                /* USB 2.0 */
    0xEF,        0x02,         0x01,  /* composite, uses an interface association */
    USB_PACKET_SIZE,
    LO(USB_VID), HI(USB_VID),
    LO(USB_PID), HI(USB_PID),
    (uint8_t)((FW_VERSION_MINOR << 4) | FW_VERSION_PATCH), FW_VERSION_MAJOR,
    1,           2,            3,     /* manufacturer, product, serial number */
    1,
};

#define CONFIG_SIZE 75u

static const uint8_t s_config_descriptor[CONFIG_SIZE] = {
    9, DESC_CONFIGURATION, CONFIG_SIZE, 0, 2, 1, 0, 0x80, 50, /* bus powered, 100 mA */

    8, 11, 0, 2, 0x02, 0x02, 0x00, 0, /* association: interfaces 0 and 1 */

    9, 4, 0, 0, 1, 0x02, 0x02, 0x00, 0, /* control interface, ACM */
    5, 0x24, 0x00, 0x10, 0x01,          /* CDC 1.10 */
    5, 0x24, 0x01, 0x00, 1,             /* no call management */
    4, 0x24, 0x02, 0x02,                /* line coding and control lines */
    5, 0x24, 0x06, 0, 1,                /* union of interfaces 0 and 1 */
    7, 5, EP_NOTIFY_IN, 0x03, USB_NOTIFY_SIZE, 0, 255,

    9, 4, 1, 0, 2, 0x0A, 0x00, 0x00, 0, /* data interface */
    7, 5, EP_DATA_OUT, 0x02, USB_PACKET_SIZE, 0, 0,
    7, 5, EP_DATA_IN, 0x02, USB_PACKET_SIZE, 0, 0,
};

typedef enum { CTRL_IDLE, CTRL_DATA_IN, CTRL_DATA_OUT, CTRL_STATUS_IN, CTRL_STATUS_OUT } ctrl_t;

static struct {
    ctrl_t stage;
    const uint8_t *data;
    size_t remaining;
    bool zero_packet; /* a short transfer that ends on a full packet */
    uint8_t new_address;
    uint8_t reply[64];
} s_ctrl;

static volatile usb_state_t s_state = USB_DETACHED;
static volatile bool s_suspended;
static volatile bool s_dtr;
static uint8_t s_configuration;

/* 115200 baud, 1 stop bit, no parity, 8 bits. Stored for the host, no effect. */
static uint8_t s_line_coding[LINE_CODING_SIZE] = {0x00, 0xC2, 0x01, 0x00, 0, 0, 8};

static uint8_t s_rx_data[256];
static uint8_t s_tx_data[1024];
static ring_t s_rx = RING_INIT(s_rx_data);
static ring_t s_tx = RING_INIT(s_tx_data);
static volatile bool s_rx_waiting; /* packet left in the hardware: queue full */
static volatile bool s_tx_busy;
static bool s_tx_full_packet;

/* ---- Control transfers ------------------------------------------------- */

static void ctrl_stall(void)
{
    s_ctrl.stage = CTRL_IDLE;
    usb_hw_stall_control();
}

static void ctrl_send_next(void)
{
    size_t n = (s_ctrl.remaining < USB_PACKET_SIZE) ? s_ctrl.remaining : USB_PACKET_SIZE;
    usb_hw_send(EP_CONTROL, s_ctrl.data, n);
    s_ctrl.data += n;
    s_ctrl.remaining -= n;
}

static void ctrl_reply(const uint8_t *data, size_t length, uint16_t requested)
{
    s_ctrl.data = data;
    s_ctrl.remaining = (length < requested) ? length : requested;
    s_ctrl.zero_packet = (length < requested) && ((length % USB_PACKET_SIZE) == 0u);
    s_ctrl.stage = CTRL_DATA_IN;
    /* The host may end the transfer early with its status packet. */
    usb_hw_arm_receive(EP_CONTROL);
    ctrl_send_next();
}

static void ctrl_acknowledge(void)
{
    s_ctrl.stage = CTRL_STATUS_IN;
    usb_hw_send(EP_CONTROL, NULL, 0u);
}

static size_t string_descriptor(uint8_t index)
{
    char serial[UID_STRING_SIZE];
    const char *text;
    uint8_t *out = s_ctrl.reply;

    switch (index) {
    case 0:
        out[2] = 0x09; /* English (United States) */
        out[3] = 0x04;
        out[0] = 4;
        out[1] = DESC_STRING;
        return 4u;
    case 1:
        text = USB_MANUFACTURER;
        break;
    case 2:
        text = USB_PRODUCT;
        break;
    case 3:
        uid_string(serial);
        text = serial;
        break;
    default:
        return 0u;
    }

    size_t length = 2u;
    for (; (*text != '\0') && (length < (sizeof s_ctrl.reply - 1u)); text++) {
        out[length++] = (uint8_t)*text;
        out[length++] = 0;
    }
    out[0] = (uint8_t)length;
    out[1] = DESC_STRING;
    return length;
}

static void get_descriptor(uint16_t value, uint16_t requested)
{
    size_t length;
    switch (value >> 8) {
    case DESC_DEVICE:
        ctrl_reply(s_device_descriptor, sizeof s_device_descriptor, requested);
        break;
    case DESC_CONFIGURATION:
        ctrl_reply(s_config_descriptor, sizeof s_config_descriptor, requested);
        break;
    case DESC_STRING:
        length = string_descriptor(LO(value));
        if (length > 0u) {
            ctrl_reply(s_ctrl.reply, length, requested);
        } else {
            ctrl_stall();
        }
        break;
    default:
        /* Includes the device qualifier: this device is full speed only. */
        ctrl_stall();
        break;
    }
}

static void reset_serial(void)
{
    s_dtr = false;
    s_rx_waiting = false;
    s_tx_busy = false;
    s_tx_full_packet = false;
}

static void set_configuration(uint16_t value)
{
    if ((value > 1u) || (s_state < USB_ADDRESSED)) {
        ctrl_stall();
        return;
    }
    reset_serial();
    s_configuration = (uint8_t)value;
    if (value == 1u) {
        usb_hw_open_endpoints();
        s_state = USB_CONFIGURED;
    } else {
        usb_hw_close_endpoints();
        s_state = USB_ADDRESSED;
    }
    ctrl_acknowledge();
}

static bool endpoint_exists(uint16_t index)
{
    return (index == EP_DATA_OUT) || (index == EP_DATA_IN) || (index == EP_NOTIFY_IN);
}

static void endpoint_feature(uint16_t feature, uint16_t index, bool set)
{
    if ((feature != 0u) || (s_state != USB_CONFIGURED) || !endpoint_exists(index)) {
        ctrl_stall();
        return;
    }
    usb_hw_halt((uint8_t)index, set);
    /* Whatever was in flight is void. While halted the endpoint counts as
       busy, otherwise the next transfer would end the halt. */
    if (index == EP_DATA_IN) {
        s_tx_busy = set;
    } else if (index == EP_DATA_OUT) {
        s_rx_waiting = false;
    } else {
        /* The notification endpoint is never used. */
    }
    ctrl_acknowledge();
}

static void standard_request(const uint8_t *p, uint16_t value, uint16_t index, uint16_t length)
{
    uint8_t recipient = p[0] & RECIPIENT_MASK;

    switch (p[1]) {
    case REQ_GET_DESCRIPTOR:
        get_descriptor(value, length);
        break;
    case REQ_SET_ADDRESS:
        /* The status stage still uses the old address. */
        s_ctrl.new_address = (uint8_t)(value & 0x7Fu);
        ctrl_acknowledge();
        break;
    case REQ_GET_CONFIGURATION:
        ctrl_reply(&s_configuration, 1u, length);
        break;
    case REQ_SET_CONFIGURATION:
        set_configuration(value);
        break;
    case REQ_GET_STATUS:
        s_ctrl.reply[0] = 0u;
        s_ctrl.reply[1] = 0u;
        if (recipient == RECIPIENT_ENDPOINT) {
            if ((index & 0x7Fu) != 0u) {
                if ((s_state != USB_CONFIGURED) || !endpoint_exists(index)) {
                    ctrl_stall();
                    break;
                }
                s_ctrl.reply[0] = usb_hw_halted((uint8_t)index) ? 1u : 0u;
            }
        }
        ctrl_reply(s_ctrl.reply, 2u, length);
        break;
    case REQ_CLEAR_FEATURE:
    case REQ_SET_FEATURE:
        if (recipient == RECIPIENT_ENDPOINT) {
            endpoint_feature(value, index, p[1] == REQ_SET_FEATURE);
        } else {
            ctrl_stall(); /* remote wake-up is not supported */
        }
        break;
    case REQ_GET_INTERFACE:
        s_ctrl.reply[0] = 0u;
        ctrl_reply(s_ctrl.reply, 1u, length);
        break;
    case REQ_SET_INTERFACE:
        if ((value == 0u) && (index < 2u) && (s_state == USB_CONFIGURED)) {
            ctrl_acknowledge();
        } else {
            ctrl_stall();
        }
        break;
    default:
        ctrl_stall();
        break;
    }
}

static void class_request(const uint8_t *p, uint16_t value, uint16_t index, uint16_t length)
{
    if (((p[0] & RECIPIENT_MASK) != RECIPIENT_INTERFACE) || (index != 0u)) {
        ctrl_stall();
        return;
    }
    switch (p[1]) {
    case CDC_SET_LINE_CODING:
        if (length == LINE_CODING_SIZE) {
            s_ctrl.stage = CTRL_DATA_OUT;
            usb_hw_arm_receive(EP_CONTROL);
        } else {
            ctrl_stall();
        }
        break;
    case CDC_GET_LINE_CODING:
        ctrl_reply(s_line_coding, LINE_CODING_SIZE, length);
        break;
    case CDC_SET_CONTROL_LINE_STATE:
        s_dtr = (value & 1u) != 0u;
        ctrl_acknowledge();
        break;
    case CDC_SEND_BREAK:
        ctrl_acknowledge();
        break;
    default:
        ctrl_stall();
        break;
    }
}

void usb_dev_on_setup(const uint8_t packet[8])
{
    uint16_t value = (uint16_t)(packet[2] | (packet[3] << 8));
    uint16_t index = (uint16_t)(packet[4] | (packet[5] << 8));
    uint16_t length = (uint16_t)(packet[6] | (packet[7] << 8));

    /* A new SETUP cancels whatever was going on. */
    s_ctrl.stage = CTRL_IDLE;
    s_ctrl.new_address = 0u;

    switch (packet[0] & TYPE_MASK) {
    case TYPE_STANDARD:
        standard_request(packet, value, index, length);
        break;
    case TYPE_CLASS:
        class_request(packet, value, index, length);
        break;
    default:
        ctrl_stall();
        break;
    }
}

static void ctrl_sent(void)
{
    if (s_ctrl.stage == CTRL_DATA_IN) {
        if (s_ctrl.remaining > 0u) {
            ctrl_send_next();
        } else if (s_ctrl.zero_packet) {
            s_ctrl.zero_packet = false;
            ctrl_send_next();
        } else {
            s_ctrl.stage = CTRL_STATUS_OUT;
        }
    } else if (s_ctrl.stage == CTRL_STATUS_IN) {
        if (s_ctrl.new_address != 0u) {
            usb_hw_set_address(s_ctrl.new_address);
            s_state = USB_ADDRESSED;
            s_ctrl.new_address = 0u;
        }
        s_ctrl.stage = CTRL_IDLE;
        usb_hw_arm_receive(EP_CONTROL);
    } else {
        /* Nothing to do: the transfer was cancelled by a new SETUP. */
    }
}

static void ctrl_received(void)
{
    if (s_ctrl.stage == CTRL_DATA_OUT) {
        uint8_t data[LINE_CODING_SIZE];
        if (usb_hw_receive(EP_CONTROL, data, sizeof data) == LINE_CODING_SIZE) {
            (void)memcpy(s_line_coding, data, sizeof data);
            ctrl_acknowledge();
        } else {
            ctrl_stall();
        }
    } else {
        /* Status stage of an IN transfer. */
        s_ctrl.stage = CTRL_IDLE;
        usb_hw_arm_receive(EP_CONTROL);
    }
}

/* ---- Serial port ------------------------------------------------------- */

/* Starts the next packet if none is in flight. Interrupt or locked context. */
static void serial_send_next(void)
{
    uint8_t packet[USB_PACKET_SIZE];
    size_t n = 0u;

    if (s_tx_busy || (s_state != USB_CONFIGURED)) {
        return;
    }
    while ((n < sizeof packet) && ring_get(&s_tx, &packet[n])) {
        n++;
    }
    /* After a full packet the host waits for more until a short one arrives. */
    if ((n > 0u) || s_tx_full_packet) {
        s_tx_full_packet = (n == sizeof packet);
        s_tx_busy = true;
        usb_hw_send(EP_DATA, packet, n);
    }
}

/* Moves a packet to the queue, or leaves it in the hardware, which then
   refuses further data: flow control without loss. */
static void serial_take_packet(void)
{
    uint8_t packet[USB_PACKET_SIZE];

    if (ring_free(&s_rx) < USB_PACKET_SIZE) {
        s_rx_waiting = true;
        return;
    }
    s_rx_waiting = false;
    size_t n = usb_hw_receive(EP_DATA, packet, sizeof packet);
    for (size_t i = 0u; i < n; i++) {
        (void)ring_put(&s_rx, packet[i]);
    }
    usb_hw_arm_receive(EP_DATA);
}

void usb_dev_on_receive(uint8_t ep)
{
    if (ep == EP_CONTROL) {
        ctrl_received();
    } else if (ep == EP_DATA) {
        serial_take_packet();
    } else {
        /* The notification endpoint only sends. */
    }
}

void usb_dev_on_sent(uint8_t ep)
{
    if (ep == EP_CONTROL) {
        ctrl_sent();
    } else if (ep == EP_DATA) {
        s_tx_busy = false;
        serial_send_next();
    } else {
        /* No notifications are sent. */
    }
}

void usb_dev_on_reset(void)
{
    s_state = USB_DEFAULT;
    s_suspended = false;
    s_configuration = 0u;
    s_ctrl.stage = CTRL_IDLE;
    s_ctrl.new_address = 0u;
    reset_serial();
}

void usb_dev_on_suspend(bool suspended)
{
    s_suspended = suspended;
}

/* ---- Interface for the main loop --------------------------------------- */

void usb_dev_start(void)
{
    usb_hw_start();
}

usb_state_t usb_dev_state(void)
{
    return s_state;
}

const char *usb_dev_state_name(void)
{
    static const char *const names[] = {"not connected", "connected", "addressed", "configured"};
    /* An open connector looks like a suspended bus. */
    return (s_suspended && (s_state != USB_DETACHED)) ? "suspended" : names[s_state];
}

bool usb_serial_open(void)
{
    return s_dtr && !s_suspended && (s_state == USB_CONFIGURED);
}

bool usb_serial_read(uint8_t *byte)
{
    bool ok = ring_get(&s_rx, byte);
    if (s_rx_waiting && (ring_free(&s_rx) >= USB_PACKET_SIZE)) {
        usb_hw_lock();
        if (s_rx_waiting) {
            serial_take_packet();
        }
        usb_hw_unlock();
    }
    return ok;
}

bool usb_serial_write(uint8_t byte)
{
    if (!usb_serial_open()) {
        return false;
    }
    if (ring_put(&s_tx, byte)) {
        return true;
    }
    usb_serial_flush();
    return false;
}

void usb_serial_flush(void)
{
    if ((ring_used(&s_tx) > 0u) && !s_tx_busy) {
        usb_hw_lock();
        serial_send_next();
        usb_hw_unlock();
    }
}
