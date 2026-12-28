/* USB driver and protocol against a model of the peripheral and of a host.
   The model follows RM0008, "Universal serial bus full-speed device
   interface": toggle-only status bits, flags cleared by writing 0, and an
   endpoint that answers NAK after every packet until it is armed again. */

#include "config.h"
#include "handlers.h"
#include "stm32f1xx.h"
#include "test.h"
#include "usb_dev.h"

/* ---- Peripheral -------------------------------------------------------- */

#define TOGGLE_BITS (USB_EP0R_STAT_RX | USB_EP0R_STAT_TX | USB_EP0R_DTOG_RX | USB_EP0R_DTOG_TX)
#define FLAG_BITS (USB_EP0R_CTR_RX | USB_EP0R_CTR_TX)
#define FIXED_BITS (USB_EP0R_EP_TYPE | USB_EP0R_EP_KIND | USB_EP0R_EA)

enum { DISABLED, STALL, NAK, VALID };

volatile uint32_t g_usb_model_pma[256];
static uint32_t s_ep[8];

uint32_t usb_model_read_ep(uint32_t ep);
void usb_model_write_ep(uint32_t ep, uint32_t value);

uint32_t usb_model_read_ep(uint32_t ep)
{
    return s_ep[ep];
}

void usb_model_write_ep(uint32_t ep, uint32_t value)
{
    uint32_t old = s_ep[ep];
    s_ep[ep] = ((old ^ value) & TOGGLE_BITS) | (old & value & FLAG_BITS) | (value & FIXED_BITS) |
               (old & USB_EP0R_SETUP);
}

static uint32_t rx_status(uint32_t ep) { return (s_ep[ep] >> 12) & 3u; }
static uint32_t tx_status(uint32_t ep) { return (s_ep[ep] >> 4) & 3u; }

static void force_status(uint32_t ep, uint32_t rx, uint32_t tx)
{
    s_ep[ep] = (s_ep[ep] & ~(USB_EP0R_STAT_RX | USB_EP0R_STAT_TX)) | (rx << 12) | (tx << 4);
}

/* Runs the interrupt handler until no endpoint asks for attention. */
static void service(void)
{
    for (int i = 0; i < 20; i++) {
        uint32_t ep = 0;
        while ((ep < 8u) && ((s_ep[ep] & FLAG_BITS) == 0u)) {
            ep++;
        }
        if (ep == 8u) {
            return;
        }
        USB->ISTR = (uint16_t)(USB_ISTR_CTR | ep);
        USB_LP_CAN1_RX0_IRQHandler();
    }
    CHECK(!"interrupt flag is never cleared");
}

static void event(uint32_t flag)
{
    USB->ISTR = (uint16_t)flag;
    USB_LP_CAN1_RX0_IRQHandler();
}

/* ---- Host -------------------------------------------------------------- */

static uint32_t s_address; /* address used by the host */

static void check_address(void)
{
    CHECK_EQ(USB->DADDR, USB_DADDR_EF | s_address);
}

static void put_rx(uint32_t ep, const uint8_t *data, uint32_t length)
{
    uint32_t base = (g_usb_model_pma[(ep * 4u) + 2u] & 0xFFFFu) / 2u;
    CHECK_EQ(g_usb_model_pma[(ep * 4u) + 3u] & 0xFC00u, 0x8400u); /* 64-byte buffer */
    for (uint32_t i = 0; i < length; i += 2u) {
        uint32_t high = ((i + 1u) < length) ? data[i + 1u] : 0xEEu;
        /* The upper half-word is undefined on the real bus. */
        g_usb_model_pma[base + (i / 2u)] = 0xDEAD0000u | (high << 8) | data[i];
    }
    g_usb_model_pma[(ep * 4u) + 3u] = 0xDEAD8400u | length;
}

static void setup_no_service(const uint8_t packet[8])
{
    check_address();
    CHECK(rx_status(0) != DISABLED);
    put_rx(0, packet, 8);
    s_ep[0] |= USB_EP0R_SETUP | USB_EP0R_CTR_RX | USB_EP0R_DTOG_RX | USB_EP0R_DTOG_TX;
    force_status(0, NAK, NAK);
}

static void setup(uint8_t type, uint8_t request, uint16_t value, uint16_t index, uint16_t length)
{
    const uint8_t packet[8] = {type, request, (uint8_t)value, (uint8_t)(value >> 8),
                               (uint8_t)index, (uint8_t)(index >> 8),
                               (uint8_t)length, (uint8_t)(length >> 8)};
    setup_no_service(packet);
    service();
}

