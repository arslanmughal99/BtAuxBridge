#pragma once

#include "esp_err.h"

// Brings up the Bluetooth Classic (Bluedroid) stack as an A2DP sink and makes
// the device discoverable/connectable. Blocks until the stack is up.
esp_err_t bt_sink_init(void);
