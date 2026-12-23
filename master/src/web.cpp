#include "web.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include "config.h"
#include "credentials.h"
#include "fleet.h"
#include "loadpulse.h"
#include "mlog.h"
#include "temps.h"

// OTA-Passwort in credentials.h setzen: #define OTA_PASSWORD "..."
// Fehlt es, ist OTA ohne Passwort offen (Warnung im Log).
#ifndef OTA_PASSWORD
#define OTA_PASSWORD ""
#endif

namespace {

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
uint32_t lastStateMs = 0;
bool accessPointActive = false;  // true nach startAccessPoint()
constexpr char APK_PATH[] = "/master/fischmonitor.apk";  // Android-App, siehe android/README.md

String stateJson(uint32_t nowMs) { return fleet::stateJson(nowMs, ws.count()); }

void onCommand(AsyncWebSocketClient* client, uint8_t* data, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, data, len)) return;
  const char* type = doc["type"] | "";
  if (strcmp(type, "ack") == 0) {
    fleet::ackAll();
    ws.textAll(stateJson(millis()));
  } else if (strcmp(type, "set_names") == 0) {
    bool ok = fleet::setNames(doc["names"].as<JsonObjectConst>());
    client->text(ok ? "{\"type\":\"names_saved\",\"ok\":true}" : "{\"type\":\"names_saved\",\"ok\":false}");
    ws.textAll(stateJson(millis()));
  } else if (strcmp(type, "set_pos") == 0 || strcmp(type, "clear_pos") == 0) {
    // {"type":"set_pos","number":1,"lat":47.1,"lon":8.5} bzw. {"type":"clear_pos","number":1}
    uint8_t number = doc["number"] | 0;
    bool ok;
    if (type[0] == 's') {
      ok = doc["lat"].is<double>() && doc["lon"].is<double>() &&
           fleet::setPosition(number, doc["lat"].as<double>(), doc["lon"].as<double>());
    } else {
      ok = fleet::clearPosition(number);
    }
    char reply[64];
    snprintf(reply, sizeof(reply), "{\"type\":\"pos_saved\",\"number\":%u,\"ok\":%s}", number,
             ok ? "true" : "false");
    client->text(reply);
    ws.textAll(stateJson(millis()));
  } else if (strcmp(type, "get_temps") == 0) {
    client->text(temps::infoJson());
  } else if (strcmp(type, "set_temps") == 0) {
    bool ok = temps::configure(doc["inputs"].as<JsonArrayConst>());
    client->text(ok ? "{\"type\":\"temps_saved\",\"ok\":true}" : "{\"type\":\"temps_saved\",\"ok\":false}");
    client->text(temps::infoJson());
    ws.textAll(stateJson(millis()));
  } else if (strcmp(type, "get_load") == 0) {
    client->text(loadpulse::infoJson());
  } else if (strcmp(type, "set_load") == 0 || strcmp(type, "reset_load") == 0) {
    bool ok = type[0] == 's' ? loadpulse::configure(doc.as<JsonObjectConst>()) : loadpulse::reset();
    client->text(ok ? "{\"type\":\"load_saved\",\"ok\":true}" : "{\"type\":\"load_saved\",\"ok\":false}");
    client->text(loadpulse::infoJson());
  }
}

void onEvent(AsyncWebSocket* /*server*/, AsyncWebSocketClient* client, AwsEventType type,
             void* arg, uint8_t* data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      mlog::printf("WS-Client %u verbunden\n", client->id());
      // Alle Clients, damit die Client-Anzahl im Masterstatus sofort stimmt
      ws.textAll(stateJson(millis()));
      break;
    case WS_EVT_DISCONNECT:
      mlog::printf("WS-Client %u getrennt\n", client->id());
      break;
    case WS_EVT_DATA: {
      AwsFrameInfo* info = (AwsFrameInfo*)arg;
      if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
        onCommand(client, data, len);
      }
      break;
    }
    default:
      break;
  }
}

// Client-WLAN; false bei Timeout
bool connectClient() {
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(MDNS_NAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - t0 > WIFI_CONNECT_TIMEOUT_MS) {
      WiFi.disconnect(true, true);
      return false;
    }
    delay(100);
  }
  mlog::printf("WLAN verbunden, IP: %s", WiFi.localIP().toString().c_str());
  return true;
}

