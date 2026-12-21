# Cooler Thermostat - "Avalon Cool"

This is a PlatformIO-compatible version of the matrixClock project, migrated from Arduino IDE.
<p align="center">
<img width="45%"  alt="MobiCool" src=images\mobicool.jpeg />
<img width="45%"  alt="Custom Avalon Cool Status Panel " src=images\cooler-control-panel.jpeg />
</p>  
<p align="center">
<img width="45%"  alt="Main Page" src=images\Cooler-Main-redesign.png />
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
- **LED Matrix Display**: Supports two display panel configurations: 1x4 (4) and 2x8 (16) 8x8 led matrix modules
- **multiple display formats** vertical and horizontal scrolling, multizone displays, custom characters
- 2x8 configuration supports double height font
- **Temperature Monitoring**: Local DS18B20 sensors and remote MQTT temperature data
- **WiFi & MQTT**: Full MQTT integration for remote sensor data display
- **Time Management**: battery backedup RTC with timezone support and NTP synchronization
- **Non-Blocking Operations**: All time-sensitive operations use Ticker for non-blocking execution
- **ISR Handlers**: Button inputs for **FUTURE** user interaction
  
