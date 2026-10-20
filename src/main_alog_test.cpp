#include <Arduino.h>
#include "globals.h"

static unsigned long lastToggleMs = 0;
static const unsigned long LOAD_ON_MS = 30000;
static const unsigned long LOAD_OFF_MS = 10000;

static float readPinMv(uint8_t pin)
{
  uint32_t sum = 0;
  for (uint8_t i = 0; i < ADC_SAMPLES; i++)
  {
    sum += analogReadMilliVolts(pin);
  }
  return (float)sum / ADC_SAMPLES;
}

void setup()
{
  Serial.begin(115200);
  delay(10000); // time to open the serial monitor

  pinMode(LED_MOSFET_Gate, OUTPUT);
  digitalWrite(LED_MOSFET_Gate, LOW);

  analogSetPinAttenuation(ACS712_PIN, ADC_11db);
  analogSetPinAttenuation(VIN_SENSE_PIN, ADC_11db);

  Serial.println("Analog test: MOSFET gate ON 30 s / OFF 10 s");
  lastToggleMs = millis();
}

void loop()
{
  static unsigned long lastPrintMs = 0;
  static bool loadOn = false;

  unsigned long now = millis();

  // Long ON period so the TEC current and the meter reading can settle
  unsigned long periodMs = loadOn ? LOAD_ON_MS : LOAD_OFF_MS;
  if (now - lastToggleMs >= periodMs)
  {
    lastToggleMs = now;
    loadOn = !loadOn;
    digitalWrite(LED_MOSFET_Gate, loadOn);
  }

  if (now - lastPrintMs >= 1000)
  {
    lastPrintMs = now;

    float acsPinMv = readPinMv(ACS712_PIN);
    float acsMv = acsPinMv * ACS712_DIV_RATIO;
    float amps = (acsMv - ACS712_ZERO_MV) / ACS712_MV_PER_A;

    float vinPinMv = readPinMv(VIN_SENSE_PIN);
    float vin = vinPinMv * VIN_DIV_RATIO / 1000.0f;

    Serial.print("Load ");
    Serial.print(loadOn ? "ON " : "OFF");
    Serial.print(" | ACS712 pin ");
    Serial.print(acsPinMv, 0);
    Serial.print(" mV, sensor ");
    Serial.print(acsMv, 0);
    Serial.print(" mV, ");
    Serial.print(amps, 2);
    Serial.print(" A | 12V pin ");
    Serial.print(vinPinMv, 0);
    Serial.print(" mV, Vin ");
    Serial.print(vin, 2);
    Serial.println(" V");
  }
}