#define GOT_NAK (-1)
#define GOT_STALL (-2)

/* IN transaction. Returns the length or one of the above. */
static int in(uint32_t ep, uint8_t *data)
{
    check_address();
    if (tx_status(ep) == NAK) {
        return GOT_NAK;
    }
    if (tx_status(ep) == STALL) {
        return GOT_STALL;
    }
    CHECK_EQ(tx_status(ep), VALID);
    uint32_t base = (g_usb_model_pma[ep * 4u] & 0xFFFFu) / 2u;
    uint32_t length = g_usb_model_pma[(ep * 4u) + 1u] & 0x3FFu;
    CHECK(length <= 64u);
    for (uint32_t i = 0; i < length; i++) {
        data[i] = (uint8_t)(g_usb_model_pma[base + (i / 2u)] >> ((i % 2u) * 8u));
    }
    s_ep[ep] ^= USB_EP0R_DTOG_TX;
    s_ep[ep] |= USB_EP0R_CTR_TX;
    force_status(ep, rx_status(ep), NAK);
    service();
    return (int)length;
}

static int out(uint32_t ep, const uint8_t *data, uint32_t length)
{
    check_address();
    if (rx_status(ep) == NAK) {
        return GOT_NAK;
    }
    if (rx_status(ep) == STALL) {
        return GOT_STALL;
    }
    CHECK_EQ(rx_status(ep), VALID);
    put_rx(ep, data, length);
    s_ep[ep] &= ~USB_EP0R_SETUP;
    s_ep[ep] ^= USB_EP0R_DTOG_RX;
    s_ep[ep] |= USB_EP0R_CTR_RX;
    force_status(ep, NAK, tx_status(ep));
    service();
    return (int)length;
}

/* Complete control read including the status stage. */
static int control_in(uint8_t type, uint8_t request, uint16_t value, uint16_t index,
                      uint16_t length, uint8_t *data)
{
    int total = 0;
    setup(type, request, value, index, length);
    for (;;) {
        CHECK((s_ep[0] & USB_EP0R_DTOG_TX) != 0u || total > 0); /* starts with DATA1 */
        int n = in(0, &data[total]);
        if (n < 0) {
            return n;
        }
        total += n;
        if ((n < 64) || (total >= length)) {
            break;
        }
    }
    CHECK_EQ(out(0, NULL, 0), 0);
    return total;
}

/* Control request without data stage. */
static int control_out(uint8_t type, uint8_t request, uint16_t value, uint16_t index)
{
    uint8_t none[64];
    setup(type, request, value, index, 0);
    return in(0, none);
}

static void bus_reset(void)
{
    s_address = 0;
    event(USB_ISTR_RESET);
}

static void configure(void)
{
    CHECK_EQ(control_out(0x00, 5, 9, 0), 0);
    s_address = 9;
    CHECK_EQ(control_out(0x00, 9, 1, 0), 0);
    CHECK_EQ(usb_dev_state(), USB_CONFIGURED);
}

static void open_port(void)
{
    configure();
    CHECK_EQ(control_out(0x21, 0x22, 1, 0), 0); /* DTR */
    CHECK(usb_serial_open());
}

static void set_up(void)
{
    uint8_t byte;
    memset(s_ep, 0, sizeof s_ep);
    usb_dev_start();
    bus_reset();
    while (usb_serial_read(&byte)) {
    }
}

/* ---- Tests ------------------------------------------------------------- */

static void start_reconnects_and_enables_the_interrupt(void)
{
    CHECK((RCC->APB1ENR & RCC_APB1ENR_USBEN) != 0u);
    CHECK_EQ(USB->CNTR, USB_CNTR_CTRM | USB_CNTR_RESETM | USB_CNTR_SUSPM | USB_CNTR_WKUPM);
    CHECK_EQ((GPIOA->CRH >> 16) & 0xFu, 4u); /* PA12 released */
    CHECK(host_irq_enabled(USB_LP_CAN1_RX0_IRQn));
    CHECK_EQ(usb_dev_state(), USB_DEFAULT);
}

