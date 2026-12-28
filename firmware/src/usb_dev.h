#ifndef USB_DEV_H
#define USB_DEV_H

#include <stdbool.h>
#include <stdint.h>

/* USB device with one virtual serial port (CDC ACM). It works with the
   standard drivers of Windows 10 and later, Linux and macOS. */

typedef enum { USB_DETACHED, USB_DEFAULT, USB_ADDRESSED, USB_CONFIGURED } usb_state_t;

void usb_dev_start(void);

usb_state_t usb_dev_state(void);
const char *usb_dev_state_name(void);

/* True while a terminal program has the port open. */
bool usb_serial_open(void);

bool usb_serial_read(uint8_t *byte);

/* Queues one byte; false if the queue is full or the port is closed. */
bool usb_serial_write(uint8_t byte);

/* Sends queued bytes. Call regularly from the main loop. */
void usb_serial_flush(void);

#endif
