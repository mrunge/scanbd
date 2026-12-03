// libusbi.h: libusb wrapper
// This file is part of scanbuttond.
// Copyleft )c( 2004-2006 by Bernhard Stiftner
// Modified to support libusb-1.0

#ifndef __LIBUSBI_H_INCLUDED
#define __LIBUSBI_H_INCLUDED

#include <sys/types.h>

#ifdef HAVE_LINUX_LIMITS_H
#include <linux/limits.h>
#endif

#include "scanbuttond/scanbuttond.h"

/* USB constants (subset of the old libusb 0.1 usb.h API, kept for
 * compatibility with the backend code). Values follow the USB spec and
 * match the definitions in libusb-1.0/libusb.h. */
#define SCANBD_USB_DIR_OUT		0x00
#define SCANBD_USB_DIR_IN		0x80
#define SCANBD_USB_TYPE_VENDOR		0x20

/* Note: this wrapper is implemented on top of libusb-1.0. To avoid name
 * clashes with the real libusb functions/types (libusb_init, libusb_open,
 * libusb_close, libusb_exit, struct libusb_device, ...), the internal
 * structs use different tags and the four clashing entry points are
 * prefixed with scanbd_. The opaque pointers below point to
 * libusb_device / libusb_device_handle respectively. */

struct scanbd_libusb_device;
typedef struct scanbd_libusb_device libusb_device_t;

struct scanbd_libusb_device {
	int vendorID;
	int productID;
	char* location; // bus number + ":" + device number
	void* device;   // opaque pointer to the underlying libusb-1.0 device
	void* handle;   // opaque pointer, automatically set by scanbd_libusb_open(...)
	int interface;
	int out_endpoint;
	int in_endpoint;
	libusb_device_t* next;
};

struct scanbd_libusb_handle;
typedef struct scanbd_libusb_handle libusb_handle_t;

struct scanbd_libusb_handle {
	libusb_device_t* devices;
	void* ctx; // pointer to libusb_context
};

libusb_handle_t* scanbd_libusb_init(void);

// GLOBAL number of changed devices (does not require a handle!)
int scanbd_libusb_get_changed_device_count(void);

void scanbd_libusb_rescan(libusb_handle_t* handle);

libusb_device_t* scanbd_libusb_get_devices(libusb_handle_t* handle);

// returns 0 on success, -EBUSY if the scanner is currently in use,
// or -ENODEV if the scanner no longer exists
int scanbd_libusb_open(libusb_device_t* device);

int scanbd_libusb_close(libusb_device_t* device);

int scanbd_libusb_read(libusb_device_t* device, void* buffer, int bytecount);

int scanbd_libusb_write(libusb_device_t* device, void* buffer, int bytecount);

// flush bulk read queue
void scanbd_libusb_flush(libusb_device_t* device);

int scanbd_libusb_control_msg(libusb_device_t* device, int requesttype, int request, int value, int index, void* bytes, int size);

void scanbd_libusb_exit(libusb_handle_t* handle);

#endif
