/*
 * Based on Sensirion auto-generated SCD4x example, adapted to publish via Zigbee
 * on ESP32-C6.
 *
 * Zigbee endpoints:
 *   - EP 10: Temperature + Humidity (ZigbeeTempSensor + humidity cluster)
 *   - EP 11: CO2 (ZigbeeCarbonDioxideSensor)
 */

#ifndef ZIGBEE_MODE_ED
#error "Select Tools -> Zigbee mode -> Zigbee End Device"
#endif

#include <Arduino.h>
#include <Wire.h>
#include <SensirionI2cScd4x.h>
#include "Zigbee.h"

// -------------------- Sensirion / error handling --------------------
#ifdef NO_ERROR
#undef NO_ERROR
#endif
#define NO_ERROR 0

// -- I2C pin definition
constexpr int SDA_PIN = 6;
constexpr int SCL_PIN = 7;

SensirionI2cScd4x sensor;

static char errorMessage[64];
static int16_t error;

// -------------------- Zigbee endpoints --------------------
static constexpr uint8_t EP_TH  = 10;
static constexpr uint8_t EP_CO2 = 11;

ZigbeeTempSensor zbTH(EP_TH);
ZigbeeCarbonDioxideSensor zbCO2(EP_CO2);

// Hold BOOT button for ~3s to factory reset Zigbee (common ESP dev boards)
static constexpr uint8_t BUTTON_PIN = BOOT_PIN;

// -------------------- measurement interval --------------------
static constexpr uint32_t SLEEP_MS = 60000;  // 1 minute

void PrintUint64(uint64_t& value) {
  Serial.print("0x");
  Serial.print((uint32_t)(value >> 32), HEX);
  Serial.print((uint32_t)(value & 0xFFFFFFFF), HEX);
}

static void maybeFactoryResetZigbee() {
  if (digitalRead(BUTTON_PIN) != LOW) return;
  delay(50);

  uint32_t start = millis();
  while (digitalRead(BUTTON_PIN) == LOW) {
    delay(25);
    if (millis() - start > 3000) {
      Serial.println("Zigbee factory reset + reboot...");
      Zigbee.factoryReset();
      delay(300);
      ESP.restart();
    }
  }
}

static void zigbeeInit() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // Identification in coordinator UI
  zbTH.setManufacturerAndModel("DIY", "ESP32C6-SCD41-TH");
  zbCO2.setManufacturerAndModel("DIY", "ESP32C6-SCD41-CO2");

  // Add humidity capability on the TH endpoint
  // (Some stacks like seeing humidity explicitly on the same endpoint)
  zbTH.addHumiditySensor(/*min*/0.0f, /*max*/100.0f, /*tolerance*/1.0f);

  // Register endpoints
  Zigbee.addEndpoint(&zbTH);
  Zigbee.addEndpoint(&zbCO2);

  Serial.println("Starting Zigbee...");
  if (!Zigbee.begin()) {
    Serial.println("ERROR: Zigbee.begin() failed");
    delay(1000);
    ESP.restart();
  }

  Serial.print("Joining Zigbee network");
  while (!Zigbee.connected()) {
    Serial.print(".");
    delay(250);
  }
  Serial.println("\nZigbee connected.");
  blink(128, 128, 128, 1000);

  // Configure reporting intervals (seconds)
  // CO2 delta not supported in Espressif CO2 EP at the time of writing; keep delta=0
  zbTH.setReporting(/*min*/0, /*max*/300, /*delta*/0);
  zbTH.setHumidityReporting(/*min*/0, /*max*/300, /*delta*/0);
  zbCO2.setReporting(/*min*/0, /*max*/300, /*delta*/0);
}

static void blink(int r, int g, int b, int time) {
  #ifdef RGB_BUILTIN
        rgbLedWrite(RGB_BUILTIN, r, g, b);  // White
        delay(time);
        rgbLedWrite(RGB_BUILTIN, 0, 0, 0);  // Turn the RGB LED off
  #endif
}

