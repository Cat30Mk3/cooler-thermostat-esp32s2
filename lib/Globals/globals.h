#pragma once


#define LED_BUILTIN   15
#define LED_Red_Alarm 21
#define LED_Yellow_AP 17
#define LED_MOSFET_Gate 36
#define ds18b20_pin 6
#define AP_Trigger_PB 37

#define I2C_SDA 33
#define I2C_SCL 35

// === Analog sensing ===
#define ACS712_PIN          1       // ADC1_0, via 10k/20k divider
#define VIN_SENSE_PIN       2       // ADC1_1, via 100k/10k divider
#define ACS712_DIV_RATIO    1.5f    // (10k+20k)/20k
#define VIN_DIV_RATIO       11.0f   // (100k+10k)/10k
#define ACS712_ZERO_MV      2500.0f // nominal Vout at 0 A (Vcc/2); calibrate later
#define ACS712_MV_PER_A     185.0f  // 5 A variant
#define ADC_SAMPLES         16


// === Serial debug macros ===
// // Set to 1 to enable Serial prints and debug delays

//#define SERIAL_DEBUG_ENABLE 1

#if (SERIAL_DEBUG_ENABLE)
  #define DBG_PRINT(x)    Serial.print(x)
  #define DBG_PRINTLN(x) Serial.println(x)
  #define DBG_PRINTF(...) Serial.printf(__VA_ARGS__)  //example of variadic macro for printf    
  //#define DBG_PRINTLN(...) Serial.println(__VA_ARGS__)  //example of variadic macro for println
  #define DBG_DELAY(ms)  delay(ms)
  #define DBG_FLUSH()    Serial.flush()
#else
  #define DBG_PRINT(x)
  #define DBG_PRINTLN(x)
  #define DBG_PRINTF(...)   
  #define DBG_DELAY(ms)
  #define DBG_FLUSH()
#endif


