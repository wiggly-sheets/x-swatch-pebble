#pragma once

#include <pebble.h>

#define XS_PERSIST_SETTINGS 1
#define XS_PERSIST_WEATHER 2
#define XS_BLOB_LEN 23
#define XS_BLOB_VERSION 1
#define XS_WEATHER_STALE_SEC (20 * 60)

enum {
  XS_DATE_OFF = 0,
  XS_DATE_DAY = 1,      // 13
  XS_DATE_WEEKDAY = 2,  // Tue 13
  XS_DATE_MDY = 3,      // 12/13/26
  XS_DATE_DMY = 4,      // 13/12/26
  XS_DATE_MODE_COUNT = 5
};

enum {
  XS_CORNER_OFF = 0,
  XS_CORNER_TL = 1,
  XS_CORNER_TR = 2,
  XS_CORNER_BL = 3,
  XS_CORNER_BR = 4,
  XS_CORNER_LEFT = 5,       // middle of the left side (9 o'clock)
  XS_CORNER_DATE_LEFT = 6,  // beside the date (or at 3 o'clock when the date is off)
  XS_CORNER_DATE_RIGHT = 7,
  XS_CORNER_DATE_ABOVE = 8,
  XS_CORNER_DATE_BELOW = 9
};

enum {
  XS_UNIT_C = 0,
  XS_UNIT_F = 1
};

// Seconds hand display mode.
enum {
  XS_SEC_OFF = 0,
  XS_SEC_ALWAYS = 1,
  XS_SEC_ACTIVE = 2  // only while the watch is lit up / active, for sec_timeout seconds
};

// Bottom wordmark.
enum {
  XS_LOGO_OFF = 0,
  XS_LOGO_SWATCH = 1,  // swatch SWISS
  XS_LOGO_PEBBLE = 2   // pebble OS
};

// Optional inscription along the top of the dial.
enum {
  XS_TOP_OFF = 0,
  XS_TOP_PEBBLE = 1,  // © PEBBLE 2027
  XS_TOP_SWATCH = 2   // © 1987 SWATCH AG
};

// Battery percentage placement relative to the battery icon.
enum {
  XS_PCT_OFF = 0,
  XS_PCT_ABOVE = 1,
  XS_PCT_BELOW = 2,
  XS_PCT_LEFT = 3,
  XS_PCT_RIGHT = 4
};

typedef struct {
  uint8_t sec_mode;
  uint8_t sec_timeout;
  uint8_t logo_mode;
  uint8_t date_mode;
  uint8_t batt_corner;
  uint8_t bt_corner;
  uint8_t weather_corner;
  uint8_t temp_unit;
  uint8_t weather_icon;
  uint8_t batt_pct;
  uint8_t temp_show_unit;
  uint8_t top_text;
  uint32_t bg;
  uint32_t x_color;
  uint32_t sec_color;
  uint32_t hand_color;
} XsSettings;

extern XsSettings g_settings;
extern bool g_weather_valid;
extern int16_t g_weather_temp_c;
extern uint8_t g_weather_code;
extern int32_t g_weather_at;

void xs_settings_defaults(XsSettings *s);
void xs_settings_sanitize(XsSettings *s);
bool xs_settings_from_blob(XsSettings *s, const uint8_t *blob, size_t len);
void xs_settings_to_blob(const XsSettings *s, uint8_t *blob);
void xs_settings_load(void);
void xs_settings_save(void);
void xs_weather_load(void);
void xs_weather_save(void);
