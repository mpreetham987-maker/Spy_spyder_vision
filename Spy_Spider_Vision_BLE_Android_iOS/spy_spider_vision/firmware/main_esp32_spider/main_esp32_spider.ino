/*
  SPY SPIDER - MAIN ESP32 FIRMWARE
  Hardware: original ESP32 DevKit + PCA9685 at 0x40 + 8 servos
  App link: Bluetooth Classic SPP, device name SPY-SPIDER
  Commands: F/B/L/R/X, SPEED:0..100, S1:angle..S8:angle, P:STAND, etc.
*/

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include <BluetoothSerial.h>

BluetoothSerial SerialBT;
String rxLine;
void handleCommand(String cmd);
Adafruit_PWMServoDriver pca(0x40);

const int SERVO_MIN_PULSE = 110;
const int SERVO_MAX_PULSE = 510;

// App channels S1..S8 map to PCA9685 channels 0..7.
const uint8_t servoChannel[8] = {0, 1, 2, 3, 4, 5, 6, 7};

int hipCenter[4] = {90, 90, 90, 90};
int legCenter[4] = {90, 90, 90, 90};
int hipDir[4] = {1, -1, 1, -1};
int legDir[4] = {1, -1, 1, -1};

const int STRIDE = 25;
const int LIFT_ANGLE = 30;

enum Movement { STOPPED, FORWARD, REVERSE, TURN_LEFT, TURN_RIGHT };
Movement movement = STOPPED;

int gaitStep = 0;
int gaitPhase = 0;
unsigned long lastGait = 0;
int speedPercent = 50;
int phaseTime = 165;
bool emergencyLatched = false;
bool autoMode = false;
int servoAngles[8] = {90, 90, 90, 90, 90, 90, 90, 90};
bool bluetoothWasConnected = false;
unsigned long lastStatusAt = 0;
const unsigned long STATUS_INTERVAL_MS = 500;

void sendStatus() {
  if (!SerialBT.connected()) return;
  String packet = "STATUS:MODE=";
  packet += emergencyLatched ? "ESTOP" : (autoMode ? "AUTO" : "MANUAL");
  packet += ",ESTOP=";
  packet += emergencyLatched ? "1" : "0";
  packet += ",MOVE=";
  packet += movement == STOPPED ? "0" : "1";
  packet += ",SPEED=";
  packet += String(speedPercent);
  // Battery sensing stays unavailable until the actual pack, ADC pin,
  // voltage divider, and calibration have been confirmed.
  packet += ",BAT=NA,VOLT_MV=NA,SIG=NA";
  for (int channel = 0; channel < 8; channel++) {
    packet += ",S";
    packet += String(channel + 1);
    packet += "=";
    packet += String(servoAngles[channel]);
  }
  SerialBT.println(packet);
}

void setServo(uint8_t appChannel, int angle) {
  if (appChannel < 1 || appChannel > 8) return;
  angle = constrain(angle, 0, 180);
  servoAngles[appChannel - 1] = angle;
  int pulse = map(angle, 0, 180, SERVO_MIN_PULSE, SERVO_MAX_PULSE);
  pca.setPWM(servoChannel[appChannel - 1], 0, pulse);
}

void setHip(int leg, int relative) {
  int angle = constrain(hipCenter[leg] + relative * hipDir[leg], 0, 180);
  setServo(leg * 2 + 1, angle);
}

void setLeg(int leg, int relative) {
  int angle = constrain(legCenter[leg] + relative * legDir[leg], 0, 180);
  setServo(leg * 2 + 2, angle);
}

void standPose() {
  for (int leg = 0; leg < 4; leg++) {
    setHip(leg, 0);
    setLeg(leg, 0);
  }
}

void sitPose() {
  // Conservative crouch. Adjust after testing your linkage.
  for (int leg = 0; leg < 4; leg++) {
    setHip(leg, 0);
    setLeg(leg, -20);
  }
}

void liftPairA() { setLeg(0, -LIFT_ANGLE); setLeg(3, -LIFT_ANGLE); }
void lowerPairA() { setLeg(0, 0); setLeg(3, 0); }
void liftPairB() { setLeg(1, -LIFT_ANGLE); setLeg(2, -LIFT_ANGLE); }
void lowerPairB() { setLeg(1, 0); setLeg(2, 0); }

void forwardPairA() {
  setHip(0, STRIDE); setHip(3, STRIDE);
  setHip(1, -STRIDE); setHip(2, -STRIDE);
}
void forwardPairB() {
  setHip(1, STRIDE); setHip(2, STRIDE);
  setHip(0, -STRIDE); setHip(3, -STRIDE);
}
void reversePairA() {
  setHip(0, -STRIDE); setHip(3, -STRIDE);
  setHip(1, STRIDE); setHip(2, STRIDE);
}
void reversePairB() {
  setHip(1, -STRIDE); setHip(2, -STRIDE);
  setHip(0, STRIDE); setHip(3, STRIDE);
}
void leftPairA() {
  setHip(0, -STRIDE); setHip(3, STRIDE);
  setHip(1, STRIDE); setHip(2, -STRIDE);
}
void leftPairB() {
  setHip(1, -STRIDE); setHip(2, STRIDE);
  setHip(0, STRIDE); setHip(3, -STRIDE);
}
void rightPairA() {
  setHip(0, STRIDE); setHip(3, -STRIDE);
  setHip(1, -STRIDE); setHip(2, STRIDE);
}
void rightPairB() {
  setHip(1, -STRIDE); setHip(2, -STRIDE);
  setHip(0, -STRIDE); setHip(3, STRIDE);
}

