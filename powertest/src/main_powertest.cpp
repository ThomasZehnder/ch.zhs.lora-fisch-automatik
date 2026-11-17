#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include "credentials.h"

// Eigenständige Test-Firmware: nur der Lastausgang (GPIO 18, BC337).
// Webseite unter /powertest/ (data/powertest/). Modus, Pulsdauer und Pausendauer
// wirken sofort. Mit "Speichern" bleiben sie nach dem Neustart erhalten.

namespace {

constexpr uint8_t  PIN_LOAD = 18;
constexpr char     PARAMS_FILE[] = "/powertest.json";
constexpr char     HOSTNAME[] = "powertest";
constexpr char     AP_SSID[] = "Powertest";
constexpr uint32_t WIFI_TIMEOUT_MS = 30000;

constexpr uint32_t PULSE_MIN_MS = 10;
constexpr uint32_t PULSE_MAX_MS = 60000;
constexpr uint32_t PAUSE_MIN_MS = 10;
constexpr uint32_t PAUSE_MAX_MS = 600000;
constexpr uint32_t PULSE_DEFAULT_MS = 50;
constexpr uint32_t PAUSE_DEFAULT_MS = 10000;

constexpr uint32_t STATE_INTERVAL_MS = 500;

enum class Mode : uint8_t { Off, On, Pulse };

struct Settings {
  Mode mode = Mode::Off;
  uint32_t pulseMs = PULSE_DEFAULT_MS;
  uint32_t pauseMs = PAUSE_DEFAULT_MS;
};

Settings cfg;
bool outOn = false;
uint32_t phaseStart = 0;
uint32_t lastStateMs = 0;

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

const char* modeName(Mode m) {
  switch (m) {
    case Mode::On:    return "on";
    case Mode::Pulse: return "pulse";
    default:          return "off";
  }
}

bool parseMode(const char* s, Mode& out) {
  if (strcmp(s, "off") == 0)        out = Mode::Off;
  else if (strcmp(s, "on") == 0)    out = Mode::On;
  else if (strcmp(s, "pulse") == 0) out = Mode::Pulse;
  else return false;
  return true;
}

uint32_t clampU(int32_t v, uint32_t lo, uint32_t hi) {
  if (v < (int32_t)lo) return lo;
  if (v > (int32_t)hi) return hi;
  return (uint32_t)v;
}

void setOutput(bool on) {
  outOn = on;
  digitalWrite(PIN_LOAD, on ? HIGH : LOW);
}

// Moduswechsel. Das Pulsmuster beginnt mit einem Puls.
void setMode(Mode m) {
  cfg.mode = m;
  phaseStart = millis();
  setOutput(m == Mode::On || m == Mode::Pulse);
}

// Wird in loop() aufgerufen. Nicht blockierend.
void updateOutput() {
  if (cfg.mode != Mode::Pulse) return;
  uint32_t el = millis() - phaseStart;
  if (outOn && el >= cfg.pulseMs) {
    setOutput(false);
    phaseStart = millis();
  } else if (!outOn && el >= cfg.pauseMs) {
    setOutput(true);
    phaseStart = millis();
  }
}

// Bekannte Felder aus o in s übernehmen, Werte auf den erlaubten Bereich begrenzen
void readValues(JsonObjectConst o, Settings& s) {
  Mode m;
  if (parseMode(o["mode"] | "", m)) s.mode = m;
  if (o["pulse_ms"].is<int32_t>()) s.pulseMs = clampU(o["pulse_ms"].as<int32_t>(), PULSE_MIN_MS, PULSE_MAX_MS);
  if (o["pause_ms"].is<int32_t>()) s.pauseMs = clampU(o["pause_ms"].as<int32_t>(), PAUSE_MIN_MS, PAUSE_MAX_MS);
}

// Live-Änderung aus dem Frontend (nicht gespeichert)
void applyLive(JsonObjectConst o) {
  Mode old = cfg.mode;
  readValues(o, cfg);
  if (cfg.mode != old) {
    setMode(cfg.mode);
  }
}

void loadSettings() {
  cfg = Settings{};
  File f = LittleFS.open(PARAMS_FILE, "r");
  if (!f) {
    Serial.println("powertest.json fehlt, Werkseinstellung");
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) {
    Serial.printf("powertest.json fehlerhaft (%s), Werkseinstellung\n", err.c_str());
    cfg = Settings{};
    return;
  }
  readValues(doc.as<JsonObjectConst>(), cfg);
  Serial.println("powertest.json geladen");
}

bool saveSettings() {
  File f = LittleFS.open(PARAMS_FILE, "w");
  if (!f) return false;
  JsonDocument doc;
  doc["mode"] = modeName(cfg.mode);
  doc["pulse_ms"] = cfg.pulseMs;
  doc["pause_ms"] = cfg.pauseMs;
  bool ok = serializeJson(doc, f) > 0;
  f.close();
  return ok;
}

String stateJson() {
  JsonDocument doc;
  doc["type"] = "state";
  doc["mode"] = modeName(cfg.mode);
  doc["pulse_ms"] = cfg.pulseMs;
  doc["pause_ms"] = cfg.pauseMs;
  doc["out"] = outOn;
  String s;
  serializeJson(doc, s);
  return s;
}

String resultJson(const char* what, bool ok) {
  JsonDocument doc;
  doc["type"] = "result";
  doc["what"] = what;
  doc["ok"] = ok;
  String s;
  serializeJson(doc, s);
  return s;
}

void onCommand(uint8_t* data, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, data, len)) return;
  const char* type = doc["type"] | "";

  if (strcmp(type, "get") == 0) {
    ws.textAll(stateJson());
  } else if (strcmp(type, "set") == 0) {
    applyLive(doc.as<JsonObjectConst>());
    ws.textAll(stateJson());
  } else if (strcmp(type, "save") == 0) {
    bool ok = saveSettings();
    Serial.printf("Speichern: %s\n", ok ? "ok" : "FEHLER");
    ws.textAll(resultJson("save", ok));
    ws.textAll(stateJson());
  } else if (strcmp(type, "factory") == 0) {
    cfg = Settings{};
    setMode(cfg.mode);
    bool ok = saveSettings();
    Serial.printf("Werkseinstellung: %s\n", ok ? "ok" : "FEHLER");
    ws.textAll(resultJson("factory", ok));
    ws.textAll(stateJson());
  }
}

