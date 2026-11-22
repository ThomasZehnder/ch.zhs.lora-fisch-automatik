#include "net.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include "config.h"
#include "params.h"
#include "powertest.h"

namespace {

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
uint32_t lastActivity = 0;
uint8_t slaveNumber = 0;  // aus devices.json, 0 = unbekannt
bool shutdownReq = false;
bool servoCycleReq = false;
bool jigCycleReq = false;
bool jigTestReq = false;
bool jigStopReq = false;
char hostName[40] = "fischautomatik";  // wird in connect() gesetzt

void onCommand(uint8_t* data, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, data, len)) return;

  const char* type = doc["type"] | "";
  if (strcmp(type, "wlan_off") == 0) {
    Serial.println("WLAN-Aus vom UI angefordert");
    shutdownReq = true;
  } else if (strcmp(type, "servo_cycle") == 0) {
    if (hw::mode() == Mode::Manual) {
      Serial.println("Servo-Zyklus vom UI angefordert");
      servoCycleReq = true;
    }
  } else if (strcmp(type, "jig_cycle") == 0) {
    if (hw::mode() == Mode::Manual) {
      Serial.println("Jigging-Zyklus vom UI angefordert");
      jigCycleReq = true;
    }
  } else if (strcmp(type, "jig_test") == 0) {
    // Test von der Seite Jigging-Parameter: unabhängig vom Modus
    Serial.println("Jigging-Test von der Seite Jigging-Parameter angefordert");
    jigTestReq = true;
  } else if (strcmp(type, "jig_stop") == 0) {
    // Stop gilt in jedem Modus; noch nicht gestartete Anforderungen verwerfen
    Serial.println("Jigging-Stop vom UI angefordert");
    jigCycleReq = false;
    jigTestReq = false;
    jigStopReq = true;
  } else if (strcmp(type, "mode") == 0) {
    const char* value = doc["value"] | "auto";
    hw::setMode(strcmp(value, "manual") == 0 ? Mode::Manual : Mode::Auto);
  } else if (strcmp(type, "servo") == 0) {
    if (doc["angle"].is<int>()) {
      int angle = doc["angle"].as<int>();
      Serial.printf("Servo-Befehl vom UI: %d°\n", angle);
      hw::servoRequest(angle);
    }
  } else if (strcmp(type, "params_get") == 0) {
    ws.textAll(params::toJson(true));
  } else if (strcmp(type, "params_set") == 0) {
    Serial.println("Parameter vom UI gespeichert");
    bool ok = params::update(doc["values"].as<JsonObjectConst>());
    ws.textAll(params::toJson(ok));
  } else if (strcmp(type, "params_reset") == 0) {
    Serial.println("Parameter auf Werkseinstellung zurückgesetzt");
    bool ok = params::resetDefaults();
    ws.textAll(params::toJson(ok));
  }
}

void onEvent(AsyncWebSocket* /*server*/, AsyncWebSocketClient* client, AwsEventType type,
             void* arg, uint8_t* data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      lastActivity = millis();
      Serial.printf("WS-Client %u verbunden\n", client->id());
      break;

    case WS_EVT_DISCONNECT:
      Serial.printf("WS-Client %u getrennt\n", client->id());
      if (ws.count() == 0) {
        // Letzter Client weg: Manuell-Modus verlassen, Servo nach 3 s ohne Signal
        hw::setMode(Mode::Auto);
      }
      break;

    case WS_EVT_DATA: {
      lastActivity = millis();
      AwsFrameInfo* info = (AwsFrameInfo*)arg;
      // Nur vollständige Textnachrichten in einem Frame auswerten
      if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
        onCommand(data, len);
      }
      break;
    }

    default:
      break;
  }
}

}  // namespace