void runGait() {
  if (gaitStep == 0) {
    if (gaitPhase == 0) liftPairA();
    else if (gaitPhase == 1) {
      if (movement == FORWARD) forwardPairA();
      else if (movement == REVERSE) reversePairA();
      else if (movement == TURN_LEFT) leftPairA();
      else if (movement == TURN_RIGHT) rightPairA();
    } else lowerPairA();

    if (++gaitPhase > 2) { gaitPhase = 0; gaitStep = 1; }
  } else {
    if (gaitPhase == 0) liftPairB();
    else if (gaitPhase == 1) {
      if (movement == FORWARD) forwardPairB();
      else if (movement == REVERSE) reversePairB();
      else if (movement == TURN_LEFT) leftPairB();
      else if (movement == TURN_RIGHT) rightPairB();
    } else lowerPairB();

    if (++gaitPhase > 2) { gaitPhase = 0; gaitStep = 0; }
  }
}

void startMovement(Movement next) {
  if (emergencyLatched) return;
  movement = next;
  gaitStep = 0;
  gaitPhase = 0;
  lastGait = millis();
}

void handleCommand(String cmd) {
  cmd.trim();
  if (!cmd.length()) return;

  if (cmd.startsWith("PING:")) {
    SerialBT.print("PONG:");
    SerialBT.println(cmd.substring(5));
    return;
  }

  if (cmd == "ESTOP") {
    emergencyLatched = true;
    movement = STOPPED;
    standPose();
    sendStatus();
    return;
  }

  if (cmd == "P:RESET") {
    emergencyLatched = false;
    autoMode = false;
    movement = STOPPED;
    standPose();
    sendStatus();
    return;
  }

  if (emergencyLatched) return;

  if (cmd == "F") startMovement(FORWARD);
  else if (cmd == "B") startMovement(REVERSE);
  else if (cmd == "L") startMovement(TURN_LEFT);
  else if (cmd == "R") startMovement(TURN_RIGHT);
  else if (cmd == "X") { movement = STOPPED; standPose(); }
  else if (cmd == "P:STAND" || cmd == "P:HOME") {
    movement = STOPPED; standPose();
  }
  else if (cmd == "P:SIT") {
    movement = STOPPED; sitPose();
  }
  else if (cmd == "P:WALK") startMovement(FORWARD);
  else if (cmd.startsWith("SPEED:")) {
    speedPercent = constrain(cmd.substring(6).toInt(), 0, 100);
    // This changes the actual gait phase interval, from 260 ms down to
    // 70 ms. It controls gait cadence, not measured wheel RPM.
    phaseTime = map(speedPercent, 0, 100, 260, 70);
  }
  else if (cmd.startsWith("S") && cmd.indexOf(':') > 1) {
    int colon = cmd.indexOf(':');
    int channel = cmd.substring(1, colon).toInt();
    int angle = cmd.substring(colon + 1).toInt();
    if (channel >= 1 && channel <= 8) setServo(channel, angle);
  }
  else if (cmd == "MODE:MANUAL") {
    autoMode = false;
  }
  else if (cmd == "MODE:AUTO") {
    autoMode = true;
  }

  sendStatus();
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  pca.begin();
  pca.setPWMFreq(50);
  delay(300);
  standPose();

  if (!SerialBT.begin("SPY-SPIDER")) {
    Serial.println("Bluetooth Classic SPP failed to start");
  } else {
    Serial.println("SPY-SPIDER Bluetooth Classic SPP ready");
  }
}

void serviceBluetooth() {
  const bool connected = SerialBT.connected();
  if (!connected) {
    if (bluetoothWasConnected) {
      // Stop walking if the controller link is lost.
      movement = STOPPED;
      standPose();
      bluetoothWasConnected = false;
    }
    return;
  }

  if (!bluetoothWasConnected) {
    bluetoothWasConnected = true;
    sendStatus();
  }

  while (SerialBT.available()) {
    const char c = static_cast<char>(SerialBT.read());
    if (c == '\n' || c == '\r') {
      if (rxLine.length()) handleCommand(rxLine);
      rxLine = "";
    } else if (rxLine.length() < 48) {
      rxLine += c;
    } else {
      rxLine = "";
    }
  }

  if (millis() - lastStatusAt >= STATUS_INTERVAL_MS) {
    lastStatusAt = millis();
    sendStatus();
  }
}

void loop() {
  serviceBluetooth();
  if (!emergencyLatched && movement != STOPPED &&
      millis() - lastGait >= (unsigned long)phaseTime) {
    lastGait = millis();
    runGait();
  }
}
