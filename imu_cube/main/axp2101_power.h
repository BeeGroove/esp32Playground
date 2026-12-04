#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"

/** Enable AXP2101 LDOs commonly used by LCD/touch on this board. */
esp_err_t axp2101_enable_board_rails(i2c_master_bus_handle_t bus);
