/* X Swatch watchface phone-side code.
 * Owns the stored settings and the weather cache, talks to the config page and
 * pushes settings / weather to the watch over AppMessage.
 */
var SETTINGS_KEY = 'xswatch.settings';
var WEATHER_KEY = 'xswatch.weather';
var STALE_MS = 14 * 60 * 1000;
var REFRESH_MS = 15 * 60 * 1000;
var ATTEMPT_GAP_MS = 30 * 1000;
var BW_PLATFORMS = { aplite: true, diorite: true, flint: true };
var HEX_RE = /^#[0-9A-Fa-f]{6}$/;

var DEFAULTS = {
  secMode: 0,
  secTimeout: 10,
  logoMode: 1,
  dateMode: 1,
  battCorner: 2,
  btCorner: 1,
  weatherCorner: 0,
  tempUnit: 0,
  weatherIcon: false,
  battPct: 0,
  tempShowUnit: false,
  topText: 0,
  bg: '#FFFFFF',
  xColor: '#000000',
  secColor: '#FF0000',
  handColor: '#FFFFFF'
};

function watchPlatform() {
  try {
    var info = Pebble.getActiveWatchInfo && Pebble.getActiveWatchInfo();
    if (info && info.platform) return info.platform;
  } catch (e) {}
  return 'basalt';
}

function isColorPlatform() {
  return !BW_PLATFORMS[watchPlatform()];
}

function hexToRgb(hex) {
  return [parseInt(hex.substr(1, 2), 16), parseInt(hex.substr(3, 2), 16), parseInt(hex.substr(5, 2), 16)];
}

function luma(hex) {
  var c = hexToRgb(hex);
  return (c[0] * 30 + c[1] * 59 + c[2] * 11) / 100;
}

function clampInt(value, lo, hi, fallback) {
  var n = parseInt(value, 10);
  if (isNaN(n) || n < lo || n > hi) return fallback;
  return n;
}

function normHex(value, fallback) {
  return (typeof value === 'string' && HEX_RE.test(value)) ? value.toUpperCase() : fallback;
}

function normalizeSettings(input) {
  input = input || {};
  var s = {};
  var sm = input.secMode;
  if (sm === undefined && input.showSeconds !== undefined) {
    sm = (input.showSeconds === true || input.showSeconds === 1 ||
          input.showSeconds === '1' || input.showSeconds === 'true') ? 1 : 0;
  }
  s.secMode = clampInt(sm === true ? 1 : (sm === false ? 0 : sm), 0, 2, DEFAULTS.secMode);
  var st = parseInt(input.secTimeout, 10);
  s.secTimeout = (st === 5 || st === 15 || st === 30 || st === 60) ? st : DEFAULTS.secTimeout;
  s.logoMode = clampInt(input.logoMode === undefined ? DEFAULTS.logoMode : input.logoMode, 0, 2, DEFAULTS.logoMode);
  s.dateMode = clampInt(input.dateMode, 0, 4, DEFAULTS.dateMode);
  s.battCorner = clampInt(input.battCorner, 0, 5, DEFAULTS.battCorner);
  s.btCorner = clampInt(input.btCorner, 0, 5, DEFAULTS.btCorner);
  s.weatherCorner = clampInt(input.weatherCorner, 0, 5, DEFAULTS.weatherCorner);
  s.tempUnit = clampInt(input.tempUnit, 0, 1, DEFAULTS.tempUnit);
  s.weatherIcon = !!(input.weatherIcon === true || input.weatherIcon === 1 ||
                     input.weatherIcon === '1' || input.weatherIcon === 'true');
  s.battPct = clampInt(input.battPct, 0, 4, DEFAULTS.battPct);
  s.tempShowUnit = !!(input.tempShowUnit === true || input.tempShowUnit === 1 ||
                      input.tempShowUnit === '1' || input.tempShowUnit === 'true');
  var tt = input.topText;
  if (tt === undefined && input.copyright !== undefined) tt = input.copyright ? 1 : 0;
  s.topText = clampInt(tt === true ? 1 : (tt === false ? 0 : tt), 0, 2, 0);
  s.bg = normHex(input.bg, DEFAULTS.bg);
  s.xColor = normHex(input.xColor, DEFAULTS.xColor);
  s.secColor = normHex(input.secColor, DEFAULTS.secColor);
  s.handColor = normHex(input.handColor, DEFAULTS.handColor);
  if (!isColorPlatform()) {
    var dark = luma(s.bg) < 128;
    s.bg = dark ? '#000000' : '#FFFFFF';
    s.xColor = dark ? '#FFFFFF' : '#000000';
    s.secColor = s.xColor;
    s.handColor = '#FFFFFF';
  }
  return s;
}

