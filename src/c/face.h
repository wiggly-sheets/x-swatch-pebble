#pragma once

#include <pebble.h>

void face_draw(GContext *ctx, GRect bounds, const struct tm *now, bool bt_connected, int battery_percent, bool seconds_visible);
