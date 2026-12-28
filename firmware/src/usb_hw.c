#include "usb_hw.h"

#include "board.h"
#include "gpio.h"
#include "handlers.h"
#include "tick.h"

/*
 * Packet memory: 512 bytes, visible to the CPU as 256 half-words that lie
 * 4 bytes apart. All offsets below are peripheral addresses.
 */
#define PMA_EP0_TX 0x040u
#define PMA_EP0_RX 0x080u
#define PMA_EP1_TX 0x0C0u
#define PMA_EP1_RX 0x100u
#define PMA_EP2_TX 0x140u

#define COUNT_RX_64 0x8400u /* BL_SIZE = 1, NUM_BLOCK = 1: 2 x 32 bytes */
#define COUNT_MASK 0x3FFu

#define EPR_FIXED (USB_EP0R_EP_TYPE | USB_EP0R_EP_KIND | USB_EP0R_EA)
#define EPR_CTR (USB_EP0R_CTR_RX | USB_EP0R_CTR_TX)

#define STAT_DISABLED 0u
#define STAT_STALL 1u
#define STAT_NAK 2u
#define STAT_VALID 3u

#define TYPE_BULK 0x0000u
#define TYPE_CONTROL 0x0200u
#define TYPE_INTERRUPT 0x0600u

#define DETACH_MS 20u

#ifdef UNIT_TEST
uint32_t usb_model_read_ep(uint32_t ep);
void usb_model_write_ep(uint32_t ep, uint32_t value);
extern volatile uint32_t g_usb_model_pma[256];
#define PMA g_usb_model_pma
#define epr_read usb_model_read_ep
#define epr_write usb_model_write_ep
#else
#define PMA ((volatile uint32_t *)USB_PMAADDR)
static uint32_t epr_read(uint32_t ep)
{
    return (&USB->EP0R)[ep * 2u];
}
static void epr_write(uint32_t ep, uint32_t value)
{
    (&USB->EP0R)[ep * 2u] = (uint16_t)value;
}
#endif

static volatile uint32_t *btable(uint32_t ep, uint32_t field)
{
    return &PMA[(ep * 4u) + field];
}
#define ADDR_TX(ep) (*btable((ep), 0u))
#define COUNT_TX(ep) (*btable((ep), 1u))
#define ADDR_RX(ep) (*btable((ep), 2u))
#define COUNT_RX(ep) (*btable((ep), 3u))

/*
 * The bits of an endpoint register behave differently when written: the CTR
 * flags are cleared by 0 and kept by 1, STAT and DTOG toggle on 1. Every write
 * therefore starts from the fixed bits plus "keep both flags".
 */
static uint32_t epr_keep(uint32_t value)
{
    return (value & EPR_FIXED) | EPR_CTR;
}

static void set_tx_status(uint32_t ep, uint32_t status)
{
    uint32_t value = epr_read(ep);
    uint32_t toggle = (value ^ (status << USB_EP0R_STAT_TX_Pos)) & USB_EP0R_STAT_TX;
    epr_write(ep, epr_keep(value) | toggle);
}

static void set_rx_status(uint32_t ep, uint32_t status)
{
    uint32_t value = epr_read(ep);
    uint32_t toggle = (value ^ (status << USB_EP0R_STAT_RX_Pos)) & USB_EP0R_STAT_RX;
    epr_write(ep, epr_keep(value) | toggle);
}

static void open_endpoint(uint32_t ep, uint32_t type, uint32_t tx_status, uint32_t rx_status)
{
    epr_write(ep, type | ep | EPR_CTR);
    uint32_t dtog = epr_read(ep) & (USB_EP0R_DTOG_RX | USB_EP0R_DTOG_TX);
    epr_write(ep, type | ep | dtog); /* also clears both CTR flags */
    set_tx_status(ep, tx_status);
    set_rx_status(ep, rx_status);
}