static void enumerates_like_a_pc(void)
{
    uint8_t d[512];

    CHECK_EQ(control_in(0x80, 6, 0x0100, 0, 64, d), 18);
    CHECK_EQ(d[0], 18);
    CHECK_EQ(d[7], 64);
    bus_reset();

    /* The address may change only after the status stage. */
    setup(0x00, 5, 42, 0, 0);
    CHECK_EQ(USB->DADDR, USB_DADDR_EF);
    CHECK_EQ(in(0, d), 0);
    CHECK_EQ(USB->DADDR, USB_DADDR_EF | 42u);
    CHECK_EQ(usb_dev_state(), USB_ADDRESSED);
    s_address = 42;

    CHECK_EQ(control_in(0x80, 6, 0x0100, 0, 18, d), 18);
    CHECK_EQ(d[8] | (d[9] << 8), USB_VID);
    CHECK_EQ(d[10] | (d[11] << 8), USB_PID);
    CHECK_EQ(control_in(0x80, 6, 0x0200, 0, 9, d), 9);
    int total = d[2] | (d[3] << 8);
    CHECK_EQ(control_in(0x80, 6, 0x0200, 0, 255, d), total);

    CHECK_EQ(control_out(0x00, 9, 1, 0), 0);
    CHECK_EQ(usb_dev_state(), USB_CONFIGURED);
    CHECK_EQ(control_in(0x80, 8, 0, 0, 1, d), 1);
    CHECK_EQ(d[0], 1);
    CHECK_EQ(rx_status(1), VALID);
    CHECK_EQ(tx_status(1), NAK);
    CHECK_EQ(tx_status(2), NAK);
}

static void configuration_descriptor_is_consistent(void)
{
    uint8_t d[512];
    int total = control_in(0x80, 6, 0x0200, 0, 512, d);
    int interfaces = 0, endpoints = 0, announced = 0, position = 0;

    CHECK_EQ(d[2] | (d[3] << 8), total);
    while (position < total) {
        CHECK(d[position] >= 2);
        if (d[position + 1] == 4) {
            CHECK_EQ(d[position + 2], interfaces);
            CHECK_EQ(endpoints, announced);
            interfaces++;
            announced += d[position + 4];
        } else if (d[position + 1] == 5) {
            endpoints++;
        }
        position += d[position];
    }
    CHECK_EQ(position, total);
    CHECK_EQ(interfaces, d[4]);
    CHECK_EQ(endpoints, announced);
}

static void string_descriptors(void)
{
    uint8_t d[256];
    memcpy((void *)UID_BASE, "\x31\xFF\x67\x06\x52\x50\x38\x34\x49\x23\x16\x43", 12);

    CHECK_EQ(control_in(0x80, 6, 0x0300, 0, 255, d), 4);
    CHECK_EQ(d[2] | (d[3] << 8), 0x0409);
    CHECK_EQ(control_in(0x80, 6, 0x0303, 0x0409, 255, d), 50);
    const char *serial = "31FF67065250383449231643";
    for (int i = 0; i < 24; i++) {
        CHECK_EQ(d[2 + (2 * i)], serial[i]);
        CHECK_EQ(d[3 + (2 * i)], 0);
    }
    CHECK_EQ(control_in(0x80, 6, 0x0302, 0x0409, 255, d), 2 + (2 * (int)strlen(USB_PRODUCT)));
    CHECK_EQ(control_in(0x80, 6, 0x0304, 0x0409, 255, d), GOT_STALL);
}

static void unsupported_requests_stall_and_recover(void)
{
    uint8_t d[64];
    CHECK_EQ(control_in(0x80, 6, 0x0600, 0, 10, d), GOT_STALL); /* device qualifier */
    CHECK_EQ(control_in(0x80, 6, 0x0100, 0, 18, d), 18);
    CHECK_EQ(control_out(0x40, 1, 0, 0), GOT_STALL); /* vendor request */
    CHECK_EQ(control_out(0x00, 9, 1, 0), GOT_STALL); /* configuration without address */
    configure();
    CHECK_EQ(control_out(0x00, 9, 2, 0), GOT_STALL); /* no such configuration */
    CHECK_EQ(control_out(0x01, 11, 1, 0), GOT_STALL); /* no such alternate setting */
    CHECK_EQ(control_out(0x01, 11, 0, 1), 0);
    CHECK_EQ(control_out(0x21, 0x22, 1, 1), GOT_STALL); /* wrong interface */
}

static void new_setup_cancels_a_transfer(void)
{
    uint8_t d[512];
    setup(0x80, 6, 0x0200, 0, 255); /* two packets, none is fetched */
    CHECK_EQ(control_in(0x80, 6, 0x0100, 0, 18, d), 18);
    CHECK_EQ(d[1], 1);
}

