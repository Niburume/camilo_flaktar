#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPClient.h>
#include "fan_config.h"
#include "secrets.h"
#include "page.h"
#include "relay_control.h"

static_assert(sizeof(WIFI_SSID) > 1 && __builtin_strcmp(WIFI_SSID, "YOUR_WIFI_SSID") != 0 &&
              __builtin_strcmp(WIFI_PASSWORD, "YOUR_WIFI_PASSWORD") != 0,
              "Replace the example Wi-Fi settings in secrets.h before building.");

constexpr uint8_t SPEED_PINS[] = {D1, D2, D5, D6, D7};
constexpr uint8_t ENABLE_PIN = D8;

struct HardwareIO {
  void write(uint8_t pin, bool high) { digitalWrite(pin, high ? HIGH : LOW); }
  void waitMs(unsigned long ms) { delay(ms); }
};

HardwareIO gpio;
RelayControl<HardwareIO> relays(gpio, SPEED_PINS, ENABLE_PIN);
ESP8266WebServer server(80);
bool serving = false;
bool nameAvailable = false;

constexpr size_t LOG_CAPACITY = 100;
struct LogEvent {
  uint32_t seconds;
  const __FlashStringHelper* message;
  uint8_t fanIndex;
  int8_t speed;
};
LogEvent eventLog[LOG_CAPACITY];
size_t logNext = 0;
size_t logCount = 0;
char peerLink[FAN_COUNT] = {};
char selectorMode[FAN_COUNT] = {};
int nextPeer = 1;
uint32_t lastPeerPoll = 0;

void logEvent(int fanIndex, const __FlashStringHelper* message, int speed) {
  if (!IS_MAIN) return;
  eventLog[logNext] = {millis() / 1000, message, uint8_t(fanIndex), int8_t(speed)};
  logNext = (logNext + 1) % LOG_CAPACITY;
  if (logCount < LOG_CAPACITY) ++logCount;
}

void observeSelector(int fanIndex, char mode) {
  if ((mode != 'M' && mode != 'A') || selectorMode[fanIndex] == mode) return;
  selectorMode[fanIndex] = mode;
  logEvent(fanIndex, mode == 'M' ? F("Manuell styrning") : F("Appstyrning"), -1);
}

void observePeer(int fanIndex, const String& status) {
  const char link = status.length() ? 'U' : 'D';
  if (peerLink[fanIndex] != link) {
    const char previous = peerLink[fanIndex];
    peerLink[fanIndex] = link;
    logEvent(fanIndex, link == 'D' ? F("Styrenheten svarar inte")
                     : previous == 'D' ? F("Kontakten återställd") : F("Styrenheten svarar"), -1);
  }
  if (status.length() == 7) observeSelector(fanIndex, status[6]);
}

void showEventLog() {
  server.sendHeader("Cache-Control", "no-store");
  if (!server.chunkedResponseModeStart(200, "text/plain; charset=utf-8")) {
    server.send(505, "text/plain", "HTTP/1.1 required.");
    return;
  }
  for (size_t i = 0; i < logCount; ++i) {
    const LogEvent& event = eventLog[(logNext + LOG_CAPACITY - 1 - i) % LOG_CAPACITY];
    char time[24];
    snprintf(time, sizeof(time), "%02lu:%02lu:%02lu",
             (unsigned long)(event.seconds / 3600),
             (unsigned long)(event.seconds / 60 % 60),
             (unsigned long)(event.seconds % 60));
    String line(time);
    line += F(" · ");
    line += FANS[event.fanIndex].name;
    line += F(" · ");
    line += event.message;
    if (event.speed >= 0) line += event.speed == 0 ? String(F(" Av")) : String(' ') + int(event.speed);
    line += '\n';
    server.sendContent(line);
  }
  server.chunkedResponseFinalize();
}