function loadSettings() {
  var raw = null;
  try {
    raw = JSON.parse(localStorage.getItem(SETTINGS_KEY) || 'null');
  } catch (e) {
    raw = null;
  }
  return normalizeSettings(raw || {});
}

function saveSettings(s) {
  try {
    localStorage.setItem(SETTINGS_KEY, JSON.stringify(s));
  } catch (e) {}
}

function encodeSettingsBlob(s) {
  var bg = hexToRgb(s.bg), x = hexToRgb(s.xColor), sec = hexToRgb(s.secColor);
  var hand = hexToRgb(s.handColor);
  return [1, s.secMode, s.dateMode, s.battCorner, s.btCorner, s.weatherCorner,
          s.tempUnit, bg[0], bg[1], bg[2], x[0], x[1], x[2], sec[0], sec[1], sec[2],
          s.weatherIcon ? 1 : 0,
          (s.battPct & 7) | (s.tempShowUnit ? 8 : 0) | ((s.topText & 3) << 4),
          hand[0], hand[1], hand[2], s.secTimeout, s.logoMode];
}

function sendSettingsToWatch(s) {
  Pebble.sendAppMessage({ Settings: encodeSettingsBlob(s) }, function () {},
    function (e) { console.log('xswatch: settings send failed ' + JSON.stringify(e)); });
}

// ---------------------------------------------------------------- weather

var weather = null;
var fetching = false;
var lastAttemptAt = 0;

function loadWeather() {
  try {
    var w = JSON.parse(localStorage.getItem(WEATHER_KEY) || 'null');
    if (w && typeof w.tempC === 'number' && typeof w.at === 'number') {
      weather = { tempC: w.tempC, code: w.code || 0, at: w.at };
    }
  } catch (e) {}
}

function saveWeather(w) {
  weather = w;
  try {
    localStorage.setItem(WEATHER_KEY, JSON.stringify(w));
  } catch (e) {}
}

function weatherFresh() {
  return !!(weather && weather.at > Date.now() - STALE_MS);
}

function sendWeatherToWatch() {
  if (!weather) return;
  Pebble.sendAppMessage({
    TemperatureC: Math.round(weather.tempC),
    WeatherCode: weather.code || 0,
    WeatherAt: Math.floor(weather.at / 1000)
  }, function () {}, function (e) { console.log('xswatch: weather send failed ' + JSON.stringify(e)); });
}

