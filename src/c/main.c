#include "face.h"
#include "xswatch.h"

static Window *s_window;
static Layer *s_canvas;
static struct tm s_now;
static bool s_bt_connected = true;
static int s_battery_percent = 100;
static time_t s_last_weather_request = 0;

static void request_weather_if_needed(bool force) {
  if (g_settings.weather_corner == XS_CORNER_OFF) return;
  time_t now = time(NULL);
  bool fresh = g_weather_valid && g_weather_at > 0 &&
               ((int32_t)now - g_weather_at <= XS_WEATHER_STALE_SEC);
  if (!force && fresh) return;
  if (!force && s_last_weather_request != 0 && now - s_last_weather_request < 30) return;
  DictionaryIterator *it = NULL;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) return;
  dict_write_uint8(it, MESSAGE_KEY_RequestWeather, 1);
  if (app_message_outbox_send() == APP_MSG_OK) {
    s_last_weather_request = now;
  }
}

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  s_now = *tick_time;
  if (s_canvas) layer_mark_dirty(s_canvas);
  request_weather_if_needed(false);
}

static void apply_tick_subscription(void) {
  TimeUnits units = g_settings.show_seconds ? SECOND_UNIT : MINUTE_UNIT;
  tick_timer_service_unsubscribe();
  tick_timer_service_subscribe(units, tick_handler);
}

static void battery_handler(BatteryChargeState state) {
  s_battery_percent = state.charge_percent;
  if (s_canvas) layer_mark_dirty(s_canvas);
}

static void connection_handler(bool connected) {
  if (connected != s_bt_connected) {
    s_bt_connected = connected;
    if (s_canvas) layer_mark_dirty(s_canvas);
  }
}

static void canvas_update_proc(Layer *layer, GContext *ctx) {
  face_draw(ctx, layer_get_bounds(layer), &s_now, s_bt_connected, s_battery_percent);
}

static void inbox_received_callback(DictionaryIterator *iterator, void *context) {
  bool redraw = false;

  Tuple *t = dict_find(iterator, MESSAGE_KEY_Settings);
  if (t && t->type == TUPLE_BYTE_ARRAY) {
    XsSettings ns;
    if (xs_settings_from_blob(&ns, t->value->data, t->length)) {
      bool seconds_changed = (ns.show_seconds != g_settings.show_seconds);
      g_settings = ns;
      xs_settings_save();
      if (seconds_changed) apply_tick_subscription();
      redraw = true;
      request_weather_if_needed(false);
    }
  }

  bool weather_updated = false;
  t = dict_find(iterator, MESSAGE_KEY_TemperatureC);
  if (t) {
    g_weather_temp_c = (int16_t)t->value->int32;
    weather_updated = true;
  }
  t = dict_find(iterator, MESSAGE_KEY_WeatherCode);
  if (t) {
    g_weather_code = (uint8_t)t->value->int32;
    weather_updated = true;
  }
  t = dict_find(iterator, MESSAGE_KEY_WeatherAt);
  if (t) {
    g_weather_at = t->value->int32;
    weather_updated = true;
  }
  if (weather_updated) {
    g_weather_valid = true;
    xs_weather_save();
    redraw = true;
  }

  if (redraw && s_canvas) layer_mark_dirty(s_canvas);
}

static void inbox_dropped_callback(AppMessageResult reason, void *context) {}
static void outbox_sent_callback(DictionaryIterator *iterator, void *context) {}

static void outbox_failed_callback(DictionaryIterator *iterator, AppMessageResult reason,
                                   void *context) {
  s_last_weather_request = 0;
}

static void send_hello(void) {
  DictionaryIterator *it = NULL;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) return;
  dict_write_uint8(it, MESSAGE_KEY_Hello, 1);
  app_message_outbox_send();
}

static void init(void) {
  xs_settings_load();
  xs_weather_load();
  time_t now = time(NULL);
  struct tm *lt = localtime(&now);
  if (lt) s_now = *lt;
  BatteryChargeState b = battery_state_service_peek();
  s_battery_percent = b.charge_percent;
  s_bt_connected = connection_service_peek_pebble_app_connection();

  app_message_register_inbox_received(inbox_received_callback);
  app_message_register_inbox_dropped(inbox_dropped_callback);
  app_message_register_outbox_sent(outbox_sent_callback);
  app_message_register_outbox_failed(outbox_failed_callback);
  app_message_open(256, 64);

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  Layer *root = window_get_root_layer(s_window);
  GRect bounds = layer_get_bounds(root);
  s_canvas = layer_create(bounds);
  layer_set_update_proc(s_canvas, canvas_update_proc);
  layer_add_child(root, s_canvas);
  window_stack_push(s_window, true);

  apply_tick_subscription();
  battery_state_service_subscribe(battery_handler);
  connection_service_subscribe(
      (ConnectionHandlers){.pebble_app_connection_handler = connection_handler});

  send_hello();
  request_weather_if_needed(false);
}

static void deinit(void) {
  tick_timer_service_unsubscribe();
  battery_state_service_unsubscribe();
  connection_service_unsubscribe();
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();
  deinit();
  return 0;
}