static void setup_right_after_a_packet_does_not_send_stale_data(void)
{
    const uint8_t set_coding[8] = {0x21, 0x20, 0, 0, 0, 0, 7, 0};
    const uint8_t coding[7] = {0, 0xC2, 1, 0, 0, 0, 8};
    uint8_t d[64];

    /* The first packet is taken and the next SETUP arrives before the
       interrupt has run: both flags are pending together. */
    setup(0x80, 6, 0x0200, 0, 255);
    s_ep[0] |= USB_EP0R_CTR_TX;
    setup_no_service(set_coding);
    service();
    CHECK_EQ(in(0, d), GOT_NAK);
    CHECK_EQ(out(0, coding, 7), 7);
    CHECK_EQ(in(0, d), 0);
}

static void line_coding_is_stored(void)
{
    const uint8_t coding[7] = {0x80, 0x25, 0, 0, 0, 0, 8}; /* 9600 baud */
    uint8_t d[64];
    configure();
    setup(0x21, 0x20, 0, 0, 7);
    CHECK_EQ(out(0, coding, 7), 7);
    CHECK_EQ(in(0, d), 0);
    CHECK_EQ(control_in(0xA1, 0x21, 0, 0, 7, d), 7);
    CHECK(memcmp(d, coding, 7) == 0);

    setup(0x21, 0x20, 0, 0, 7);
    CHECK_EQ(out(0, coding, 3), 3); /* too short */
    CHECK_EQ(in(0, d), GOT_STALL);
    setup(0x21, 0x20, 0, 0, 64);
    CHECK_EQ(out(0, coding, 7), GOT_STALL);
}

static void port_opens_with_dtr(void)
{
    configure();
    CHECK(!usb_serial_open());
    CHECK(!usb_serial_write('x'));
    CHECK_EQ(control_out(0x21, 0x22, 3, 0), 0);
    CHECK(usb_serial_open());
    CHECK_EQ(control_out(0x21, 0x22, 0, 0), 0);
    CHECK(!usb_serial_open());
}

static void sends_text_and_ends_with_a_short_packet(void)
{
    uint8_t d[64];
    open_port();
    for (int i = 0; i < 128; i++) {
        CHECK(usb_serial_write((uint8_t)i));
    }
    usb_serial_flush();
    CHECK_EQ(in(1, d), 64);
    CHECK_EQ(d[63], 63);
    CHECK_EQ(in(1, d), 64);
    CHECK_EQ(d[0], 64);
    CHECK_EQ(d[63], 127);
    CHECK_EQ(in(1, d), 0); /* tells the host that nothing follows */
    CHECK_EQ(in(1, d), GOT_NAK);

    CHECK(usb_serial_write('a'));
    usb_serial_flush();
    CHECK_EQ(in(1, d), 1);
    CHECK_EQ(in(1, d), GOT_NAK);
}

static void receives_with_flow_control_and_without_loss(void)
{
    uint8_t packet[64], byte;
    uint32_t sent = 0, received = 0;
    open_port();

    /* The host sends until the device refuses. The short packet at the start
       leaves room for a part of a packet at the end. */
    packet[0] = 0;
    CHECK_EQ(out(1, packet, 1), 1);
    sent = 1u;
    for (;;) {
        for (uint32_t i = 0; i < 64u; i++) {
            packet[i] = (uint8_t)((sent + i) * 7u);
        }
        if (out(1, packet, 64) == GOT_NAK) {
            break;
        }
        sent += 64u;
        CHECK(sent < 1000u);
    }
    CHECK_EQ(sent, 1 + (3 * 64) + 64); /* the last one waits in the hardware */
    while (usb_serial_read(&byte)) {
        CHECK_EQ(byte, (uint8_t)(received * 7u));
        received++;
    }
    CHECK_EQ(received, sent);
    CHECK_EQ(out(1, packet, 5), 5);
    CHECK(host_irq_enabled(USB_LP_CAN1_RX0_IRQn));
}

static void a_packet_that_arrives_while_sending_is_kept(void)
{
    uint8_t d[64], byte;
    open_port();
    /* Received, but the interrupt has not run yet. */
    put_rx(1, (const uint8_t *)"k", 1);
    s_ep[1] |= USB_EP0R_CTR_RX;
    force_status(1, NAK, tx_status(1));

    CHECK(usb_serial_write('x'));
    usb_serial_flush();
    service();
    CHECK_EQ(in(1, d), 1);
    CHECK(usb_serial_read(&byte) && (byte == 'k'));
}