void onEvent(AsyncWebSocket* /*server*/, AsyncWebSocketClient* client, AwsEventType type,
             void* arg, uint8_t* data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      Serial.printf("WS-Client %u verbunden\n", client->id());
      client->text(stateJson());
      break;
    case WS_EVT_DISCONNECT:
      Serial.printf("WS-Client %u getrennt\n", client->id());
      break;
    case WS_EVT_DATA: {
      AwsFrameInfo* info = (AwsFrameInfo*)arg;
      if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
        onCommand(data, len);
      }
      break;
    }
    default:
      break;
  }
}

bool connectClient() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - t0 > WIFI_TIMEOUT_MS) {
      WiFi.disconnect(true, true);
      return false;
    }
    delay(100);
  }
  Serial.print("WLAN verbunden, IP: ");
  Serial.println(WiFi.localIP());
  return true;
}

void startAccessPoint() {
  WiFi.mode(WIFI_AP);
  bool ok = WiFi.softAP(AP_SSID);  // offen
  Serial.printf("Access Point '%s' %s, IP: %s\n", AP_SSID, ok ? "aktiv" : "FEHLER",
                WiFi.softAPIP().toString().c_str());
}

}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LOAD, OUTPUT);
  digitalWrite(PIN_LOAD, LOW);

  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS konnte nicht geladen werden");
  }
  loadSettings();
  setMode(cfg.mode);  // gespeicherter Modus, Ausgang entsprechend

  if (connectClient()) {
    Serial.println("Testseite: http://powertest.local/");
  } else {
    Serial.println("WLAN nicht erreichbar, starte Access Point");
    startAccessPoint();
  }
  if (MDNS.begin(HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
  }

  server.serveStatic("/", LittleFS, "/powertest/").setDefaultFile("index.html");
  ws.onEvent(onEvent);
  server.addHandler(&ws);
  server.begin();
  Serial.println("Powerbank-Test bereit");
}

void loop() {
  updateOutput();
  ws.cleanupClients();
  uint32_t now = millis();
  if (now - lastStateMs >= STATE_INTERVAL_MS) {
    lastStateMs = now;
    if (ws.count() > 0) ws.textAll(stateJson());
  }
}
