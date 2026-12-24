# Cooler Thermostat - "Avalon Cool"

This project is an embedded thermostat system for the MobiCool Portable Cooler used on our sailboat Avalon.
- The system provides a setpoint cooling algorithm with hysteresis replacing the original always-on design.
- The system improves energy efficiency and prevents freeze up due to over cooling.
- Safety features protect against battery depletion and failure of the cooling equipment.
- Energy monitoring, trending and datalogging features allow advanced analysis and tuning of the cooling function.
- Active Portal WiFi access provides status, monitoring, and parameter adjustment as well as over-the-air program updating.

<p align="center">
  <img align="middle" width="45%" alt="MobiCool" src="images/mobicool.jpeg" />
  <img align="middle" width="45%" alt="Custom Avalon Cool Status Panel" src="images/cooler-control-panel.jpeg" />
</p>

<p align="center">
<img width="50%" width="973" height="1521" alt="PCB - photo" src=images\PCB-photo.jpeg/>
</p>



<p align="center">
  <img align="top" width="45%" alt="Main Page" src="images/Cooler-Main-rev1.png" />
  <img align="top" width="45%" alt="Trend" src="images/Cooler-Trend.png" />
</p>



<p align="center">
<img width="45%" width="973" height="1521" alt="Energy Meters" src=images\Cooler-Energy-Meters.png/>
</p>


<p align="center">
  <img align="top" width="45%"  alt="Menu Page" src=images\Cooler-Menu.png />
  <img align="top" width="45%" alt="OTA" src=images\Cooler-OTA.png/>
</p>

<p align="center">
<img align="middle" width="45%" width="973" height="1521" alt="Clock Set" src=images\Cooler-clock.png/>
<img align="middle" width="45%" alt="Serial CLI" src=images\Cooler-serial-CLI.png/>
</p>


<p align="center">
  <img align="middle" width="45%"  alt="Schematic" src="images\cooler thermostat schematic.jpg"/>
 <img align="middle" width="45%"  alt="ESP32 S2 PCB" src="images\cooler thermostat pcb.jpg"/>
</p>

## Features
- **Cooler Thermostat - ESP32 S2 Mini**: integrated Active Portal Web Site
- auto cooling to setpoint with hysteresis
- customizable multi parameter Trend Charting and statistics
- Energy Metering and Calculated Savings compared to Constant On operation
- data logging and csv export with date and time stamp
- battery backed up real time clock and reset capability - multi time zones / DST
- settable safety cut offs: low and high temperature, low voltage cutoffs with auto reset
- LED status / alarm panel
- USB Command Line Interface for diagnostics and ADC calibration
- remote USB (extended USB,  Boot & Reset PBs) for program updating and serial command line interface
- Over-The-Air program updating 

## Components
- Wemos LoLin ESP32 S2 Mini microcontroller 
- DS18B20 temperature sensor
- ACS712T Current Sensor
- DS3231 Battery-backed real time clock
- LM2596 adjustable voltage regulator
- IRLZ44N N-channel Power MOS FET

