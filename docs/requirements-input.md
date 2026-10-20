# Cooler Controller Requirements Input

## 1. Goal
- One-sentence purpose: 
Create a configurable thermostat controller for the currently "always on" Mobicool 34 litre insulated cooler using an ESP32.
- What is being cooled 
The cooler is used on our boat to keep drinks and food cool while cruising. The cooler's present operation draws a continuous 4 amps at 12 volts. This unnecessarily draws down valuable battery resources and over-cools (frosts up) the cooling unit. Managing energy consumption is critical for this application.  
- Why temperature accuracy matters: 
Temperature accuracy must be held within about 2 degrees C to keep contents from spoiling but bot freezing. Settable maximum and minimum temperature settings (to 1/10th of degree C) must be accessable via WiFi Captive Portal Access Point Web page, providing a simple hysterisis style on-off control.  

## 2. Cooler & Thermal Details
- Cooler type / size (volume, insulation, dimensions):Mobicool 12v Cooler, 34 litre 
Outer Dimensions: 21.3" x 13.8" x 17.5" (54 x 35 x 44.5 cm)
Inner Dimensions: 17" x 10 x 13.3" (43 x 25.6 x 33.7)
approxiamately 1.5" thick styrofoam insulation
- Cooling method: [Peltier/TEC]
- Heating needed too (hot/cold mode)? [no - warming never used but capable]
- Cooling element details (model, voltage, wattage, current): 12vdv input - continuous 4A draw on cool. selectable heat or cool. Heating is never used but remains operational.
Peltier device has: red wire + 12v, black wire - 12v, two yellow wires (one selects cooling, the other selects heat); a slide switch selects heat, cool, or off; red LED lights when heating.
 selected, green LED when cooling selected. The control system will use an N channel MOSFET (IRLZ44N) to switch on and off the entire Mobicool 12v power supply.
- Fans / heatsinks: fan exhausts hot air drawn from heat sink style Peltier device 
- Typical ambient temperature range: cools items up to 50°F below ambient temperature or warm items up to 43°F above ambient temperature
- Typical heat load (door openings, items added warm): Top lid opens for access 
- Expected pull-down time target: unknown

## 3. Temperature Requirements
- Setpoint range (min–max): must be adjustable: 
- Default setpoint: min 3.0 degC  max 5.0 degC, low voltage cut-off 11.5 volts
- Required control accuracy (± degrees):  +/- 1 degC
- Units: [C | F | selectable]  use C degrees only - display and setting to 1/10th of a degree C
- Allowed overshoot / undershoot: yes
- Absolute safety limits (hard high and low cutoff):  low cut off 1 deg C , high cut off 6 degree C
- Max time allowed above a given temp (food safety alarm?):  30 minutes -- provide GPIO high temp LED alarm

## 4. Sensors
- Sensors - tested operational: DS18B20 (interior temperature) , ACS712T 05B (controlled load current), battery backed DS3231 RTC (real time date and time)
- Door sensor? [no]
- Other sensing: 12v voltage divider sensing via ESP32 ADC
- Behavior when a sensor fails: use same alarm LED - flash when sensor fails 

## 5. Outputs / Actuators
- What must be switched or driven: the entire Mobicool cooler 12vdc power supply (TEC + Fan)
- Drive method on hand: MOSFET module (IRLZ44N N-channel)-  switched negative) (tested and operational)
- Required PWM control vs on/off:  use simple ON / off control, also have setting to select: auto / / manual operation, and manual on/off all settings provided via Captive Portal WiFi Access Point web page
- Compressor protection (min off-time, start delay): There is no compressor

## 6. Power
- Supply source: 12V boat 240AH lead acid battery which is charged via AC charger, MPPT Solar Charger and engine alternator
- Voltage and max current available: voltage may rise to 14.5 voltas when charging, 
- Battery? Low-voltage cutoff needed? [yes/no, thresholds] low votage cut-off is 'phase 2' with settable cut-off voltage, 12v monitor via voltage divider and esp32 ADC, on exceeding low voltage threshold, stop cooling and raise alarm (flash alarm LED and display state in AP)   
- ESP32 power method (buck converter model): LM2596 DC-DC Step Down Power Supply Module 3A Adjustable Step Down Module Buck Converter set to 12v input, 5 volt output
- Behavior on power loss and restore (resume vs. wait): resume previous operation - expect frequent power loss

