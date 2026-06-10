/**
 * @file    egg_incubator.ino
 * @brief   ESP8266-based egg incubator controller
 *
 * Features:
 *  - Reads ambient temperature & humidity via DHT11 sensor
 *  - Reads heater plate surface temperature via NTC thermistor (Steinhart-Hart equation)
 *  - Applies a moving-average filter to smooth thermistor readings
 *  - Controls a heater relay and a fan relay based on temperature thresholds
 *  - Sends sensor data over TCP to a remote server in CSV format
 *  - Indicates system status via red/green LEDs
 */

// ─────────────────────────────────────────────
//  Libraries
// ─────────────────────────────────────────────
#include <ESP8266WiFi.h>
#include "DHT.h"

// ─────────────────────────────────────────────
//  Network Configuration
// ─────────────────────────────────────────────
const char *server_ip   = "10.6.6.40";   // TCP server IP address
const int   server_port = 2040;           // TCP server port

const char *ssid = "UGM-Hotspot";        // WiFi SSID (no password — open network)

WiFiClient client;                        // TCP client instance

// ─────────────────────────────────────────────
//  Sensor & Actuator Pin Definitions
// ─────────────────────────────────────────────
#define DHTPIN       D4   // DHT11 data pin
#define THERMISTOR   A0   // NTC thermistor analog input
#define RED_LED      D7   // Red status LED   (heater/fan both ON)
#define GREEN_LED    D8   // Green status LED (at least one relay OFF / system normal)
#define Relay_HEATER D6   // Heater relay control pin
#define Relay_FAN    D5   // Fan relay control pin

// ─────────────────────────────────────────────
//  DHT11 Configuration
// ─────────────────────────────────────────────
#define DHTTYPE DHT11
DHT dht(DHTPIN, DHTTYPE);

// ─────────────────────────────────────────────
//  Thermistor Configuration (NTC, Steinhart-Hart / Beta equation)
// ─────────────────────────────────────────────
const float R1             = 100000.0;   // Series resistor value (Ohms)
const float THERMISTOR_R   = 100000.0;   // Thermistor nominal resistance at reference temp (Ohms)
const float THERMISTOR_T   = 26.0;       // Thermistor nominal reference temperature (°C)
const float B_COEFFICIENT  = 3950.0;     // Beta coefficient of the thermistor

// ─────────────────────────────────────────────
//  Moving-Average Filter for Thermistor
// ─────────────────────────────────────────────
#define FILTER_SIZE 10                   // Number of samples in the rolling average
float thermistorTemps[FILTER_SIZE];      // Circular buffer for thermistor readings
int   filterIndex = 0;                   // Current write index in the buffer

// ─────────────────────────────────────────────
//  Global Sensor & State Variables
// ─────────────────────────────────────────────
float t;            // DHT11 temperature reading (°C)
float h;            // DHT11 humidity reading (%)
float t_thermistor; // Filtered thermistor temperature (°C)

bool s_heater;      // Heater relay state: true = ON, false = OFF
bool s_fan;         // Fan relay state:    true = ON, false = OFF

// ─────────────────────────────────────────────
//  Helper: Moving Average
// ─────────────────────────────────────────────
/**
 * @brief  Computes the arithmetic mean of a float array.
 * @param  arr   Pointer to the array of values
 * @param  size  Number of elements in the array
 * @return Average value
 */
float average(float *arr, int size) {
  float sum = 0;
  for (int i = 0; i < size; i++) {
    sum += arr[i];
  }
  return sum / size;
}

// ─────────────────────────────────────────────
//  Sensor Reads
// ─────────────────────────────────────────────
/**
 * @brief  Reads temperature (°C) from the NTC thermistor using the Beta equation.
 *
 *  Steps:
 *   1. Read raw ADC value (0–1023)
 *   2. Convert to voltage ratio
 *   3. Compute thermistor resistance via voltage divider formula
 *   4. Apply Steinhart-Hart (Beta) equation to get temperature in Kelvin
 *   5. Convert Kelvin → Celsius
 *
 * @return Temperature in °C
 */
float readThermistor() {
  int   analogValue = analogRead(THERMISTOR);
  float voltage     = analogValue / 1023.0;             // Normalised voltage (0.0 – 1.0)
  float resistance  = R1 * (1.0 / voltage - 1.0);       // Thermistor resistance (Ohms)

  // Steinhart-Hart Beta equation
  float steinhart;
  steinhart  = resistance / THERMISTOR_R;               // R / R_nominal
  steinhart  = log(steinhart);                          // ln(R / R_nominal)
  steinhart /= B_COEFFICIENT;                           // / B
  steinhart += 1.0 / (THERMISTOR_T + 273.15);           // + 1/T_nominal(K)
  steinhart  = 1.0 / steinhart;                         // Invert → temperature in Kelvin

  return steinhart - 273.15;                            // Convert Kelvin → Celsius
}

/**
 * @brief  Reads temperature and humidity from the DHT11 sensor.
 *         Updates global variables `t` and `h`.
 *         Prints an error and returns early on sensor failure.
 */
void readdht() {
  t = dht.readTemperature();
  h = dht.readHumidity();

  if (isnan(h) || isnan(t)) {
    Serial.println(F("Failed to read from DHT sensor!"));
    return;
  }
}