static void pma_write(uint32_t offset, const uint8_t *data, size_t length)
{
    volatile uint32_t *dst = &PMA[offset / 2u];
    for (size_t i = 0u; i < length; i += 2u) {
        uint32_t value = data[i];
        if ((i + 1u) < length) {
            value |= (uint32_t)data[i + 1u] << 8;
        }
        *dst++ = value;
    }
}

static void pma_read(uint32_t offset, uint8_t *data, size_t length)
{
    const volatile uint32_t *src = &PMA[offset / 2u];
    for (size_t i = 0u; i < length; i += 2u) {
        uint32_t value = *src++;
        data[i] = (uint8_t)value;
        if ((i + 1u) < length) {
            data[i + 1u] = (uint8_t)(value >> 8);
        }
    }
}

void usb_hw_start(void)
{
    /* D+ is pulled up permanently on the board. Holding it low makes the host
       notice a disconnect, for example after a firmware update. */
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;
    gpio_write(GPIOA, PIN_USB_DP, false);
    gpio_mode(GPIOA, PIN_USB_DP, GPIO_OUTPUT_OD_2MHZ);
    tick_delay(DETACH_MS);

    RCC->APB1ENR |= RCC_APB1ENR_USBEN;
    USB->CNTR = USB_CNTR_FRES; /* leaves power-down, analog part starts */
    tick_delay(1u);
    USB->CNTR = 0u;
    USB->ISTR = 0u;
    USB->BTABLE = 0u;
    gpio_mode(GPIOA, PIN_USB_DP, GPIO_INPUT_FLOATING);
    USB->CNTR = USB_CNTR_CTRM | USB_CNTR_RESETM | USB_CNTR_SUSPM | USB_CNTR_WKUPM;

    NVIC_SetPriority(USB_LP_CAN1_RX0_IRQn, IRQ_PRIO_USB);
    NVIC_EnableIRQ(USB_LP_CAN1_RX0_IRQn);
}

static void bus_reset(void)
{
    ADDR_TX(0u) = PMA_EP0_TX;
    COUNT_TX(0u) = 0u;
    ADDR_RX(0u) = PMA_EP0_RX;
    COUNT_RX(0u) = COUNT_RX_64;
    open_endpoint(EP_CONTROL, TYPE_CONTROL, STAT_NAK, STAT_VALID);
    usb_hw_close_endpoints();
    USB->DADDR = USB_DADDR_EF;
}

void usb_hw_set_address(uint8_t address)
{
    USB->DADDR = (uint16_t)(USB_DADDR_EF | address);
}

void usb_hw_open_endpoints(void)
{
    ADDR_TX(1u) = PMA_EP1_TX;
    COUNT_TX(1u) = 0u;
    ADDR_RX(1u) = PMA_EP1_RX;
    COUNT_RX(1u) = COUNT_RX_64;
    open_endpoint(EP_DATA, TYPE_BULK, STAT_NAK, STAT_VALID);

    ADDR_TX(2u) = PMA_EP2_TX;
    COUNT_TX(2u) = 0u;
    open_endpoint(EP_NOTIFY, TYPE_INTERRUPT, STAT_NAK, STAT_DISABLED);
}

void usb_hw_close_endpoints(void)
{
    open_endpoint(EP_DATA, TYPE_BULK, STAT_DISABLED, STAT_DISABLED);
    open_endpoint(EP_NOTIFY, TYPE_INTERRUPT, STAT_DISABLED, STAT_DISABLED);
}

void usb_hw_send(uint8_t ep, const uint8_t *data, size_t length)
{
    pma_write(ADDR_TX(ep) & 0xFFFFu, data, length);
    COUNT_TX(ep) = (uint32_t)length;
    set_tx_status(ep, STAT_VALID);
}

size_t usb_hw_receive(uint8_t ep, uint8_t *data, size_t capacity)
{
    size_t length = COUNT_RX(ep) & COUNT_MASK;
    if (length > capacity) {
        length = capacity;
    }
    pma_read(ADDR_RX(ep) & 0xFFFFu, data, length);
    return length;
}

void usb_hw_arm_receive(uint8_t ep)
{
    set_rx_status(ep, STAT_VALID);
}

