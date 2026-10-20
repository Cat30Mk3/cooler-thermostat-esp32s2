#include <Arduino.h>
#include <Wire.h>
#include "globals.h"
#include "RTClib.h"

RTC_DS3231 rtc;

static void scanI2C()
{
  Serial.println("I2C scan:");
  uint8_t found = 0;
  for (uint8_t addr = 1; addr < 127; addr++)
  {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0)
    {
      Serial.print("  device at 0x");
      Serial.println(addr, HEX);
      found++;
    }
  }
  Serial.print("  devices found: ");
  Serial.println(found);
}

void setup()
{
  Serial.begin(115200);
  delay(10000); // time to open the serial monitor

  Wire.begin(I2C_SDA, I2C_SCL);
  scanI2C(); // expect 0x57 (AT24C32 EEPROM, if present) and 0x68 (DS3231)

  if (!rtc.begin(&Wire))
  {
    Serial.println("RTC NOT FOUND");
    return;
  }

  Serial.print("RTC lost power flag: ");
  Serial.println(rtc.lostPower());

  if (rtc.lostPower())
  {
    Serial.println("Setting RTC to compile time");
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }
}

void loop()
{
  static unsigned long lastMs = 0;
  unsigned long now = millis();
  if (now - lastMs < 1000)
  {
    return;
  }
  lastMs = now;

  DateTime t = rtc.now();
  char buf[] = "YYYY-MM-DD hh:mm:ss";
  Serial.print(t.toString(buf));
  Serial.print("  RTC temp: ");
  Serial.print(rtc.getTemperature());
  Serial.println(" C");
}
