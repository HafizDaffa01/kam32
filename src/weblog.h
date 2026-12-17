#pragma once

#include <Arduino.h>

// Ring buffer log 4 KB di RAM; weblog_* juga menulis ke Serial.
void weblog_begin();
void weblog_printf(const char* fmt, ...);
void weblog_println(const char* s);
String weblog_snapshot();
