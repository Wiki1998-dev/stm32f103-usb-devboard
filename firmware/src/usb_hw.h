#ifndef USB_HW_H
#define USB_HW_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Register-level driver of the full-speed USB peripheral. The protocol above
   it is in usb_dev.c. */

#define USB_PACKET_SIZE 64u
#define USB_NOTIFY_SIZE 16u

#define EP_CONTROL 0u
#define EP_DATA 1u
#define EP_NOTIFY 2u

/* Announces a new device to the host. Requires the 72 MHz crystal clock. */
void usb_hw_start(void);

/* Address takes effect immediately. */
void usb_hw_set_address(uint8_t address);

/* Enables the data and notification endpoints after SET_CONFIGURATION. */
void usb_hw_open_endpoints(void);
void usb_hw_close_endpoints(void);

/* Queues one packet of at most USB_PACKET_SIZE bytes. */
void usb_hw_send(uint8_t ep, const uint8_t *data, size_t length);

/* Copies the received packet. The endpoint stays blocked until re-armed. */
size_t usb_hw_receive(uint8_t ep, uint8_t *data, size_t capacity);
void usb_hw_arm_receive(uint8_t ep);

void usb_hw_stall_control(void);
void usb_hw_halt(uint8_t ep_address, bool halt);
bool usb_hw_halted(uint8_t ep_address);

/* Keeps the USB interrupt out while the main loop touches shared state. */
void usb_hw_lock(void);
void usb_hw_unlock(void);

/* Implemented by usb_dev.c, called from the interrupt. */
void usb_dev_on_reset(void);
void usb_dev_on_suspend(bool suspended);
void usb_dev_on_setup(const uint8_t packet[8]);
void usb_dev_on_receive(uint8_t ep);
void usb_dev_on_sent(uint8_t ep);

#endif