void setup() {
  Serial.begin(115200);
  //while (!Serial) delay(100);

  Wire.begin(SDA_PIN, SCL_PIN);

  // Sensirion init
  sensor.begin(Wire, SCD41_I2C_ADDR_62);

  uint64_t serialNumber = 0;
  delay(30);

  // Ensure sensor is in clean state
  error = sensor.wakeUp();
  if (error != NO_ERROR) {
    Serial.print("Error wakeUp(): ");
    errorToString(error, errorMessage, sizeof errorMessage);
    Serial.println(errorMessage);
  }

  error = sensor.stopPeriodicMeasurement();
  if (error != NO_ERROR) {
    Serial.print("Error stopPeriodicMeasurement(): ");
    errorToString(error, errorMessage, sizeof errorMessage);
    Serial.println(errorMessage);
  }

  error = sensor.reinit();
  if (error != NO_ERROR) {
    Serial.print("Error reinit(): ");
    errorToString(error, errorMessage, sizeof errorMessage);
    Serial.println(errorMessage);
  }

  error = sensor.setAutomaticSelfCalibrationEnabled(0);
  if (error != NO_ERROR) {
    Serial.print("Error while disabling automatic calibration: ");
    errorToString(error, errorMessage, sizeof errorMessage);
    Serial.println(errorMessage);
  }

  error = sensor.getSerialNumber(serialNumber);
  if (error != NO_ERROR) {
    Serial.print("Error getSerialNumber(): ");
    errorToString(error, errorMessage, sizeof errorMessage);
    Serial.println(errorMessage);
  } else {
    Serial.print("serial number: ");
    PrintUint64(serialNumber);
    Serial.println();
  }

  // Zigbee init after sensor init is fine
  zigbeeInit();

  Serial.println("Setup complete.");
}

void loop() {
  maybeFactoryResetZigbee();

  uint16_t co2Concentration = 0;
  float temperature = 0.0f;
  float relativeHumidity = 0.0f;

  // Wake the sensor up from sleep mode.
  error = sensor.wakeUp();
  if (error != NO_ERROR) {
    Serial.print("Error wakeUp(): ");
    errorToString(error, errorMessage, sizeof errorMessage);
    Serial.println(errorMessage);
    delay(2000);
    return;
  }

  // Ignore first measurement after wake up.
  error = sensor.measureSingleShot();
  if (error != NO_ERROR) {
    Serial.print("Error measureSingleShot(): ");
    errorToString(error, errorMessage, sizeof errorMessage);
    Serial.println(errorMessage);
    delay(2000);
    return;
  }

  // Perform single shot measurement and read data.
  error = sensor.measureAndReadSingleShot(co2Concentration, temperature, relativeHumidity);
  if (error != NO_ERROR) {
    Serial.print("Error measureAndReadSingleShot(): ");
    errorToString(error, errorMessage, sizeof errorMessage);
    Serial.println(errorMessage);
    delay(2000);
    return;
  }

  // Print results
  Serial.print("CO2 [ppm]: ");
  Serial.println(co2Concentration);
  Serial.print("Temperature [°C]: ");
  Serial.println(temperature, 2);
  Serial.print("Humidity [%RH]: ");
  Serial.println(relativeHumidity, 2);

  // ---- Publish to Zigbee ----
  // If we got disconnected for some reason, avoid blocking forever; try next loop.
  if (Zigbee.connected()) {
    zbTH.setTemperature(temperature);
    zbTH.setHumidity(relativeHumidity);
    zbCO2.setCarbonDioxide((float)co2Concentration);
    blink(0, 128, 0, 100);

    // Force an immediate report (useful for long sleep intervals like 5 minutes)
    zbTH.report();
    zbCO2.report();

    Serial.println("Published to Zigbee.");
  } else {
    Serial.println("Zigbee not connected; skipping publish.");
  }

  Serial.println("Sleeping for 1 minute...");
  delay(SLEEP_MS);
}