void appendPanel(String& page, const char* id, String name) {
  name.replace("&", "&amp;");
  name.replace("<", "&lt;");
  name.replace(">", "&gt;");
  page += F("<section id='");
  page += id;
  page += F("'><h2>");
  page += name;
  page += F("</h2><p class='status' role='status'>Läser status…</p></section>");
}

void showPage() {
  String page(FPSTR(PAGE_START));
  appendPanel(page, "local", LOCAL_FAN.name);
  if (IS_MAIN) {
    for (int i = 1; i < FAN_COUNT; ++i) {
      appendPanel(page, FANS[i].panelId, FANS[i].name);
    }
  }
  page += F("</div>");
  if (IS_MAIN) page += FPSTR(LOG_PANEL);
  page += FPSTR(PAGE_END);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/html; charset=utf-8", page);
}

int requestedSpeed() {
  const String value = server.arg("speed");
  if (server.args() == 1 && value.length() == 1 && value[0] >= '0' && value[0] <= '5')
    return value[0] - '0';
  server.send(400, "text/plain", "Expected one speed from 0 to 5.");
  return -1;
}

bool manualSelected() {
  return SELECTOR_INPUT >= 0 && (digitalRead(SELECTOR_INPUT) == HIGH) == SELECTOR_MANUAL_HIGH;
}

void setSpeed() {
  int speed = requestedSpeed();
  if (speed < 0) return;
  if (manualSelected()) {
    logEvent(0, F("Blockerad i manuellt läge:"), speed);
    server.send(409, "text/plain", "Manual control selected.");
    return;
  }
  relays.command(speed);
  logEvent(0, F("Kommando bekräftat:"), speed);
  server.sendHeader("Location", "/");
  server.send(303);
}

IPAddress peerAddress(int fanIndex) {
  const char* overrideAddress = fanIndex == 1 ? FAN_2_ADDRESS : FAN_3_ADDRESS;
  const String host = *overrideAddress ? String(overrideAddress) : String(FANS[fanIndex].host) + ".local";
  IPAddress ip;
  if (WiFi.hostByName(host.c_str(), ip, 1500)) return ip;
  return IPAddress();
}

// Forward only to the other board's local endpoint. Never forward recursively.
String peerStatus(int fanIndex, int speed, const String& version, int& responseCode) {
  const IPAddress ip = peerAddress(fanIndex);
  if (!ip.isSet() || ip == WiFi.localIP()) return "";
  WiFiClient wifi;
  HTTPClient http;
  http.setTimeout(1500);
  http.setReuse(false);
  if (!http.begin(wifi, ip.toString(), 80, "/api/local")) return "";
  if (version.length()) http.addHeader("X-Fan-Status", version);
  int code;
  if (speed >= 0) {
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    http.addHeader("X-Fan-Control", "1");
    code = http.POST(String("speed=") + speed);
  } else {
    code = http.GET();
  }
  // Legacy peers report only speed. Leave their relay level unknown.
  String result;
  if ((code == 200 || code == 409) && (http.getSize() == 1 || http.getSize() == 5 || http.getSize() == 7)) {
    String value = http.getString();
    if (value.length() && value[0] >= '0' && value[0] <= '5') {
      if (value.length() == 1) result = value;
      else if ((value.length() == 5 || (value.length() == 7 && value[5] == ',' &&
               (value[6] == 'M' || value[6] == 'A' || value[6] == '?'))) && value[1] == ',' && value[3] == ',' &&
               (value[2] == '0' || value[2] == '1') &&
               (value[4] == '0' || value[4] == '1')) result = value;
    }
  }
  responseCode = code;
  http.end();
  return result;
}

