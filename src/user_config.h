#pragma once

#include <stdint.h>

namespace user_config {

// Per-device BLE identity. Set this before flashing each watch (e.g., "W01", "W02").
constexpr char watch_id[] = "W01";

// Battery sample/log interval for BLE battery history export.
constexpr uint32_t battery_log_interval_seconds = 60;

// Persistent flush interval for battery history.
constexpr uint32_t battery_log_persist_interval_seconds = 600;

// Power-button behavior.
constexpr bool button_press_show_battery_screen = true;
constexpr bool button_press_vibrate = false;
constexpr uint32_t button_press_screen_duration_ms = 2000;
constexpr uint32_t button_press_vibration_duration_ms = 500;
constexpr uint16_t button_press_screen_background_rgb565 = 0x07E0;  // Green
constexpr uint16_t button_press_screen_text_rgb565 = 0x0000;        // Black

}  // namespace user_config
