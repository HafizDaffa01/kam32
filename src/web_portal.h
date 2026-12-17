#pragma once

#include <Arduino.h>

enum DeviceMode { MODE_CAM, MODE_WEB };

void web_portal_begin();
void web_portal_poll();
DeviceMode web_portal_mode();
bool web_portal_is_busy();
const char* web_portal_ssid();
const char* web_portal_pass();