## 7. ESP32 Hardware
- Exact board:  wemos esp32-s2 mini
- Parts already purchased (list with part numbers or links): wemos esp32-s2 mini, battery backed DS3231, LM2596 DC-DC buck converter, DS18B20 Temperature sensor, 
- Free to choose additional parts? [yes/no, budget] yes $50CA
- Existing wiring/pin assignments:
AP_Trigger_PB		GPIO 37
MOSFET_Gate			GPIO 36
LED_Red_Alarm_Pin	GPIO 21
LED_Yellow_Pin		GPIO 17
12vdc_ADC			GPIO 2
ACS712T_ADC			GPIO 1
DS18B20				GPIO 6
I2C_SCL				GPIO 35
I2C_SDA				GPIO 33

- Enclosure / environment: installed on a soldered proto board added internal to lid of cooler and adjacent to exiting cooler control circuit board - the hardware has been built and tested with all sensors and mosfet circuitry tested and operational

## 8. User Interface
- Local UI : manual trigger push button for AP, blue LED to indicate cooliung is on, Single Alarm red LED to indicate sensor failure ( coded flashes to indicate alarm type), failure to maintain temperature in safe limits (coded flashes to indicate alarm type), yellow LED to indicate AP is available.
- Display content wanted : All via Captive Portal Access Point (will use iPhone 17 or iPad Air to access)
temperature (live update), maximum temperature (cooling turns on), minimum temperature (cooling turns off), high and low temperature saftey limits, 12v voltage level, load currrent level, calculated power, energy used (today & yesterday)  Auto / manual operation selection, Manual on/off selection, alarm state (multiple simultaneous alarms must be accomodated),graphical display of temperature, 12v level by minute for 48 hours - resets on total loss of power?  - vertical axis fixed for each quantity - one quantity at a time (selectable)
battery backed up DS3231 is used for timestamping data, its date and time is set via AP
- Remote UI: [Captive Portal Access Point web page] 
- Alarms/notifications : single alarm LED mounted on cooler lid (displays multiple alarm states via varied flash - CLAUDE TO ERSTABLISH SUITABLE FLASH TABLE) and displayed live via Captive Portal Access Point web page. Auto clear alarms when no longer in alarm state. Alarm for: low votage cut-off, temperature sensor fail, out of temperature range  - must be able to accomodate multiple simultaneous alarms

## 9. Connectivity & Data
- WiFi available? WifI Access Points not available, only Captive Portal accessed by iPhone or iPad. Use previously developed Secrets.h scheme to manage captive portal password): 
- Time source (NTP, RTC, none): battery backed up ds3231 rtc
- Data logging : one minute data logging for last 48 hours of temperature and 12 voltage - graphical display (quantity selectable) 
- OTA firmware updates? nice to have .. but is this possible with esp32 s2 mini and data logging memory requirements?
- Security needs (password for web UI, TLS): yes for access to captive portal .. use secrets.h method

## 10. Control Behavior
- Preferred algorithm: [on/off with hysteresis]
- Auto-tuning wanted? NO
- Fan control strategy: Fan off when cooling off (minimize load / battry drain)
- planning for mosfet IRLZ44N to open negative to exiting PELTIER  device and fan 
- Defrost or ice-prevention needs:  
assumed that frost will be prevented by keeping temperature above freezing (froast is currently a problem with always on operation)
- Operating modes: Automatic: hysterisis on/off between maximum and minimum settings; Manual: continuous ON/Off depending on setting - must resume last setting after complete loss of power - all cooling states supervised by low-volatge monitor
- Schedules (different setpoints by time)? NO

## 11. Settings & Persistence
- Which settings must survive reboot (max & min setpoints, Auto/Manual operation mode, Manual ON/OFF selection): 
- Calibration needs (sensor offset): yes - temperature offset setting
- Factory reset method: (Auto mode, default max/min settings) reset via Captive Portal Reset selection (with confirmation)

