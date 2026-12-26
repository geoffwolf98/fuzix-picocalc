#ifndef WIFILOG_H
#define WIFILOG_H
#include <stdint.h>
#include "pico_ioctl.h"
extern void wifi_log(const struct wifi_status *w, uint32_t now);
#endif
