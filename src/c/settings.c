#include "xswatch.h"

#include <string.h>

XsSettings g_settings;
bool g_weather_valid = false;
int16_t g_weather_temp_c = 0;
uint8_t g_weather_code = 0;
int32_t g_weather_at = 0;

#ifndef PBL_COLOR
static uint32_t luma(uint32_t rgb) {
  uint32_t r = (rgb >> 16) & 0xFF;
  uint32_t g = (rgb >> 8) & 0xFF;
  uint32_t b = rgb & 0xFF;
  return (r * 30 + g * 59 + b * 11) / 100;
}
#endif

void xs_settings_defaults(XsSettings *s) {
  s->sec_mode = XS_SEC_OFF;
  s->sec_timeout = 10;
  s->logo_mode = XS_LOGO_SWATCH;
  s->date_mode = XS_DATE_DAY;
  s->batt_corner = XS_CORNER_TR;
  s->bt_corner = XS_CORNER_TL;
  s->weather_corner = XS_CORNER_OFF;
  s->temp_unit = XS_UNIT_C;
  s->weather_icon = 0;
  s->batt_pct = XS_PCT_OFF;
  s->temp_show_unit = 0;
  s->top_text = XS_TOP_OFF;
  s->bg = 0xFFFFFF;
  s->x_color = 0x000000;
  s->sec_color = 0xFF0000;
  s->hand_color = 0xFFFFFF;
}

void xs_settings_sanitize(XsSettings *s) {
  if (s->sec_mode > XS_SEC_ACTIVE) s->sec_mode = XS_SEC_OFF;
  if (s->sec_timeout < 3 || s->sec_timeout > 120) s->sec_timeout = 10;
  if (s->logo_mode > XS_LOGO_PEBBLE) s->logo_mode = XS_LOGO_SWATCH;
  if (s->date_mode >= XS_DATE_MODE_COUNT) s->date_mode = XS_DATE_DAY;
  if (s->batt_corner > XS_CORNER_DATE_BELOW) s->batt_corner = XS_CORNER_OFF;
  if (s->bt_corner > XS_CORNER_DATE_BELOW) s->bt_corner = XS_CORNER_OFF;
  if (s->weather_corner > XS_CORNER_DATE_BELOW) s->weather_corner = XS_CORNER_OFF;
  if (s->temp_unit > XS_UNIT_F) s->temp_unit = XS_UNIT_C;
  s->weather_icon = s->weather_icon ? 1 : 0;
  if (s->batt_pct > XS_PCT_RIGHT) s->batt_pct = XS_PCT_OFF;
  s->temp_show_unit = s->temp_show_unit ? 1 : 0;
  if (s->top_text > XS_TOP_SWATCH) s->top_text = XS_TOP_OFF;
  s->bg &= 0xFFFFFF;
  s->x_color &= 0xFFFFFF;
  s->sec_color &= 0xFFFFFF;
  s->hand_color &= 0xFFFFFF;

#ifndef PBL_COLOR
  bool dark = luma(s->bg) < 128;
  s->bg = dark ? 0x000000 : 0xFFFFFF;
  s->x_color = dark ? 0xFFFFFF : 0x000000;
  s->sec_color = s->x_color;
  s->hand_color = 0xFFFFFF;
#endif
}

bool xs_settings_from_blob(XsSettings *s, const uint8_t *blob, size_t len) {
  // 16- to 18-byte blobs are older layouts without the newer flags.
  if (!blob || len < 16 || len > XS_BLOB_LEN) return false;
  if (blob[0] != XS_BLOB_VERSION) return false;
  s->sec_mode = blob[1];  // older blobs stored 0/1 for seconds off/always
  s->date_mode = blob[2];
  s->batt_corner = blob[3];
  s->bt_corner = blob[4];
  s->weather_corner = blob[5];
  s->temp_unit = blob[6];
  s->bg = ((uint32_t)blob[7] << 16) | ((uint32_t)blob[8] << 8) | blob[9];
  s->x_color = ((uint32_t)blob[10] << 16) | ((uint32_t)blob[11] << 8) | blob[12];
  s->sec_color = ((uint32_t)blob[13] << 16) | ((uint32_t)blob[14] << 8) | blob[15];
  s->weather_icon = (len >= 17) ? blob[16] : 0;
  s->batt_pct = (len >= 18) ? (blob[17] & 7) : XS_PCT_OFF;
  s->temp_show_unit = (len >= 18) ? ((blob[17] >> 3) & 1) : 0;
  s->top_text = (len >= 18) ? ((blob[17] >> 4) & 3) : XS_TOP_OFF;
  s->hand_color = (len >= 21) ? (((uint32_t)blob[18] << 16) | ((uint32_t)blob[19] << 8) | blob[20])
                              : 0xFFFFFF;
  s->sec_timeout = (len >= 22) ? blob[21] : 10;
  s->logo_mode = (len >= 23) ? blob[22] : XS_LOGO_SWATCH;
  xs_settings_sanitize(s);
  return true;
}

