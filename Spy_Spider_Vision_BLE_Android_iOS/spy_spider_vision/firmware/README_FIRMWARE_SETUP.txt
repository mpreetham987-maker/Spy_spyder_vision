SPY SPIDER VISION - CLASSIC BLUETOOTH SPP FIRMWARE
===================================================

HARDWARE
--------
1) Main ESP32 DevKit V1 (original ESP32)
   - PCA9685 at I2C address 0x40
   - SDA = GPIO21, SCL = GPIO22
   - PCA9685 channels 0..7 are app servo channels S1..S8
   - Bluetooth Classic SPP device name: SPY-SPIDER
   - Upload: firmware/main_esp32_spider/main_esp32_spider.ino

2) AI Thinker ESP32-CAM (OV2640)
   - Upload: firmware/esp32_cam_stream/esp32_cam_stream.ino
   - Wi-Fi AP: SPIDER-CAM
   - Use the Wi-Fi credentials configured in the camera firmware.
   - Stream URL: http://192.168.4.1:81/stream
   - Web test page: http://192.168.4.1

APP CONNECTION
--------------
1. Select "ESP32 Dev Module" and the correct COM port in Arduino IDE.
2. Upload the main ESP32 sketch below.
3. In Spy Spider Vision, scan and connect to SPY-SPIDER over Bluetooth.
   Android may ask to pair; accept the pairing prompt.
4. For video, connect phone Wi-Fi to SPIDER-CAM using the credentials configured in its firmware.
   If asked about no internet, stay connected.
5. In Camera Settings, use http://192.168.4.1:81/stream.

UPLOAD MAIN ESP32 FIRMWARE
--------------------------
1. Install Arduino IDE and the "Adafruit PWM Servo Driver Library".
2. Select board "ESP32 Dev Module" and the correct COM port.
3. Upload firmware/main_esp32_spider/main_esp32_spider.ino.
4. BluetoothSerial is included with the Espressif ESP32 Arduino board package.

COMMAND PROTOCOL
----------------
F          forward
B          backward
L          turn left
R          turn right
X          stop
S1:90      set app servo channel 1 to 90 degrees (S1..S8)
SPEED:50   set gait cadence (0..100)
PING:1     request a round-trip link measurement; reply is PONG:1
P:STAND    stand
P:SIT      crouch
P:HOME     home/stand
P:WALK     walk forward
P:RESET    clear emergency stop and stand
ESTOP      emergency stop

LIVE STATUS
-----------
The firmware reports movement state, gait-speed setting, and each servo's
current PCA9685 target angle over SPP. These are controller/driver command
values; the servos do not provide physical position feedback.

Battery percentage and voltage are reported as unavailable (NA). This sketch
does not assume a battery type, ADC pin, or voltage-divider ratio. To report
real battery readings, first confirm the battery pack and a safe resistor
divider connected to an ESP32 ADC pin; then configure and calibrate the
firmware for that exact hardware. The app displays a dash until valid readings
arrive, instead of showing a fabricated 0%.

IMPORTANT POWER / SAFETY
------------------------
- Do NOT power 8 servos from ESP32 5V/3.3V or USB programmer pins.
- Use a separate regulated servo supply sized for your servos.
- Connect servo-supply GND, PCA9685 GND, and main ESP32 GND together.
- PCA9685 V+ goes to servo supply positive; logic VCC goes to 3.3V.
- Disconnect power before changing servo wiring.
- Test with robot lifted off the floor and legs unobstructed.
- Confirm each servo's mechanical center and direction before walking.
- Emergency stop is ESTOP; reset/re-arm is P:RESET.
- If the Bluetooth link drops while walking, the firmware stops and stands.