## 12. Reliability & Safety
- What is the worst thing that could happen if the controller fails: spoiled contents or frost build up, battery capacity depletion beyond recoverable point (current worst case remains same)
- Required fail-safe state for outputs: fail safe control OFF, ALARM 
- Watchdog / auto-recovery expectations: CLAUDE TO RECOMMEND NEED FOR WATCHDOG & IMPLEMENTATION. auto-recovery after power fail is essential (complicates data logging / graphing)
- Electrical safety considerations (mains voltage involved? fuses?): mains voltage not involved - 12V 5A fuse upstream of buck converter

## 13. Development Constraints
- Framework preference: Arduino Framework
- Language/style preferences: English
- Libraries to use or avoid:
   Leverage or mimic existing project work including:
   the Access Point Web page design and Secrets.h scheme of the matrix clock project 
   and DS18B20 libray used in
   ("D:\Active_Projects\Microcontrollers\Projects\2026-05-13 - matrixClock - esp32wroom-feather")
   Break code into include files or libraries based on functional grouping of routines
   Create a Globals library for global variables, and preprocessor macro definitions
- Claude to develop test plan for each phase and provide methods to confirm success /fail
- My skill level (hardware / firmware): hardware: high firmware:intermediate
- Test equipment available: yes to all:  (multimeter, scope, logic analyzer, reference thermometer): 
- Deadline / priority tradeoffs (simple and robust vs. feature rich): simple and robust

## 14. Project Sequencing
- Phase 1 
	- hysteresis cooling Control
	- safety limit activation
	- use serial print to monitor 
	- adjustable settings persist after power down
	- alarm mode flashing of LED_Red_Alarm 
	- real time data collection: interior temp, 12vdc, load current, power, cooling on/off

- Phase 2
	- Access Point / Captive Portal: (style and function based on matric clock project)
		- activate AP availability with push button - light LED_Yellow_AP when AP available(timeout after 30 seconds of not connecting)
		- main page display:
			- real time data: temperature, 12vdc voltage, current, power
			- menu of pages: temperature settings, clock settings
			- exit and reboot with confirmation 
		- temperature settings page:
			- temperature max/min setting, safety temperature max/min setting, auto/manual setting, man on/off setting, low voltage cut-off
			- exit to main page
		- clock settings page (exactly same as matrix clock project)
			- set TZ, Date, Time
			- exit to main page
			
- Phase 3 - add energy calculations
	- integrate power into energy (today, yesterday, continuous)
	- calculate theortetical energy used if there was no temperature control (today, yesterday, continuous)
	- add energy display page and link to main menu
	- display of energy( today, yesterday, continous) - compare to theoretical no conytol and show difference
	- provide energy reset buttons with confirmation: today, yesterday, continous (resets both actual and theoretical no control energy)
	
- Phase 4 - "nice to have" graphs	(line or bar charts)
	- I NEED HELP FROM CLAUDE SORTING OUT WHAT IS PRACTICAL TO ACHEIVE - I RECOGNIZE THAT COLLECTING AND DISPLAYING SO MUCH DATA IS NOT PRACTCAL - NEED TO FOCUS ON PURPOSE OF DISPLAYING THIS DATA:
			- I want to see cycling of cooling to maintain desired temperature,
			- I want to see how the temperature actually cycles between max and min as set points widen -- how far can i stretch power off and save energy use
			- I want to see how battery voltage level varies over time, 
			- perhaps i should have a second ds18b20 sensor to measure external ambiant temp in order to determine energy required to maintain variuos differential temps??


	- record realtime data minute averages for 48 hours: temperature, 12vdc voltage, current, power, cooling on/off
	- timestamp data

	- add graphic display page and link to main menu (Claude recommendations welcome)
		- provide a graph of minute values for 48 hours with selectable data quantity - timestamp horizontal axis (reference Victron BVM712 battery monitor graph screens for examples)



		
- Explicitly out of scope: internet connection, NTP,  mqqt, messaging (location of use makes this impractable)

## 15. Acceptance Criteria (how we'll know it works)
-Holds 4.0C ± 1.0C for 24h at 25C ambient with 10 door openings
- reliable real time temperature display, setting of adjustable variables
- reliable monitor state of datalogging with graphics 
- reliable access to Captive Portal 
