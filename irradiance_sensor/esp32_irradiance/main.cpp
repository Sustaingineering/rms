/*
  SOLAR IRRADIANCE MONITOR - ESP32 only (USB-C dev board)
  --------------------------------------------------------
  10 W reference panel -> INA228 -> 1 ohm load. The ESP32 reads the INA228
  over I2C, calculates estimated irradiance and prints it over USB serial.

  RMS PIPELINE (same as the other sensors):
    Every second the ESP32 prints one machine-readable line:
       DATA,<current_mA>,<panel_V>,<irradiance_Wm2>,<main_panel_potential_W>
    Plug the ESP32 into the Raspberry Pi by USB and run send_data.py, which
    reads those lines and publishes them to Adafruit IO over MQTT.
    The other lines it prints are for people reading the Serial Monitor.

  OPTIONAL WI-FI (leave WIFI_SSID empty to turn it off):
     http://<ESP32 IP>/        live page (updates every second)
     http://<ESP32 IP>/data    JSON
     http://irradiance.local/  same page, if your network supports mDNS
    Don't commit your Wi-Fi password.

  WIRING
    Panel +        -> INA228 VIN+   (jumper INA228 VBUS -> VIN+)
    INA228 VIN-    -> 1 ohm 10 W resistor -> Panel -
    Panel -        -> ESP32 GND
    INA228 VIN     -> ESP32 3V3     (NOT 5V: keeps I2C at 3.3 V)
    INA228 GND     -> ESP32 GND
    INA228 SDA     -> I2C_SDA pin below
    INA228 SCL     -> I2C_SCL pin below
    ESP32 USB-C    -> laptop

  I2C pins are picked automatically from the board you select in
  Tools > Board. Override them below if your board differs.

  LIBRARY: Tools > Manage Libraries > "Adafruit INA228" (install with dependencies)
*/

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Adafruit_INA228.h>

// ---------- WI-FI ----------
// Fill these in to join a network (e.g. a phone hotspot, must be 2.4 GHz).
// Leave WIFI_SSID empty, or if joining fails, the ESP32 makes its OWN network:
//   join "Irradiance-Sensor" (password below) and open http://192.168.4.1
const char* WIFI_SSID = "";
const char* WIFI_PASS = "";
const char* AP_SSID   = "Irradiance-Sensor";
const char* AP_PASS   = "solar1234";      // at least 8 characters
const bool  wifiEnabled = true;           // set false for USB-serial only
bool apMode = false;

// ---------- I2C PINS ----------
#if defined(CONFIG_IDF_TARGET_ESP32S3)
  const int I2C_SDA = 8;    // ESP32-S3 DevKit
  const int I2C_SCL = 9;
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  const int I2C_SDA = 8;    // ESP32-C3 (DevKitM / SuperMini)
  const int I2C_SCL = 9;
#else
  const int I2C_SDA = 21;   // classic ESP32 (DevKit V1 / CH340 USB-C boards)
  const int I2C_SCL = 22;
#endif

// ---------- PROTOTYPE SPECIFICATIONS ----------
const float ISC_STC      = 0.60;   // 10 W panel short-circuit current at 1000 W/m2 (A)
const float R_LOAD       = 1.0;    // 1 ohm, 10 W load resistor
const float R_SHUNT      = 0.015;  // INA228 onboard R015 shunt (ohm)
const float MAX_CURRENT  = 1.0;    // A, sets INA228 resolution (panel max ~0.6 A)
const float CAL_FACTOR   = 1.0;    // no external calibration yet
const float MAIN_PANEL_W = 445.0;  // main panel STC rating (W)

Adafruit_INA228 ina228;
WebServer server(80);

// latest readings
float current_mA = 0, bus_V = 0, shunt_mV = 0, load_V = 0, loadPower_W = 0;
float irradiance = 0, sunPercent = 0, expected445_W = 0;
bool  sensorOK = false, wiringWarning = false;
unsigned long lastRead = 0;

// ---------- MEASUREMENT ----------
void takeReading() {
  current_mA = ina228.getCurrent_mA();
  bus_V      = ina228.getBusVoltage_V();
  shunt_mV   = ina228.getShuntVoltage_mV();

  float current_A = current_mA / 1000.0;
  wiringWarning = (current_A < -0.01 || current_A > 1.0);

  float solar_A = current_A < 0 ? 0 : current_A;   // ignore tiny negative noise
  load_V        = solar_A * R_LOAD;
  loadPower_W   = solar_A * solar_A * R_LOAD;
  irradiance    = 1000.0 * (solar_A / ISC_STC) * CAL_FACTOR;
  sunPercent    = irradiance / 10.0;                 // % of 1000 W/m2
  expected445_W = MAIN_PANEL_W * irradiance / 1000.0;
}

void printReading() {
  Serial.println();
  Serial.println("================================");
  Serial.printf("Current:              %.2f mA\n", current_mA);
  Serial.printf("Panel Voltage (VBUS): %.3f V\n", bus_V);
  Serial.printf("Shunt Voltage:        %.3f mV\n", shunt_mV);
  Serial.printf("Load Voltage (calc):  %.3f V\n", load_V);
  Serial.printf("Load Power (calc):    %.4f W\n", loadPower_W);
  Serial.println("--------------------------------");
  if (wiringWarning) {
    Serial.println("WARNING: Check sensor wiring!");
  } else {
    Serial.printf("SOLAR IRRADIANCE:     %.1f W/m2 (estimated)\n", irradiance);
    Serial.printf("Irradiance / STC:     %.1f %%\n", sunPercent);
    Serial.printf("445W Panel Potential: %.1f W (STC-equivalent)\n", expected445_W);
  }
  if (wifiEnabled && apMode) {
    Serial.printf("Web: join Wi-Fi \"%s\", open http://%s\n", AP_SSID,
                  WiFi.softAPIP().toString().c_str());
  } else if (wifiEnabled && WiFi.status() == WL_CONNECTED) {
    Serial.print("Web: http://"); Serial.println(WiFi.localIP());
  }
  Serial.println("================================");

  // Machine-readable line for send_data.py on the Raspberry Pi
  if (!wiringWarning) {
    Serial.printf("DATA,%.2f,%.3f,%.1f,%.1f\n",
                  current_mA, bus_V, irradiance, expected445_W);
  }
}