void xs_settings_to_blob(const XsSettings *s, uint8_t *blob) {
  memset(blob, 0, XS_BLOB_LEN);
  blob[0] = XS_BLOB_VERSION;
  blob[1] = s->sec_mode;
  blob[2] = s->date_mode;
  blob[3] = s->batt_corner;
  blob[4] = s->bt_corner;
  blob[5] = s->weather_corner;
  blob[6] = s->temp_unit;
  blob[7] = (s->bg >> 16) & 0xFF;
  blob[8] = (s->bg >> 8) & 0xFF;
  blob[9] = s->bg & 0xFF;
  blob[10] = (s->x_color >> 16) & 0xFF;
  blob[11] = (s->x_color >> 8) & 0xFF;
  blob[12] = s->x_color & 0xFF;
  blob[13] = (s->sec_color >> 16) & 0xFF;
  blob[14] = (s->sec_color >> 8) & 0xFF;
  blob[15] = s->sec_color & 0xFF;
  blob[16] = s->weather_icon ? 1 : 0;
  blob[17] = (s->batt_pct & 7) | (s->temp_show_unit ? 8 : 0) | ((s->top_text & 3) << 4);
  blob[18] = (s->hand_color >> 16) & 0xFF;
  blob[19] = (s->hand_color >> 8) & 0xFF;
  blob[20] = s->hand_color & 0xFF;
  blob[21] = s->sec_timeout;
  blob[22] = s->logo_mode;
}

void xs_settings_load(void) {
  xs_settings_defaults(&g_settings);
  uint8_t blob[XS_BLOB_LEN];
  int n = persist_read_data(XS_PERSIST_SETTINGS, blob, XS_BLOB_LEN);
  if (n >= 16 && n <= XS_BLOB_LEN) {
    XsSettings loaded;
    if (xs_settings_from_blob(&loaded, blob, (size_t)n)) {
      g_settings = loaded;
    }
  }
  xs_settings_sanitize(&g_settings);
}

void xs_settings_save(void) {
  uint8_t blob[XS_BLOB_LEN];
  xs_settings_to_blob(&g_settings, blob);
  persist_write_data(XS_PERSIST_SETTINGS, blob, XS_BLOB_LEN);
}

void xs_weather_load(void) {
  uint8_t blob[8];
  g_weather_valid = false;
  if (persist_read_data(XS_PERSIST_WEATHER, blob, sizeof(blob)) == (int)sizeof(blob)) {
    g_weather_temp_c = (int16_t)((uint16_t)blob[0] | ((uint16_t)blob[1] << 8));
    g_weather_code = blob[2];
    g_weather_at = (int32_t)((uint32_t)blob[4] | ((uint32_t)blob[5] << 8) |
                             ((uint32_t)blob[6] << 16) | ((uint32_t)blob[7] << 24));
    g_weather_valid = true;
  }
}

void xs_weather_save(void) {
  uint8_t blob[8];
  uint16_t t = (uint16_t)g_weather_temp_c;
  uint32_t at = (uint32_t)g_weather_at;
  blob[0] = t & 0xFF;
  blob[1] = (t >> 8) & 0xFF;
  blob[2] = g_weather_code;
  blob[3] = 0;
  blob[4] = at & 0xFF;
  blob[5] = (at >> 8) & 0xFF;
  blob[6] = (at >> 16) & 0xFF;
  blob[7] = (at >> 24) & 0xFF;
  persist_write_data(XS_PERSIST_WEATHER, blob, sizeof(blob));
}