void usb_hw_stall_control(void)
{
    /* The next SETUP packet is accepted in spite of the stall. */
    set_tx_status(EP_CONTROL, STAT_STALL);
    set_rx_status(EP_CONTROL, STAT_STALL);
}

void usb_hw_halt(uint8_t ep_address, bool halt)
{
    uint32_t ep = ep_address & 0x0Fu;
    bool in = (ep_address & 0x80u) != 0u;

    if (!halt) {
        /* Clearing a halt restarts the data toggle at DATA0 (USB 2.0, 9.4.5). */
        uint32_t mask = in ? USB_EP0R_DTOG_TX : USB_EP0R_DTOG_RX;
        uint32_t value = epr_read(ep);
        epr_write(ep, epr_keep(value) | (value & mask));
    }
    if (in) {
        set_tx_status(ep, halt ? STAT_STALL : STAT_NAK);
    } else {
        set_rx_status(ep, halt ? STAT_STALL : STAT_VALID);
    }
}

bool usb_hw_halted(uint8_t ep_address)
{
    uint32_t value = epr_read(ep_address & 0x0Fu);
    uint32_t shift = ((ep_address & 0x80u) != 0u) ? USB_EP0R_STAT_TX_Pos : USB_EP0R_STAT_RX_Pos;
    return ((value >> shift) & 3u) == STAT_STALL;
}

void usb_hw_lock(void)
{
    NVIC_DisableIRQ(USB_LP_CAN1_RX0_IRQn);
    __DSB();
    __ISB();
}

void usb_hw_unlock(void)
{
    NVIC_EnableIRQ(USB_LP_CAN1_RX0_IRQn);
}

static void transfer_complete(uint32_t ep)
{
    uint32_t value = epr_read(ep);

    if ((value & USB_EP0R_CTR_TX) != 0u) {
        epr_write(ep, (value & EPR_FIXED) | USB_EP0R_CTR_RX);
        usb_dev_on_sent((uint8_t)ep);
    }
    if ((value & USB_EP0R_CTR_RX) != 0u) {
        if ((value & USB_EP0R_SETUP) != 0u) {
            /* Read the packet before the flag is cleared: from then on the
               buffer may be overwritten by the next one. */
            uint8_t packet[8] = {0};
            (void)usb_hw_receive((uint8_t)ep, packet, sizeof packet);
            epr_write(ep, (value & EPR_FIXED) | USB_EP0R_CTR_TX);
            /* The handler of the previous packet may have queued another one
               for a transfer that this SETUP has just cancelled. */
            set_tx_status(ep, STAT_NAK);
            usb_dev_on_setup(packet);
        } else {
            epr_write(ep, (value & EPR_FIXED) | USB_EP0R_CTR_TX);
            usb_dev_on_receive((uint8_t)ep);
        }
    }
}

void USB_LP_CAN1_RX0_IRQHandler(void)
{
    uint32_t istr = USB->ISTR;

    /* Flags are rc_w0: write 0 to the one being handled, 1 to the others. */
    if ((istr & USB_ISTR_RESET) != 0u) {
        USB->ISTR = (uint16_t)~USB_ISTR_RESET;
        bus_reset();
        usb_dev_on_reset();
        return;
    }
    if ((istr & USB_ISTR_WKUP) != 0u) {
        USB->CNTR &= (uint16_t)~USB_CNTR_FSUSP;
        USB->ISTR = (uint16_t)~USB_ISTR_WKUP;
        usb_dev_on_suspend(false);
    }
    if ((istr & USB_ISTR_SUSP) != 0u) {
        USB->CNTR |= USB_CNTR_FSUSP;
        USB->ISTR = (uint16_t)~USB_ISTR_SUSP;
        usb_dev_on_suspend(true);
    }
    /* One transfer per call; the interrupt stays pending for the others. */
    if ((istr & USB_ISTR_CTR) != 0u) {
        transfer_complete(istr & USB_ISTR_EP_ID);
    }
}
