#include "weblog.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace {

const size_t kLogBufSize = 4096;
char logBuf[kLogBufSize];
size_t logHead = 0;
size_t logLen = 0;

void appendByte(char c) {
  if (logLen < kLogBufSize) {
    logBuf[(logHead + logLen) % kLogBufSize] = c;
    logLen++;
  } else {
    logBuf[logHead] = c;
    logHead = (logHead + 1) % kLogBufSize;
  }
}

}  // namespace

void weblog_begin() {
  logHead = 0;
  logLen = 0;
}

void weblog_printf(const char* fmt, ...) {
  char tmp[256];
  va_list args;
  va_start(args, fmt);
  vsnprintf(tmp, sizeof(tmp), fmt, args);
  va_end(args);

  Serial.print(tmp);
  for (size_t i = 0; tmp[i] && i < sizeof(tmp) - 1; i++)
    appendByte(tmp[i]);
}

void weblog_println(const char* s) {
  weblog_printf("%s\n", s ? s : "");
}

String weblog_snapshot() {
  String out;
  out.reserve(logLen);
  for (size_t i = 0; i < logLen; i++) {
    out += logBuf[(logHead + i) % kLogBufSize];
  }
  return out;
}