// ---------- WEB ----------
String jsonReading() {
  char buf[320];
  snprintf(buf, sizeof(buf),
    "{\"device\":\"solar_irradiance_01\",\"sensor_ok\":%s,\"wiring_warning\":%s,"
    "\"current_mA\":%.2f,\"panel_voltage_V\":%.3f,\"shunt_mV\":%.3f,"
    "\"load_power_W\":%.4f,\"irradiance_Wm2\":%.1f,\"sun_percent\":%.1f,"
    "\"main_panel_potential_W\":%.1f,\"uptime_s\":%lu}",
    sensorOK ? "true" : "false", wiringWarning ? "true" : "false",
    current_mA, bus_V, shunt_mV, loadPower_W, irradiance, sunPercent,
    expected445_W, millis() / 1000);
  return String(buf);
}

const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Irradiance</title>
<style>body{font-family:system-ui,sans-serif;margin:24px;background:#0b1f4b;color:#fff}
.big{font-size:64px;font-weight:700}td{padding:6px 14px 6px 0}.w{color:#ff8a8a}</style></head><body>
<div>Solar irradiance (estimated)</div><div class="big"><span id="g">--</span> W/m&sup2;</div>
<table><tr><td>Current</td><td id="i">--</td></tr><tr><td>Panel voltage</td><td id="v">--</td></tr>
<tr><td>Shunt voltage</td><td id="s">--</td></tr><tr><td>% of full sun</td><td id="p">--</td></tr>
<tr><td>445 W panel potential</td><td id="m">--</td></tr></table><p id="warn" class="w"></p>
<script>async function u(){try{const d=await (await fetch('/data')).json();
g.textContent=d.irradiance_Wm2.toFixed(1);i.textContent=d.current_mA.toFixed(1)+' mA';
v.textContent=d.panel_voltage_V.toFixed(3)+' V';s.textContent=d.shunt_mV.toFixed(3)+' mV';
p.textContent=d.sun_percent.toFixed(1)+' %';m.textContent=d.main_panel_potential_W.toFixed(1)+' W';
warn.textContent=!d.sensor_ok?'INA228 not detected':d.wiring_warning?'Check sensor wiring':'';}catch(e){}}
u();setInterval(u,1000);</script></body></html>)HTML";

void handleRoot() { server.send_P(200, "text/html", PAGE); }
void handleData() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", jsonReading());
}

void startAccessPoint() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  apMode = true;
  Serial.printf("Own Wi-Fi started: join \"%s\" (password %s), open http://%s\n",
                AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());
}

void connectWiFi() {
  if (WIFI_SSID[0] == '\0') { startAccessPoint(); return; }

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting to Wi-Fi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Wi-Fi connected. Open http://"); Serial.println(WiFi.localIP());
    if (MDNS.begin("irradiance")) Serial.println("Also try http://irradiance.local");
  } else {
    Serial.println("Couldn't join Wi-Fi.");
    startAccessPoint();
  }
}

// ---------- SETUP / LOOP ----------
void setup() {
  Serial.begin(115200);
  delay(1500);   // give USB-C serial time to appear
  Serial.println("SOLAR IRRADIANCE MONITOR (ESP32)");
  Serial.printf("I2C on SDA=%d SCL=%d\n", I2C_SDA, I2C_SCL);

  Wire.begin(I2C_SDA, I2C_SCL);
  sensorOK = ina228.begin(0x40, &Wire);
  if (!sensorOK) {
    Serial.println("ERROR: INA228 not detected! Check 3V3, GND, SDA, SCL.");
  } else {
    ina228.setShunt(R_SHUNT, MAX_CURRENT);
    ina228.setAveragingCount(INA228_COUNT_16);
    Serial.println("INA228 connected.");
  }

  if (wifiEnabled) {
    connectWiFi();
    server.on("/", handleRoot);
    server.on("/data", handleData);
    server.begin();
  } else {
    Serial.println("Wi-Fi off. Readings go over USB serial.");
  }
}

void loop() {
  if (wifiEnabled) server.handleClient();

  if (millis() - lastRead >= 1000) {
    lastRead = millis();
    if (!sensorOK) {                       // keep retrying if unplugged at boot
      sensorOK = ina228.begin(0x40, &Wire);
      if (sensorOK) {
        ina228.setShunt(R_SHUNT, MAX_CURRENT);
        ina228.setAveragingCount(INA228_COUNT_16);
        Serial.println("INA228 connected.");
      } else {
        Serial.println("Waiting for INA228...");
        return;
      }
    }
    takeReading();
    printReading();
  }

  static unsigned long lastWifiTry = 0;
  if (wifiEnabled && !apMode && WiFi.status() != WL_CONNECTED && millis() - lastWifiTry >= 30000) {
    lastWifiTry = millis();
    WiFi.reconnect();                      // quiet retry every 30 s
  }
}
