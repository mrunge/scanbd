// libusb.c: libusb wrapper (implemented with libusb-1.0)
// This file is part of scanbuttond.

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <syslog.h>
#include <libusb-1.0/libusb.h>

#ifdef HAVE_LINUX_LIMITS_H
#include <linux/limits.h>
#endif

#include "scanbuttond/libusbi.h"

#define SCANBD_TIMEOUT_MS 10000 /* 10 seconds */

int invocation_count = 0;
static libusb_context *global_ctx = NULL;

static char* get_location_string(libusb_device *device) {
    char *loc = malloc(32);
    if (loc) {
        snprintf(loc, 32, "%u:0", libusb_get_bus_number(device));
    }
    return loc;
}

libusb_handle_t* scanbd_libusb_init(void)
{
    int r = libusb_init(&global_ctx);
    if (r < 0) {
        syslog(LOG_ERR, "libusbi: libusb_init failed (%d)", r);
        return NULL;
    }

    invocation_count++;
    if (invocation_count == 1) {
        syslog(LOG_INFO, "libusbi: initializing...");
    }

    libusb_handle_t* handle = malloc(sizeof(libusb_handle_t));
    if (!handle) return NULL;
    handle->devices = NULL;
    return handle;
}

int scanbd_libusb_get_changed_device_count(void)
{
    return 0;
}

void scanbd_libusb_rescan(libusb_handle_t* handle)
{
    if (!handle || !global_ctx) return;

    // Free old list
    libusb_device_t* curr = handle->devices;
    while (curr) {
        libusb_device_t* next = curr->next;
        free(curr->location);
        free(curr->device);
        free(curr->handle);
        free(curr);
        curr = next;
    }
    handle->devices = NULL;

    libusb_device **list;
    ssize_t count = libusb_get_device_list(global_ctx, &list);
    if (count < 0) {
        syslog(LOG_ERR, "libusbi: libusb_get_device_list failed");
        return;
    }

    for (ssize_t i = 0; i < count; i++) {
        libusb_device *dev = list[i];
        struct libusb_device_descriptor desc;
        if (libusb_get_device_descriptor(dev, &desc) < 0) continue;

        libusb_device_t* new_dev = malloc(sizeof(libusb_device_t));
        new_dev->vendorID = desc.idVendor;
        new_dev->productID = desc.idProduct;
        new_dev->location = get_location_string(dev);
        new_dev->device = dev;
        new_dev->handle = NULL;
        new_dev->interface = -1;
        new_dev->out_endpoint = -1;
        new_dev->in_endpoint = -1;
        
        new_dev->next = handle->devices;
        handle->devices = new_dev;
    }

    libusb_free_device_list(list, 1);
}

libusb_device_t* scanbd_libusb_get_devices(libusb_handle_t* handle)
{
    return handle->devices;
}

int scanbd_libusb_open(libusb_device_t* device)
{
    if (!device || !device->device) return -ENODEV;

    libusb_device_handle *handle = NULL;
    int r = libusb_open((libusb_device *)device->device, &handle);
    if (r < 0 || !handle) {
        syslog(LOG_ERR, "libusbi: could not open device %s", device->location ? device->location : "unknown");
        return -ENODEV;
    }
    device->handle = handle;

    struct libusb_config_descriptor *config;
    if (libusb_get_config_descriptor((libusb_device *)device->device, 0, &config) < 0) {
        libusb_close(handle);
        return -ENODEV;
    }

    int interface = 0; 
    r = libusb_claim_interface(handle, interface);
    if (r < 0) {
        libusb_free_config_descriptor(config);
        libusb_close(handle);
        return -EBUSY;
    }

    device->interface = interface;

    const struct libusb_interface *intf = &config->interface[0];
    const struct libusb_interface_descriptor *alt = intf->altsetting;
    for (int i = 0; i < alt->bNumEndpoints; i++) {
        const struct libusb_endpoint_descriptor *ep = &alt->endpoint[i];
        if ((ep->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK) {
            if (ep->bEndpointAddress & 0x80) { // IN
                device->in_endpoint = ep->bEndpointAddress;
            } else { // OUT
                device->out_endpoint = ep->bEndpointAddress;
            }
        }
    }

    libusb_free_config_descriptor(config);
    return 0;
}

int scanbd_libusb_close(libusb_device_t* device)
{
    if (!device || !device->handle) return 0;
    libusb_release_interface((libusb_device_handle*)device->handle, device->interface);
    libusb_close((libusb_device_handle*)device->handle);
    return 0;
}

int scanbd_libusb_read(libusb_device_t* device, void* buffer, int bytecount)
{
    int actual;
    int r = libusb_bulk_transfer((libusb_device_handle*)device->handle, 
                                  (uint8_t)device->in_endpoint, (unsigned char*)buffer, bytecount, &actual, SCANBD_TIMEOUT_MS);
    if (r < 0) return r;
    return actual;
}

int scanbd_libusb_write(libusb_device_t* device, void* buffer, int bytecount)
{
    int actual;
    int r = libusb_bulk_transfer((libusb_device_handle*)device->handle, 
                                  (uint8_t)device->out_endpoint, (unsigned char*)buffer, bytecount, &actual, SCANBD_TIMEOUT_MS);
    if (r < 0) return r;
    return actual;
}

void scanbd_libusb_flush(libusb_device_t* device)
{
    libusb_clear_halt((libusb_device_handle*)device->handle, device->in_endpoint);
}

int scanbd_libusb_control_msg(libusb_device_t* device, int requesttype, int request, int value, int index, void* bytes, int size)
{
    int r = libusb_control_transfer((libusb_device_handle*)device->handle, 
                                     requesttype, request, value, index, 
                                     (unsigned char*)bytes, size, SCANBD_TIMEOUT_MS);
    if (r < 0) return -1;
    return r;
}

void scanbd_libusb_exit(libusb_handle_t* handle)
{
    if (!handle) return;
    if (--invocation_count <= 0) {
        syslog(LOG_INFO, "libusbi: shutting down...");
        if (global_ctx) libusb_exit(global_ctx);
    }
    free(handle);
}

