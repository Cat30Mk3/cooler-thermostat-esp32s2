
#include <Arduino.h>
#include "globals.h"
#include <OneWire.h>
#include <DallasTemperature.h>

OneWire oneWire(ds18b20_pin);
DallasTemperature sensors(&oneWire);

volatile boolean apTriggerPressed = false;

void IRAM_ATTR onPBFallingEdge()
{
  apTriggerPressed = true;
}

void setup()
{
  Serial.begin(115200);
  delay(10000);

  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LED_Red_Alarm, OUTPUT);
  pinMode(LED_Yellow_AP, OUTPUT);
  pinMode(LED_MOSFET_Gate, OUTPUT);
  pinMode(AP_Trigger_PB, INPUT_PULLUP);

  Serial.print("DS18B20 pin ");
  Serial.print(ds18b20_pin);
  Serial.print(" idle level (expect 1 with pull-up): ");
  pinMode(ds18b20_pin, INPUT);
  Serial.println(digitalRead(ds18b20_pin));
  Serial.print("1-Wire presence pulse (1 = sensor answered): ");
  Serial.println(oneWire.reset());

  sensors.begin();
  attachInterrupt(digitalPinToInterrupt(AP_Trigger_PB), onPBFallingEdge, FALLING);

  sensors.setWaitForConversion(false); // non-blocking: keep loop responsive

  Serial.print("DS18B20 devices found: ");
  Serial.println(sensors.getDeviceCount());
  Serial.print("Parasite power mode: ");
  Serial.println(sensors.isParasitePowerMode());
}

// LED turns on at the press edge (flag set by ISR) and stays on while held (active LOW)
void serviceInterrupt()
{
  if (apTriggerPressed)
  {
    apTriggerPressed = false;
    Serial.println("AP Trigger Button Pressed (Interrupt Service)");
    digitalWrite(LED_BUILTIN, HIGH);
  }
  else if (digitalRead(AP_Trigger_PB) == HIGH)
  {
    digitalWrite(LED_BUILTIN, LOW);
  }
}

void loop()
{
  static unsigned long lastToggleMs = 0;
  static unsigned long convStartMs = 0;
  static bool outputsOn = false;
  static bool convPending = false;

  serviceInterrupt();

  unsigned long now = millis();

  if (now - lastToggleMs >= 1000)
  {
    lastToggleMs = now;
    outputsOn = !outputsOn;
    digitalWrite(LED_Red_Alarm, outputsOn);
    digitalWrite(LED_Yellow_AP, outputsOn);
    digitalWrite(LED_MOSFET_Gate, outputsOn);

    if (!outputsOn && !convPending)
    {
      sensors.requestTemperatures();
      convStartMs = now;
      convPending = true;
    }
  }

  if (convPending && now - convStartMs >= 800) // 12-bit conversion needs 750 ms
  {
    convPending = false;
    Serial.print("Temperature is: ");
    Serial.println(sensors.getTempCByIndex(0));
  }
}