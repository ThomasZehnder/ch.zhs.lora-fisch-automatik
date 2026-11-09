#include "web.h"
#include <WiFi.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include "config.h"
#include "credentials.h"
#include "fleet.h"

namespace {

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
uint32_t lastStateMs = 0;

void onCommand(uint8_t* data, size_t len) {
  JsonDocument doc;
  if (deserializeJson(doc, data, len)) return;
  const char* type = doc["type"] | "";
  if (strcmp(type, "ack") == 0) {
    fleet::ackAll();
    ws.textAll(fleet::stateJson(millis()));
  }
}

void onEvent(AsyncWebSocket* /*server*/, AsyncWebSocketClient* client, AwsEventType type,
             void* arg, uint8_t* data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      Serial.printf("WS-Client %u verbunden\n", client->id());
      client->text(fleet::stateJson(millis()));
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
  Serial.print("WLAN verbunden, IP: ");
  Serial.println(WiFi.localIP());
  return true;
}

void startAccessPoint() {
  WiFi.mode(WIFI_AP);
  // Leeres AP_PASSWORD = offener Access Point
  bool ok = (AP_PASSWORD[0] == '\0') ? WiFi.softAP(AP_SSID) : WiFi.softAP(AP_SSID, AP_PASSWORD);
  Serial.printf("Access Point '%s' %s, IP: %s\n", AP_SSID, ok ? "aktiv" : "FEHLER",
                WiFi.softAPIP().toString().c_str());
}

}  // namespace

namespace web {

void begin() {
  if (!LittleFS.begin(true)) {
    Serial.println("LittleFS konnte nicht geladen werden");
  }

  if (connectClient()) {
    Serial.println("Frontend: http://fischmaster.local/");
  } else {
    Serial.println("WLAN nicht erreichbar, starte Access Point");
    startAccessPoint();
  }

  if (MDNS.begin(MDNS_NAME)) {
    MDNS.addService("http", "tcp", 80);
  }

  server.serveStatic("/", LittleFS, "/master/").setDefaultFile("index.html");
  ws.onEvent(onEvent);
  server.addHandler(&ws);
  server.begin();
}

void loop(uint32_t nowMs) {
  ws.cleanupClients();
  if (nowMs - lastStateMs >= STATE_INTERVAL_MS) {
    lastStateMs = nowMs;
    if (ws.count() > 0) ws.textAll(fleet::stateJson(nowMs));
  }
}

}  // namespace web