namespace net {

bool connect(const char* ssid, const char* pass, uint32_t timeoutMs, const char* hostname) {
  strlcpy(hostName, hostname, sizeof(hostName));
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(hostName);
  WiFi.begin(ssid, pass);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - t0 > timeoutMs) {
      Serial.println("WLAN nicht erreichbar (Timeout), WLAN wird abgeschaltet");
      WiFi.disconnect(true, true);
      WiFi.mode(WIFI_OFF);
      return false;
    }
    delay(100);
  }
  Serial.print("WLAN verbunden, IP: ");
  Serial.println(WiFi.localIP());
  return true;
}

void setNumber(uint8_t number) {
  slaveNumber = number;
}

bool begin() {
  // LittleFS ist bereits durch params::begin() gemountet
  if (LittleFS.totalBytes() == 0) {
    Serial.println("LittleFS nicht verfügbar");
    return false;
  }
  // Lasttest zuerst registrieren, damit /powertest/ nicht vom Slave-Frontend verdeckt wird
  powertest::attach(server);
  // Webfrontend liegt in data/slave/ (auf LittleFS unter /slave/)
  server.serveStatic("/", LittleFS, "/slave/").setDefaultFile("index.html");
  ws.onEvent(onEvent);
  server.addHandler(&ws);
  server.begin();

  if (MDNS.begin(hostName)) {
    MDNS.addService("http", "tcp", 80);
  }
  lastActivity = millis();
  Serial.printf("Webfrontend: http://%s.local/ oder http://%s/\n", hostName,
                WiFi.localIP().toString().c_str());
  return true;
}

void stop() {
  ws.closeAll();
  server.end();
  MDNS.end();
  WiFi.disconnect(true, true);
  WiFi.mode(WIFI_OFF);
}

void loop() {
  ws.cleanupClients();
}

bool shutdownRequested() {
  return shutdownReq;
}

bool takeServoCycleRequest() {
  bool r = servoCycleReq;
  servoCycleReq = false;
  return r;
}

bool takeJigCycleRequest() {
  bool r = jigCycleReq;
  jigCycleReq = false;
  return r;
}

bool takeJigTestRequest() {
  bool r = jigTestReq;
  jigTestReq = false;
  return r;
}

bool takeJigStopRequest() {
  bool r = jigStopReq;
  jigStopReq = false;
  return r;
}

uint32_t clients() {
  return ws.count();
}

uint32_t idleMs() {
  return millis() - lastActivity;
}

void broadcast(const Telemetry& t, uint32_t tiltCount, int32_t tiltLastS, const char* lora,
               int rssiSlaveDbm, int rssiMasterDbm) {
  if (ws.count() == 0) return;

  JsonDocument doc;
  doc["type"] = "telemetry";
  doc["number"] = slaveNumber;
  // NaN wird von ArduinoJson als null serialisiert
  doc["temp_air"] = (double)t.tempAir;
  doc["temp_water"] = (double)t.tempWater;
  doc["tilt_count"] = tiltCount;
  doc["tilt_last_s"] = tiltLastS;
  doc["lora"] = lora;
  // Feldstärke in dBm, null = unbekannt
  if (rssiSlaveDbm) doc["rssi_slave"] = rssiSlaveDbm; else doc["rssi_slave"] = nullptr;
  if (rssiMasterDbm) doc["rssi_master"] = rssiMasterDbm; else doc["rssi_master"] = nullptr;
  doc["mode"] = hw::mode() == Mode::Manual ? "manual" : "auto";
  int angle = hw::servoAngle();
  doc["servo"] = angle;  // letzter Winkel, -1 = noch keiner
  doc["servo_on"] = hw::servoPoweredNow();
  doc["jig"] = hw::jigActive();  // Jigging-Zyklus läuft

  // Restzeit bis zur automatischen Abschaltung (Inaktivität)
  uint32_t idle = idleMs();
  uint32_t limit = (uint32_t)params::get().webInactivityMs;
  doc["timeout_s"] = idle < limit ? (limit - idle) / 1000 : 0;

  String out;
  serializeJson(doc, out);
  ws.textAll(out);
}

}  // namespace net
