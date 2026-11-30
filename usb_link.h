// usb_link.h - framed protocol over the USB-C serial port
#pragma once
#include <Arduino.h>

void usbBegin();
void usbLoop();
bool usbConnected();
