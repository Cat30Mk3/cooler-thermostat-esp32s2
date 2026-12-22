# Cooler Thermostat - "Avalon Cool"

An embedded thermostat system for the MobiCool Portable Cooler based on ESP32 S2.
The system provides a setpoint cooling algorithm with hysteresis replacing the original always-on design.
Energy monitoring, trending and datalogging features allow advanced analysis and tuning of the cooling function.

<p align="center">
<img width="45%"  alt="MobiCool" src=images\mobicool.jpeg />
<img width="45%"  alt="Custom Avalon Cool Status Panel " src=images\cooler-control-panel.jpeg />
</p>  
<p align="center">
<img width="45%"  alt="Main Page" src=images\Cooler-Main.png />
<img width="45%" width="503" height="797" alt="Trend" src=images\Cooler-Trend.png />
</p>
<p align="center">
<img width="45%" width="973" height="1521" alt="Energy Meters" src=images\Cooler-Energy-Meters.png/>
</p>
<p align="center">
<img width="45%"  alt="Menu Page" src=images\Cooler-Menu.png />
<img width="45%" width="1645" height="1125" alt="OTA" src=images\Cooler-OTA.png/>
</p>
<p align="center">
<img width="45%"  alt="ESP32 S2 PCB" src=images\cooler-thermostat-pcb.jpg/>
<img width="45%"  alt="LCD PB PCB" src=images\cooler-thermostat-led-pcb.jpg/>
</p>

## Features
- **Cooler Thermostat - ESP32 S2**: integrated Active Portal Web Site
- auto cooling to setpoint with hysteresis
- customizable multi parameter Trend Charting and statistics
- Energy Metering and Calculated Savings compared to Constant On operation
- data logging and csv export with date and time stamp
- battery backed up real time clock and reset capability - multi time zones / DST
- settable safety cut offs: low and high temperature, low voltage cutoffs with auto reset
- LED status / alarm panel
- command line diagnostic Serial output
- remote USB (extended Boot & Reset PB) Program Upgrade and
- Over-The-Air Program Upgrade 



