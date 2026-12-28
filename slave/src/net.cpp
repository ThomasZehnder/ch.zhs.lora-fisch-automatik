#include "net.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include "config.h"
#include "credentials.h"
#include "params.h"
#include "powertest.h"
#include "slog.h"
#include "temps.h"

// OTA-Passwort in credentials.h setzen: #define OTA_PASSWORD "..."
// Fehlt es, ist OTA ohne Passwort offen (Warnung im Log).
#ifndef OTA_PASSWORD
#define OTA_PASSWORD ""
#endif

namespace {

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
volatile uint32_t lastActivity = 0;  // wird im WebSocket-Task gesetzt, in loop() gelesen
char lastCmd[16] = "verbunden";  // Typ der letzten Bedienung, für das Log bei Timeout
uint8_t slaveNumber = 0;  // aus devices.json, 0 = unbekannt
bool shutdownReq = false;
bool servoCycleReq = false;
bool jigCycleReq = false;
bool jigTestReq = false;
bool jigStopReq = false;
char hostName[40] = "fischautomatik";  // wird in connect() gesetzt
bool otaStarted = false;
bool apMode = false;  // true: eigener Access Point, false: Station (WLAN)

// Adresse der aktiven Schnittstelle (Station oder Access Point)
String activeIp() {
  return apMode ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
}

// Liefert false, wenn der Befehl nicht als Bedienung zählt (Abfragen im Takt der Seite)
bool onCommand(uint8_t* data, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, data, len)) return true;

  const char* type = doc["type"] | "";
  if (strcmp(type, "temps_get") == 0) {
    // Die Temperaturseite fragt alle 2 s ab: hält den Slave nicht wach
    ws.textAll(temps::infoJson());
    return false;
  } else if (strcmp(type, "temps_set") == 0) {
    bool ok = temps::configure(doc["inputs"].as<JsonArrayConst>());
    JsonDocument r;
    r["type"] = "temps_saved";
    r["ok"] = ok;
    String out;
    serializeJson(r, out);
    ws.textAll(out);
    ws.textAll(temps::infoJson());
  } else if (strcmp(type, "wlan_off") == 0) {
    slog::out.println("WLAN-Aus vom UI angefordert");
    shutdownReq = true;
  } else if (strcmp(type, "servo_cycle") == 0) {
    if (hw::mode() == Mode::Manual) {
      slog::out.println("Servo-Zyklus vom UI angefordert");
      servoCycleReq = true;
    }
  } else if (strcmp(type, "jig_cycle") == 0) {
    if (hw::mode() == Mode::Manual) {
      slog::out.println("Jigging-Zyklus vom UI angefordert");
      jigCycleReq = true;
    }
  } else if (strcmp(type, "jig_test") == 0) {
    // Test von der Seite Jigging-Parameter: unabhängig vom Modus
    slog::out.println("Jigging-Test von der Seite Jigging-Parameter angefordert");
    jigTestReq = true;
  } else if (strcmp(type, "jig_stop") == 0) {
    // Stop gilt in jedem Modus; noch nicht gestartete Anforderungen verwerfen
    slog::out.println("Jigging-Stop vom UI angefordert");
    jigCycleReq = false;
    jigTestReq = false;
    jigStopReq = true;
  } else if (strcmp(type, "mode") == 0) {
    const char* value = doc["value"] | "auto";
    hw::setMode(strcmp(value, "manual") == 0 ? Mode::Manual : Mode::Auto);
  } else if (strcmp(type, "servo") == 0) {
    if (doc["angle"].is<int>()) {
      int angle = doc["angle"].as<int>();
      slog::out.printf("Servo-Befehl vom UI: %d°\n", angle);
      hw::servoRequest(angle);
    }
  } else if (strcmp(type, "params_get") == 0) {
    ws.textAll(params::toJson(true));
  } else if (strcmp(type, "params_set") == 0) {
    slog::out.println("Parameter vom UI gespeichert");
    bool ok = params::update(doc["values"].as<JsonObjectConst>());
    ws.textAll(params::toJson(ok));
  } else if (strcmp(type, "params_reset") == 0) {
    slog::out.println("Parameter auf Werkseinstellung zurückgesetzt");
    bool ok = params::resetDefaults();
    ws.textAll(params::toJson(ok));
  }
  strlcpy(lastCmd, type, sizeof(lastCmd));
  return true;
}

void onEvent(AsyncWebSocket* /*server*/, AsyncWebSocketClient* client, AwsEventType type,
             void* arg, uint8_t* data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      lastActivity = millis();
      strlcpy(lastCmd, "verbunden", sizeof(lastCmd));
      slog::out.printf("WS-Client %u verbunden\n", client->id());
      break;

    case WS_EVT_DISCONNECT:
      slog::out.printf("WS-Client %u getrennt\n", client->id());
      if (ws.count() == 0) {
        // Letzter Client weg: Manuell-Modus verlassen, Servo nach 3 s ohne Signal
        hw::setMode(Mode::Auto);
      }
      break;

    case WS_EVT_DATA: {
      AwsFrameInfo* info = (AwsFrameInfo*)arg;
      // Nur vollständige Textnachrichten in einem Frame auswerten
      if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
        if (onCommand(data, len)) lastActivity = millis();
      } else {
        lastActivity = millis();
      }
      break;
    }

    default:
      break;
  }
}