function fetchWeather(force) {
  if (fetching) return;
  if (!force && weatherFresh()) {
    sendWeatherToWatch();
    return;
  }
  var now = Date.now();
  if (now - lastAttemptAt < ATTEMPT_GAP_MS) return;
  lastAttemptAt = now;
  fetching = true;
  var guard = setTimeout(function () {
    if (fetching) {
      fetching = false;
      console.log('xswatch: weather fetch timed out');
    }
  }, 30000);

  function finish(msg) {
    if (msg) console.log('xswatch: weather ' + msg);
    fetching = false;
    clearTimeout(guard);
  }

  function fetchAt(lat, lon) {
    var url = 'https://api.open-meteo.com/v1/forecast?latitude=' + lat.toFixed(4) +
      '&longitude=' + lon.toFixed(4) + '&current=temperature_2m,weather_code';
    var xhr = new XMLHttpRequest();
    xhr.open('GET', url, true);
    xhr.timeout = 15000;
    xhr.onload = function () {
      if (xhr.status >= 200 && xhr.status < 300) {
        try {
          var data = JSON.parse(xhr.responseText);
          var cur = data && data.current;
          if (!cur || typeof cur.temperature_2m !== 'number') throw new Error('bad payload');
          saveWeather({ tempC: cur.temperature_2m, code: cur.weather_code || 0, at: Date.now() });
          finish();
          sendWeatherToWatch();
        } catch (err) {
          finish('parse error ' + err);
        }
      } else {
        finish('http ' + xhr.status);
      }
    };
    xhr.onerror = function () { finish('network error'); };
    xhr.ontimeout = function () { finish('timeout'); };
    xhr.send();
  }

  if (!navigator.geolocation || !navigator.geolocation.getCurrentPosition) {
    finish('geolocation unavailable');
    return;
  }
  navigator.geolocation.getCurrentPosition(function (pos) {
    fetchAt(pos.coords.latitude, pos.coords.longitude);
  }, function (err) {
    finish('location error ' + (err && err.message ? err.message : ''));
  }, { enableHighAccuracy: false, timeout: 12000, maximumAge: 30 * 60 * 1000 });
}

// ---------------------------------------------------------------- events

Pebble.addEventListener('ready', function () {
  console.log('xswatch: pkjs ready on ' + watchPlatform());
  var s = loadSettings();
  sendSettingsToWatch(s);
  loadWeather();
  if (s.weatherCorner !== 0) fetchWeather(false);
});

Pebble.addEventListener('appmessage', function (e) {
  var payload = (e && e.payload) || {};
  if (payload.RequestWeather !== undefined) {
    var s = loadSettings();
    if (s.weatherCorner !== 0) fetchWeather(false);
  }
  if (payload.Hello !== undefined) {
    var hs = loadSettings();
    sendSettingsToWatch(hs);
    loadWeather();
    if (hs.weatherCorner !== 0) fetchWeather(false);
  }
});

Pebble.addEventListener('configmessage', function (event) {
  var message = (event && (event.data || event.message)) || {};
  var respond = (event && typeof event.respond === 'function') ? event.respond : function () {};
  if (message.type === 'getSettings') {
    var s = loadSettings();
    loadWeather();
    respond({
      ok: true,
      settings: s,
      platform: watchPlatform(),
      color: isColorPlatform(),
      weather: weather ? { tempC: weather.tempC, code: weather.code, at: weather.at } : null
    });
    return;
  }
  if (message.type === 'setSettings') {
    var ns = normalizeSettings(message.settings || {});
    saveSettings(ns);
    sendSettingsToWatch(ns);
    if (ns.weatherCorner !== 0) fetchWeather(false);
    respond({ ok: true, settings: ns, platform: watchPlatform(), color: isColorPlatform() });
    return;
  }
  respond({ ok: false, error: 'unknown message' });
});

// Classic Pebble app fallback: settings UI opens in a webview and returns JSON.
var CONFIG_URL = '';

Pebble.addEventListener('showConfiguration', function () {
  var s = loadSettings();
  if (!CONFIG_URL) {
    console.log('xswatch: no hosted config page configured for this app');
    return;
  }
  Pebble.openURL(CONFIG_URL + '?s=' + encodeURIComponent(JSON.stringify(s)) +
                 '&color=' + (isColorPlatform() ? '1' : '0'));
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response || e.response === 'CANCELLED') return;
  try {
    var parsed = JSON.parse(decodeURIComponent(e.response));
    var ns = normalizeSettings(parsed);
    saveSettings(ns);
    sendSettingsToWatch(ns);
    if (ns.weatherCorner !== 0) fetchWeather(false);
  } catch (err) {
    console.log('xswatch: bad webview response ' + err);
  }
});

setInterval(function () {
  if (loadSettings().weatherCorner !== 0) fetchWeather(false);
}, REFRESH_MS);