void startAccessPoint() {
  WiFi.mode(WIFI_AP);
  // Leeres AP_PASSWORD = offener Access Point
  bool ok = (AP_PASSWORD[0] == '\0') ? WiFi.softAP(AP_SSID) : WiFi.softAP(AP_SSID, AP_PASSWORD);
  accessPointActive = true;
  mlog::printf("Access Point '%s' %s, IP: %s\n", AP_SSID, ok ? "aktiv" : "FEHLER",
                WiFi.softAPIP().toString().c_str());
}

// OTA für Firmware (pio -t upload) und LittleFS (pio -t uploadfs) über espota.
// mDNS läuft bereits (MDNS.begin), daher hier nur den OTA-Dienst anmelden.
void startOta() {
  const bool auth = OTA_PASSWORD[0] != '\0';
  ArduinoOTA.setHostname(MDNS_NAME);
  ArduinoOTA.setMdnsEnabled(false);
  if (auth) ArduinoOTA.setPassword(OTA_PASSWORD);

  ArduinoOTA.onStart([]() {
    const bool fs = ArduinoOTA.getCommand() == U_SPIFFS;
    if (fs) LittleFS.end();  // Dateisystem wird überschrieben
    mlog::printf("OTA Start: %s\n", fs ? "Dateisystem" : "Firmware");
  });
  ArduinoOTA.onEnd([]() { mlog::printf("OTA fertig, Neustart\n"); });
  ArduinoOTA.onError([](ota_error_t e) { mlog::printf("FEHLER OTA (Code %u)\n", (unsigned)e); });

  ArduinoOTA.begin();
  MDNS.enableArduino(3232, auth);
  mlog::printf("OTA bereit (Port 3232)%s\n", auth ? "" : ", WARNUNG: ohne Passwort");
}

}  // namespace

namespace web {

bool isAccessPoint() {
  return accessPointActive;
}

String ipAddress() {
  return accessPointActive ? WiFi.softAPIP().toString() : WiFi.localIP().toString();
}

void begin() {
  if (!LittleFS.begin(true)) {
    mlog::printf("LittleFS konnte nicht geladen werden");
  }

  if (connectClient()) {
    mlog::printf("Frontend: http://fischmaster.local/");
  } else {
    mlog::printf("WLAN nicht erreichbar, starte Access Point");
    startAccessPoint();
  }

  if (MDNS.begin(MDNS_NAME)) {
    MDNS.addService("http", "tcp", 80);
  }
  startOta();

  // Logger-Seite: letzte Logzeilen als JSON (vor serveStatic registrieren)
  server.on("/log", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(200, "application/json", mlog::json());
  });
  // Android-App (Fischmonitor): fragt den Zustand per HTTP ab und quittiert ohne WebSocket
  server.on("/state", HTTP_GET, [](AsyncWebServerRequest* req) {
    req->send(200, "application/json", stateJson(millis()));
  });
  server.on("/ack", HTTP_POST, [](AsyncWebServerRequest* req) {
    fleet::ackAll();
    ws.textAll(stateJson(millis()));
    req->send(200, "application/json", "{\"ok\":true}");
  });
  // Fischmonitor-App meldet die Handy-Position: POST /phone?lat=..&lon=..&acc=..
  server.on("/phone", HTTP_POST, [](AsyncWebServerRequest* req) {
    if (!req->hasParam("lat") || !req->hasParam("lon")) {
      req->send(400, "application/json", "{\"ok\":false}");
      return;
    }
    double lat = strtod(req->getParam("lat")->value().c_str(), nullptr);
    double lon = strtod(req->getParam("lon")->value().c_str(), nullptr);
    float acc = req->hasParam("acc") ? req->getParam("acc")->value().toFloat() : 0;
    bool ok = fleet::setPhone(lat, lon, acc, millis());
    req->send(ok ? 200 : 400, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
  });
  // App-Download mit passendem Content-Type, damit Android die Installation anbietet
  server.on("/fischmonitor.apk", HTTP_GET, [](AsyncWebServerRequest* req) {
    if (!LittleFS.exists(APK_PATH)) {
      req->send(404, "text/plain", "Fischmonitor-App ist nicht auf dem Master abgelegt");
      return;
    }
    req->send(LittleFS, APK_PATH, "application/vnd.android.package-archive", true);
  });
  server.serveStatic("/", LittleFS, "/master/").setDefaultFile("index.html");
  ws.onEvent(onEvent);
  server.addHandler(&ws);
  server.begin();
}

void loop(uint32_t nowMs) {
  ArduinoOTA.handle();
  ws.cleanupClients();
  if (nowMs - lastStateMs >= STATE_INTERVAL_MS) {
    lastStateMs = nowMs;
    if (ws.count() > 0) ws.textAll(stateJson(nowMs));
  }
}

}  // namespace web