void fanApi(int fanIndex) {
  int speed = -1;
  if (server.method() == HTTP_POST) {
    if (server.header("X-Fan-Control") != "1") {
      server.send(403, "text/plain", "Missing control header.");
      return;
    }
    speed = requestedSpeed();
    if (speed < 0) return;
  }
  String version = server.header("X-Fan-Status");
  int responseCode = 200;
  String result;
  if (fanIndex != 0) {
    result = peerStatus(fanIndex, speed, version, responseCode);
    observePeer(fanIndex, result);
  } else {
    bool manual = manualSelected();
    if (speed >= 0) {
      if (manual) responseCode = 409;
      else relays.command(speed);
    }
    result = String(relays.lastCommand());
    if (version == "1" || version == "2") {
      bool high = digitalRead(ENABLE_PIN) == HIGH;
      result += high ? ",1," : ",0,";
      result += (high == AUTO_WHEN_D8_HIGH) ? '1' : '0';
      if (version == "2") result += SELECTOR_INPUT < 0 ? ",?" : (manual ? ",M" : ",A");
    }
  }
  if (speed >= 0) {
    const auto* message = !result.length() ? F("Kommando ej bekräftat:")
                        : responseCode == 409 ? F("Blockerad i manuellt läge:")
                        : result[0] != '0' + speed ? F("Kommando ej bekräftat:")
                        : F("Kommando bekräftat:");
    logEvent(fanIndex, message, speed);
  }
  server.sendHeader("Cache-Control", "no-store");
  if (!result.length()) server.send(503, "text/plain", "Peer unavailable.");
  else server.send(responseCode, "text/plain", result);
}

void initOutput(uint8_t pin) {
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
}

void setup() {
  initOutput(ENABLE_PIN);
  for (uint8_t pin : SPEED_PINS) initOutput(pin);
  relays.command(0);
  if (SELECTOR_INPUT >= 0) pinMode(SELECTOR_INPUT, INPUT);
  Serial.begin(115200);
  server.on("/", HTTP_GET, showPage);
  server.on("/speed", HTTP_POST, setSpeed);
  server.collectHeaders("X-Fan-Control", "X-Fan-Status");
  server.on("/api/local", HTTP_GET, [] { fanApi(0); });
  server.on("/api/local", HTTP_POST, [] { fanApi(0); });
  if (IS_MAIN) {
    logEvent(0, F("Styrenheten startad"), -1);
    server.on("/api/log", HTTP_GET, showEventLog);
    for (int i = 1; i < FAN_COUNT; ++i) {
      const String route = String("/api/") + FANS[i].panelId;
      server.on(route.c_str(), HTTP_GET, [i] { fanApi(i); });
      server.on(route.c_str(), HTTP_POST, [i] { fanApi(i); });
    }
  }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  if (FAN_NUMBER == 3) WiFi.setSleepMode(WIFI_NONE_SLEEP);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

void loop() {
  if (IS_MAIN && SELECTOR_INPUT >= 0) observeSelector(0, manualSelected() ? 'M' : 'A');
  if (WiFi.status() == WL_CONNECTED) {
    if (!serving) {
      server.begin();
      serving = true;
      logEvent(0, F("Wi-Fi anslutet"), -1);
      nameAvailable = MDNS.begin(LOCAL_FAN.host);
      if (nameAvailable) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("Fan control: http://%s.local/\n", LOCAL_FAN.host);
      }
      Serial.print(F("Fan control: http://"));
      Serial.println(WiFi.localIP());
    }
    if (nameAvailable) MDNS.update();
    server.handleClient();
    // Alternate peers so each gets checked about every ten seconds.
    if (IS_MAIN && millis() - lastPeerPoll >= 5000) {
      lastPeerPoll = millis();
      int code = 0;
      observePeer(nextPeer, peerStatus(nextPeer, -1, "2", code));
      nextPeer = nextPeer == FAN_COUNT - 1 ? 1 : nextPeer + 1;
    }
  } else if (serving) {
    logEvent(0, F("Wi-Fi frånkopplat"), -1);
    if (nameAvailable) MDNS.end();
    nameAvailable = false;
    server.stop();
    serving = false;
  }
}