// OTA für Firmware (pio -t upload) und LittleFS (pio -t uploadfs) über espota.
// Nur im Wartungsmodus erreichbar. mDNS läuft bereits, daher nur den Dienst anmelden.
// ArduinoOTA.handle() blockiert während der Übertragung, loop() steht dann still.
void startOta() {
  const bool auth = OTA_PASSWORD[0] != '\0';
  ArduinoOTA.setHostname(hostName);
  ArduinoOTA.setMdnsEnabled(false);
  if (auth) ArduinoOTA.setPassword(OTA_PASSWORD);

  ArduinoOTA.onStart([]() {
    lastActivity = millis();
    hw::jigStop();  // laufenden Jigging-Zyklus abbrechen, loop() steht während des Uploads
    const bool fs = ArduinoOTA.getCommand() == U_SPIFFS;
    if (fs) LittleFS.end();  // Dateisystem wird überschrieben
    slog::out.printf("OTA Start: %s\n", fs ? "Dateisystem" : "Firmware");
  });
  ArduinoOTA.onEnd([]() { slog::out.println("OTA fertig, Neustart"); });
  ArduinoOTA.onError([](ota_error_t e) {
    // Nach dem Abbruch nicht sofort wegen Inaktivität einschlafen
    lastActivity = millis();
    slog::out.printf("FEHLER OTA (Code %u)\n", (unsigned)e);
    // Dateisystem war für den Upload abgemeldet: wieder einbinden
    if (ArduinoOTA.getCommand() == U_SPIFFS) LittleFS.begin(false);
  });

  ArduinoOTA.begin();
  otaStarted = true;
  MDNS.enableArduino(3232, auth);
  slog::out.printf("OTA bereit (Port 3232)%s\n", auth ? "" : ", WARNUNG: ohne Passwort");
}

}  // namespace

namespace net {

bool connect(const char* ssid, const char* pass, uint32_t timeoutMs, const char* hostname) {
  strlcpy(hostName, hostname, sizeof(hostName));
  apMode = false;
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(hostName);
  WiFi.begin(ssid, pass);

  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - t0 > timeoutMs) {
      slog::out.printf("WLAN '%s' nicht erreichbar (Timeout)\n", ssid);
      WiFi.disconnect(true, true);
      WiFi.mode(WIFI_OFF);
      return false;
    }
    delay(100);
  }
  slog::out.printf("WLAN '%s' verbunden, IP: ", ssid);
  slog::out.println(WiFi.localIP());
  return true;
}

bool startAccessPoint(const char* ssid, const char* hostname) {
  strlcpy(hostName, hostname, sizeof(hostName));
  apMode = true;
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(ssid)) {  // offen, wie der Access Point des Masters
    slog::out.println("Access Point FEHLER");
    WiFi.mode(WIFI_OFF);
    apMode = false;
    return false;
  }
  slog::out.printf("Eigener Access Point '%s' aktiv, IP: ", ssid);
  slog::out.println(WiFi.softAPIP());
  return true;
}

void setNumber(uint8_t number) {
  slaveNumber = number;
}

bool begin() {
  // LittleFS ist bereits durch params::begin() gemountet
  if (LittleFS.totalBytes() == 0) {
    slog::out.println("LittleFS nicht verfügbar");
    return false;
  }
  // Lasttest zuerst registrieren, damit /powertest/ nicht vom Slave-Frontend verdeckt wird
  powertest::attach(server);
  // Logger-Seite: letzte Logzeilen als JSON (vor serveStatic registrieren).
  // Zählt nicht als Aktivität, ein offenes Logger-Fenster hält den Slave nicht wach.
  server.on("/log", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(200, "application/json", slog::json());
  });
  // Gespeicherte Parameterdateien zur Kontrolle (vor serveStatic registrieren)
  for (const char* path : {"/params.json", "/powertest.json", "/temps.json"}) {
    server.on(path, HTTP_GET, [path](AsyncWebServerRequest* req) {
      if (LittleFS.exists(path)) {
        req->send(LittleFS, path, "application/json");
      } else {
        req->send(404, "text/plain", String(path + 1) + " fehlt (noch nie gespeichert)");
      }
    });
  }
  // Webfrontend liegt in data/slave/ (auf LittleFS unter /slave/)
  server.serveStatic("/", LittleFS, "/slave/").setDefaultFile("index.html");
  ws.onEvent(onEvent);
  server.addHandler(&ws);
  server.begin();

  if (MDNS.begin(hostName)) {
    MDNS.addService("http", "tcp", 80);
  }
  startOta();
  lastActivity = millis();
  slog::out.printf("Webfrontend: http://%s.local/ oder http://%s/\n", hostName,
                activeIp().c_str());
  return true;
}

void stop() {
  if (otaStarted) ArduinoOTA.end();
  otaStarted = false;
  ws.closeAll();
  server.end();
  MDNS.end();
  WiFi.disconnect(true, true);
  WiFi.mode(WIFI_OFF);
}

void loop() {
  if (otaStarted) ArduinoOTA.handle();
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
  // Reihenfolge wichtig: lastActivity zuerst lesen. Der WebSocket-Task kann es jederzeit
  // neu setzen. Wäre millis() zuerst gelesen, könnte lastActivity neuer sein und die
  // Differenz auf rund 4.29 Mrd. ms unterlaufen (sofortiger Timeout mitten in der Bedienung).
  const uint32_t last = lastActivity;
  return millis() - last;
}

const char* lastCommand() {
  return lastCmd;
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
  doc["name_air"] = temps::name(0);
  doc["name_water"] = temps::name(1);
  doc["tilt_count"] = tiltCount;
  doc["tilt_low"] = hw::tiltLow();  // Neigungsschalter: true = geneigt (LOW)
  doc["anchorswitch"] = hw::anchorClosed();  // Ankerschutz: true = Kontakt geschlossen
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