// ─────────────────────────────────────────────
//  Relay & LED Control
// ─────────────────────────────────────────────
/**
 * @brief  Updates heater and fan relay states based on temperature thresholds,
 *         then drives the status LEDs accordingly.
 *
 *  Heater logic  (uses both DHT temp and thermistor temp):
 *   - Turn OFF heater if DHT temp < 38.5 °C AND thermistor temp < 60 °C
 *   - Turn ON  heater if DHT temp > 38.5 °C OR  thermistor temp > 70 °C
 *
 *  IMPORTANT: The relay logic here is intentionally inverted to compensate for
 *             a permanent wiring error in the hardware assembly. Do NOT "fix"
 *             this — changing it would break the physical behaviour of the device.
 *
 *  Fan logic (uses DHT temp only):
 *   - Turn OFF fan if DHT temp > 38.5 °C  (no ventilation needed when already hot)
 *   - Turn ON  fan if DHT temp ≤ 38.5 °C
 *
 *  LED logic:
 *   - GREEN on / RED off : at least one relay is OFF (normal / idle state)
 *   - RED on / GREEN off : both relays are ON (active heating + active fan)
 */
void controlRelay() {
  // ── Heater relay ──────────────────────────
  if (t < 38.50 && t_thermistor < 60.00) {
    s_heater = false;                         // Both sensors below threshold → heater ON (inverted wiring)
  } else if (t > 38.50 || t_thermistor > 70.00) {
    s_heater = true;                          // Either sensor above threshold → heater OFF (inverted wiring)
  }

  // ── Fan relay ────────────────────────────
  if (t > 38.50) {
    s_fan = false;                            // Too hot → fan ON
  } else {
    s_fan = true;                             // Within range → fan OFF
  }

  // ── Drive relay pins ─────────────────────
  digitalWrite(Relay_HEATER, s_heater ? HIGH : LOW);
  digitalWrite(Relay_FAN,    s_fan    ? HIGH : LOW);

  // ── Update status LEDs ───────────────────
  if (!s_heater || !s_fan) {
    digitalWrite(GREEN_LED, HIGH);            // At least one relay OFF → green
    digitalWrite(RED_LED,   LOW);
  } else {
    digitalWrite(GREEN_LED, LOW);             // Both relays ON → red
    digitalWrite(RED_LED,   HIGH);
  }
}

// ─────────────────────────────────────────────
//  TCP Transmission
// ─────────────────────────────────────────────
/**
 * @brief  Sends sensor data to the TCP server in CSV format.
 *
 *  Format:  "<DHT_temp>,<humidity>,<thermistor_temp>\n"
 *  Example: "38.25,65.00,42.10\n"
 *
 *  Reconnects automatically if the connection has dropped.
 */
void sendTCPData() {
  if (!client.connected()) {
    Serial.println("Connecting to server...");
    if (!client.connect(server_ip, server_port)) {
      Serial.println("Connection failed.");
      return;
    }
    Serial.println("Connected to server.");
  }

  // Build CSV string and transmit
  String data = String(t, 2) + "," + String(h, 2) + "," + String(t_thermistor, 2) + "\n";
  client.print(data);
}

// ─────────────────────────────────────────────
//  Setup
// ─────────────────────────────────────────────
void setup() {
  Serial.begin(115200);

  // Connect to WiFi
  WiFi.begin(ssid);
  Serial.print("Connecting to WiFi...");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("Connected!");

  // Initialise DHT sensor
  dht.begin();

  // Configure output pins
  pinMode(RED_LED,      OUTPUT);
  pinMode(GREEN_LED,    OUTPUT);
  pinMode(Relay_HEATER, OUTPUT);
  pinMode(Relay_FAN,    OUTPUT);

  // Default state: RED LED on, relays HIGH (active-low relays → both OFF)
  digitalWrite(RED_LED,      HIGH);
  digitalWrite(GREEN_LED,    LOW);
  digitalWrite(Relay_HEATER, HIGH);
  digitalWrite(Relay_FAN,    HIGH);
}

// ─────────────────────────────────────────────
//  Main Loop  (runs every 200 ms)
// ─────────────────────────────────────────────
void loop() {
  // 1. Read DHT11 (updates globals t, h)
  readdht();

  // 2. Read thermistor and store in circular buffer
  thermistorTemps[filterIndex] = readThermistor();

  // 3. Compute filtered (averaged) thermistor temperature
  t_thermistor = average(thermistorTemps, FILTER_SIZE);

  // 4. Print sensor values to Serial Monitor
  Serial.print("DHT Temp: ");       Serial.print(t);            Serial.print(" °C\t");
  Serial.print("Humidity: ");       Serial.print(h);            Serial.print(" %\t");
  Serial.print("Thermistor Temp: ");Serial.print(t_thermistor); Serial.println(" °C");

  // 5. Update relay and LED states
  controlRelay();

  // 6. Transmit data to TCP server
  sendTCPData();

  // 7. Advance circular buffer index
  filterIndex = (filterIndex + 1) % FILTER_SIZE;

  // 8. Wait before next cycle
  delay(200);
}
