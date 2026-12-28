#include "oled.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <math.h>
#include <esp_wifi.h>
#include <esp_netif.h>
#include "config.h"
#include "fleet.h"
#include "mlog.h"
#include "temps.h"
#include "web.h"
#include "../../shared/protocol.h"

namespace {

Adafruit_SSD1306 display(128, 64, &Wire, -1);
bool ready = false;
uint8_t page = 0;
bool btnPrev = true;      // Pull-Up: HIGH = nicht gedrückt
uint32_t btnChangedMs = 0;
uint32_t lastDrawMs = 0;
bool drawNow = true;

// Seiten: 0 Netzwerk, 1 Master, danach je ein Slave, im Access-Point-Modus
// zuletzt die verbundenen Geräte
uint8_t pageCount() {
  return 2 + fleet::slaveCount() + (web::isAccessPoint() ? 1 : 0);
}

// Zeile im blauen Bereich. y = 16, 24, ... 56. Kopfzeile bei y = 4 (gelb).
void text(int16_t y, const char* s) {
  display.setCursor(0, y);
  display.print(s);
}

// Text waagrecht zentriert (Schriftgrösse 1: 6 Pixel je Zeichen)
void centered(int16_t y, const char* s) {
  int16_t x = (128 - 6 * (int16_t)strlen(s)) / 2;
  display.setCursor(x < 0 ? 0 : x, y);
  display.print(s);
}

// Temperatur in °C mit einer Nachkommastelle, "--" wenn unbekannt
void fmtTemp(char* out, size_t n, float celsius) {
  if (isnan(celsius)) snprintf(out, n, "--");
  else snprintf(out, n, "%.1f C", celsius);
}

float tempOf(int16_t t) {
  return t == proto::TEMP_NONE ? NAN : t / 10.0f;
}

void drawNetwork(uint8_t n) {
  char head[32];
  snprintf(head, sizeof(head), "%u/%u Netzwerk", page + 1, n);
  text(4, head);

  char buf[40];
  snprintf(buf, sizeof(buf), "IP: %s", web::ipAddress().c_str());
  text(16, buf);
  text(24, web::isAccessPoint() ? "Modus: Access Point" : "Modus: WLAN");

  // Verbindungszustand der Slaves, bis zu 3 Zeilen
  const uint8_t count = fleet::slaveCount();
  for (uint8_t i = 0; i < count && i < 3; i++) {
    fleet::SlaveView v;
    if (!fleet::slaveView(i, v)) continue;
    const char* state = !v.seen ? "--" : (v.online ? "online" : "offline");
    snprintf(buf, sizeof(buf), "S%u %.8s: %s", i + 1, v.name, state);
    text(40 + 8 * i, buf);
  }
}

void drawMaster(uint8_t n) {
  char head[32];
  snprintf(head, sizeof(head), "%u/%u Master", page + 1, n);
  text(4, head);

  char val[16];
  char buf[40];
  for (uint8_t i = 0; i < temps::COUNT; i++) {
    fmtTemp(val, sizeof(val), temps::get(i));
    snprintf(buf, sizeof(buf), "%.10s: %s", temps::name(i), val);
    text(16 + 8 * i, buf);
  }

  bool alarm = false;
  uint8_t online = 0;
  const uint8_t count = fleet::slaveCount();
  for (uint8_t i = 0; i < count; i++) {
    fleet::SlaveView v;
    if (!fleet::slaveView(i, v)) continue;
    if (v.hasAlarm) alarm = true;
    if (v.online) online++;
  }
  snprintf(buf, sizeof(buf), "Alarm: %s", alarm ? "offen" : "keine");
  text(32, buf);
  snprintf(buf, sizeof(buf), "Slaves online: %u/%u", online, count);
  text(40, buf);
}

void drawSlave(uint8_t index, uint8_t n) {
  fleet::SlaveView v;
  if (!fleet::slaveView(index, v)) return;

  char head[32];
  snprintf(head, sizeof(head), "%u/%u Slave %u", page + 1, n, index + 1);
  text(4, head);

  char val[16];
  char buf[40];
  snprintf(buf, sizeof(buf), "%.21s", v.name);
  text(16, buf);

  fmtTemp(val, sizeof(val), tempOf(v.tempAir));
  snprintf(buf, sizeof(buf), "Luft: %s", val);
  text(24, buf);

  fmtTemp(val, sizeof(val), tempOf(v.tempWater));
  snprintf(buf, sizeof(buf), "Wasser: %s", val);
  text(32, buf);

  const char* anchor = !v.anchorKnown ? "--" : (v.anchorClosed ? "geschlossen" : "offen");
  snprintf(buf, sizeof(buf), "Anker: %s", anchor);
  text(40, buf);

  snprintf(buf, sizeof(buf), "Neigung: %s", v.tiltOpen ? "ALARM" : (v.tiltLow ? "geneigt" : "ok"));
  text(48, buf);

  const char* state = !v.seen ? "keine Daten" : (v.online ? "online" : "offline");
  snprintf(buf, sizeof(buf), "Status: %s", state);
  text(56, buf);
}

// Am Access Point verbundene Geräte mit IP und Feldstärke, bis zu 5 Zeilen
void drawClients(uint8_t n) {
  char head[32];
  snprintf(head, sizeof(head), "%u/%u AP-Clients", page + 1, n);
  text(4, head);

  wifi_sta_list_t wifiList = {};
  esp_netif_sta_list_t ipList = {};
  if (esp_wifi_ap_get_sta_list(&wifiList) != ESP_OK
      || esp_netif_get_sta_list(&wifiList, &ipList) != ESP_OK) {
    text(16, "Liste nicht lesbar");
    return;
  }

  char buf[40];
  snprintf(buf, sizeof(buf), "Verbunden: %d", ipList.num);
  text(16, buf);
  for (int i = 0; i < ipList.num && i < 5; i++) {
    const esp_netif_sta_info_t& s = ipList.sta[i];
    if (s.ip.addr == 0) {
      // DHCP noch nicht abgeschlossen: MAC-Ende statt IP
      snprintf(buf, sizeof(buf), "..%02X:%02X:%02X ohne IP", s.mac[3], s.mac[4], s.mac[5]);
    } else {
      snprintf(buf, sizeof(buf), IPSTR " %ddBm", IP2STR(&s.ip), wifiList.sta[i].rssi);
    }
    text(24 + 8 * i, buf);
  }
}

// Alarmseite: liegt ein offener Alarm vor, ersetzt sie die Seiten bis zur Quittierung
void drawAlarm() {
  text(4, "ALARM");

  char buf[32];
  uint8_t row = 0;
  const uint8_t count = fleet::slaveCount();
  for (uint8_t i = 0; i < count && row < 5; i++) {
    fleet::SlaveView v;
    if (!fleet::slaveView(i, v) || !v.hasAlarm) continue;
    const char* reason = (v.tiltOpen && v.offlineOpen) ? "Neig.+off." : (v.tiltOpen ? "Neigung" : "offline");
    snprintf(buf, sizeof(buf), "S%u %.6s: %s", i + 1, v.name, reason);
    text(16 + 8 * row, buf);
    row++;
  }
  text(56, "Quittieren: Taste 23");
}

void draw() {
  const uint8_t n = pageCount();
  if (page >= n) page = 0;

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setTextWrap(false);  // zu lange Zeilen kürzen, nicht in die nächste Zeile umbrechen

  if (fleet::alarmOpen()) drawAlarm();
  else if (page == 0) drawNetwork(n);
  else if (page == 1) drawMaster(n);
  else if (page - 2 < fleet::slaveCount()) drawSlave(page - 2, n);
  else drawClients(n);  // nur im Access-Point-Modus vorhanden (pageCount)

  display.display();
}

// Flanke "gedrückt" mit Entprellung, wie der Quittier-Taster
void handleButton(uint32_t nowMs) {
  bool pressed = digitalRead(PIN_PAGE_BTN) == LOW;
  bool prev = btnPrev;
  btnPrev = !pressed;
  if (nowMs - btnChangedMs < ACK_DEBOUNCE_MS) return;
  if (pressed && prev == HIGH) {
    btnChangedMs = nowMs;
    page = (page + 1) % pageCount();
    drawNow = true;
  }
}

}  // namespace

namespace oled {

void begin() {
  pinMode(PIN_PAGE_BTN, INPUT_PULLUP);
  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  Wire.setClock(400000);
  ready = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (!ready) {
    mlog::printf("OLED nicht gefunden (I2C 0x%02X), Anzeige aus", OLED_ADDR);
    return;
  }
  display.clearDisplay();
  display.display();
  mlog::printf("OLED bereit");
}

void splash(const char* status) {
  if (!ready) return;
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setTextWrap(false);
  centered(4, "Fisch Master");  // gelber Bereich
  centered(32, status);
  display.display();
}

void loop(uint32_t nowMs) {
  if (!ready) return;
  handleButton(nowMs);
  if (drawNow || nowMs - lastDrawMs >= OLED_REFRESH_MS) {
    lastDrawMs = nowMs;
    drawNow = false;
    draw();
  }
}

}  // namespace oled