static void halt_lasts_until_the_host_clears_it(void)
{
    uint8_t d[64] = {0};
    open_port();
    CHECK(usb_serial_write('1'));
    usb_serial_flush();
    CHECK_EQ(in(1, d), 1); /* toggle is now DATA1 */

    CHECK_EQ(control_out(0x02, 3, 0, 0x81), 0);
    CHECK_EQ(control_out(0x02, 3, 0, 0x01), 0);
    CHECK(usb_serial_write('2'));
    usb_serial_flush();
    CHECK_EQ(in(1, d), GOT_STALL);
    CHECK_EQ(out(1, d, 1), GOT_STALL);
    CHECK_EQ(control_in(0x82, 0, 0, 0x81, 2, d), 2);
    CHECK_EQ(d[0], 1);

    CHECK_EQ(control_out(0x02, 1, 0, 0x81), 0);
    CHECK_EQ(control_out(0x02, 1, 0, 0x01), 0);
    CHECK_EQ(s_ep[1] & (USB_EP0R_DTOG_TX | USB_EP0R_DTOG_RX), 0);
    CHECK_EQ(control_in(0x82, 0, 0, 0x81, 2, d), 2);
    CHECK_EQ(d[0], 0);
    usb_serial_flush();
    CHECK_EQ(in(1, d), 1);
    CHECK_EQ(d[0], '2');
    CHECK_EQ(out(1, d, 1), 1);
    CHECK_EQ(control_out(0x02, 3, 0, 0x83), GOT_STALL); /* no such endpoint */
}

static void reset_and_suspend_close_the_port(void)
{
    open_port();
    event(USB_ISTR_SUSP);
    CHECK(!usb_serial_open());
    CHECK_STR(usb_dev_state_name(), "suspended");
    CHECK((USB->CNTR & USB_CNTR_FSUSP) != 0u);
    event(USB_ISTR_WKUP);
    CHECK(usb_serial_open());
    CHECK((USB->CNTR & USB_CNTR_FSUSP) == 0u);
    bus_reset();
    CHECK(!usb_serial_open());
    CHECK_EQ(usb_dev_state(), USB_DEFAULT);
    CHECK_EQ(rx_status(1), DISABLED);
    open_port();
}

static void deconfiguration_disables_the_endpoints(void)
{
    open_port();
    CHECK_EQ(control_out(0x00, 9, 0, 0), 0);
    CHECK_EQ(usb_dev_state(), USB_ADDRESSED);
    CHECK_EQ(rx_status(1), DISABLED);
    CHECK_EQ(tx_status(1), DISABLED);
}

/* Random requests: the device must never hang, leave its buffers or stop
   answering a correct request. */
static void survives_random_requests(void)
{
    uint32_t random = 1u;
    uint8_t d[1024];
    for (int round = 0; round < 200000; round++) {
        uint8_t packet[8];
        for (int i = 0; i < 8; i++) {
            random = (random * 1103515245u) + 12345u;
            packet[i] = (uint8_t)(random >> 16);
        }
        packet[0] &= 0xE3u;
        packet[1] &= 0x2Fu;
        packet[7] &= 0x01u;
        s_address = USB->DADDR & 0x7Fu;
        setup_no_service(packet);
        service();
        for (int i = 0; i < 3; i++) {
            s_address = USB->DADDR & 0x7Fu;
            if ((random >> (20 + i)) & 1u) {
                (void)in(0, d);
            } else {
                (void)out(0, packet, random % 9u);
            }
        }
    }
    s_address = USB->DADDR & 0x7Fu;
    CHECK_EQ(control_in(0x80, 6, 0x0100, 0, 18, d), 18);
}

int main(void)
{
    static const test_t tests[] = {
        TEST(start_reconnects_and_enables_the_interrupt),
        TEST(enumerates_like_a_pc),
        TEST(configuration_descriptor_is_consistent),
        TEST(string_descriptors),
        TEST(unsupported_requests_stall_and_recover),
        TEST(new_setup_cancels_a_transfer),
        TEST(setup_right_after_a_packet_does_not_send_stale_data),
        TEST(line_coding_is_stored),
        TEST(port_opens_with_dtr),
        TEST(sends_text_and_ends_with_a_short_packet),
        TEST(receives_with_flow_control_and_without_loss),
        TEST(a_packet_that_arrives_while_sending_is_kept),
        TEST(halt_lasts_until_the_host_clears_it),
        TEST(reset_and_suspend_close_the_port),
        TEST(deconfiguration_disables_the_endpoints),
        TEST(survives_random_requests),
    };
    return RUN(tests, set_up);
}
