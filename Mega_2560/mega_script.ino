// ============================================
//                 MINISAT-1 
// ============================================

#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <LiquidCrystal_I2C.h>

// ============ PIN DEFINITION ============

#define LED_BUILTIN_PIN  13
#define LED_EXT_PIN      12
#define BUZZER_PIN        8
#define TOUCH_PIN         2

// ============ HARDWARE ============

Adafruit_MPU6050 mpu;
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ============ STATE MACHINE ============

enum MissionState : uint8_t {
  ST_STANDBY = 0,
  ST_ARMED   = 1,
  ST_ASCENT  = 2,
  ST_APOGEE  = 3,
  ST_DESCENT = 4,
  ST_LANDED  = 5,
  ST_ABORT   = 6
};

const char* STATE_NAMES[] = {
  "STANDBY", "ARMED", "ASCENT", "APOGEE",
  "DESCENT", "LANDED", "ABORT"
};

// ============ TELEMETRY STRUCT ============

struct __attribute__((packed)) TelemetryPacket {
  uint8_t sync1 = 0xAA;
  uint8_t sync2 = 0x55;
  uint16_t seq = 0;
  uint32_t t = 0;
  uint8_t state = 0;
  float ax = 0, ay = 0, az = 0;
  float gx = 0, gy = 0, gz = 0;
  float aMag = 0, maxA = 0;
};

TelemetryPacket packet;

// ============ MISSION VARIABLES ============

MissionState currentState = ST_STANDBY;
unsigned long stateStartMs    = 0;
unsigned long missionStartMs  = 0;
unsigned long lastTelemMs     = 0;
unsigned long lastLCDupdateMs = 0;
unsigned long lastBlinkMs     = 0;
unsigned long lastTouchLog    = 0;

float maxAccelMag = 0;
bool  lastTouchState = HIGH;

// ============ UTILITIES ============

void playTone(int freq, int duration) {
  tone(BUZZER_PIN, freq, duration);
}

void beepOK() {
  playTone(1500, 80);
  delay(120);
  playTone(2000, 80);
}

void playStateChime(MissionState newState) {
  switch (newState) {
    case ST_ARMED:    playTone(1000, 100); break;
    case ST_ASCENT:   for (int f=500; f<2000; f+=200) playTone(f, 50); break;
    case ST_APOGEE:   playTone(2000, 200); break;
    case ST_DESCENT:  playTone(1000, 100); delay(50); playTone(800, 100); break;
    case ST_LANDED:   playTone(800, 200); delay(100); playTone(1200, 200); break;
    case ST_ABORT:    for (int i=0; i<3; i++) { playTone(500, 100); delay(120); } break;
    default: break;
  }
}

// ============ STATE TRANSITION ============

void transitionTo(MissionState newState, const char* reason = "") {
  if (newState == currentState) return;
  
  
  Serial.print(F("[STATE] "));
  Serial.print(STATE_NAMES[currentState]);
  Serial.print(F(" -> "));
  Serial.print(STATE_NAMES[newState]);
  if (strlen(reason) > 0) {
    Serial.print(F(" ("));
    Serial.print(reason);
    Serial.print(F(")"));
  }
  Serial.println();
  
  currentState = newState;
  stateStartMs = millis();
  
  if (currentState != ST_STANDBY && missionStartMs == 0) {
    missionStartMs = millis();
  }
  
  
  
  
  Serial1.print(F(","));
  
  
  playStateChime(newState);
  
  if (newState == ST_ARMED) {
    digitalWrite(LED_EXT_PIN, HIGH);
  } else if (newState == ST_STANDBY || newState == ST_LANDED) {
    digitalWrite(LED_EXT_PIN, LOW);
  }
}

// ============ SENSOR READ ============

bool readIMU(sensors_event_t &accel, sensors_event_t &gyro, sensors_event_t &temp) {
  return mpu.getEvent(&accel, &gyro, &temp);
}

float accelMagnitude(sensors_event_t &a) {
  return sqrt(a.acceleration.x * a.acceleration.x +
              a.acceleration.y * a.acceleration.y +
              a.acceleration.z * a.acceleration.z);
}

// ============ LCD UPDATE ============

void updateLCD(sensors_event_t &accel) {
  if (millis() - lastLCDupdateMs < 250) return;
  lastLCDupdateMs = millis();
  
  lcd.setCursor(0, 0);
  lcd.print(F("St: "));
  lcd.print(STATE_NAMES[currentState]);
  lcd.print(F("       "));
  
  lcd.setCursor(0, 1);
  unsigned long t = (currentState == ST_STANDBY) ? 0 : (millis() - missionStartMs) / 1000;
  lcd.print(F("T:"));
  lcd.print(t);
  lcd.print(F("s a:"));
  lcd.print(accelMagnitude(accel), 1);
  lcd.print(F("    "));
}

// ============ TELEMETRY SEND (BINARY) ============

void sendTelemetry(sensors_event_t &accel, sensors_event_t &gyro) {
  unsigned long now = millis();
  packet.t = (currentState == ST_STANDBY) ? 0 : (now - missionStartMs);
  packet.state = (uint8_t)currentState;
  
  packet.ax = accel.acceleration.x;
  packet.ay = accel.acceleration.y;
  packet.az = accel.acceleration.z;
  packet.gx = gyro.gyro.x;
  packet.gy = gyro.gyro.y;
  packet.gz = gyro.gyro.z;
  
  packet.aMag = accelMagnitude(accel);
  if (packet.aMag > maxAccelMag) maxAccelMag = packet.aMag;
  packet.maxA = maxAccelMag;
  

  Serial1.write((uint8_t*)&packet, sizeof(packet));
  packet.seq++;
}

// ============ HEARTBEAT LED ============

void heartbeatLED() {
  unsigned long now = millis();
  unsigned long period = 500;
  
  switch (currentState) {
    case ST_STANDBY:  period = 1000; break;
    case ST_ARMED:    period = 200;  break;
    case ST_ASCENT:   period = 100;  break;
    case ST_APOGEE:   period = 500;  break;
    case ST_DESCENT:  period = 300;  break;
    case ST_LANDED:   period = 2000; break;
    case ST_ABORT:    period = 100;  break;
  }
  
  if (now - lastBlinkMs > period) {
    lastBlinkMs = now;
    digitalWrite(LED_BUILTIN_PIN, !digitalRead(LED_BUILTIN_PIN));
  }
}

// ============ COMMAND HANDLER ============

void handleCommand(uint8_t buttons) {
  Serial.print(F("[CMD] Ricevuto comando: 0x"));
  Serial.println(buttons, HEX);
  
  if (buttons & 0x01) transitionTo(ST_ARMED, "CMD");
  if (buttons & 0x02) transitionTo(ST_ABORT, "CMD");
  if (buttons & 0x04) resetMission();
  if (buttons & 0x08) transitionTo(ST_ASCENT, "CMD");
  if (buttons & 0x10) tone(BUZZER_PIN, 300, 300);
  if (buttons & 0x20) tone(BUZZER_PIN, 2000, 300);
  if (buttons & 0x40) {
    for (int f = 500; f < 2000; f += 100) { tone(BUZZER_PIN, f, 50); delay(60); }
  }
}

// ============ MISSION RESET ============

void resetMission() {
  currentState = ST_STANDBY;
  missionStartMs = 0;
  maxAccelMag = 0;
  packet.seq = 0;
  lastTouchState = HIGH;
  digitalWrite(LED_EXT_PIN, LOW);
  digitalWrite(LED_BUILTIN_PIN, LOW);
  
  Serial1.println(F("R,RESET"));
  beepOK();
  lcd.clear();
  lcd.print(F("  MINISAT-1"));
  lcd.setCursor(0, 1);
  lcd.print(F("   RESET OK"));
}

// ============ STATE MACHINE UPDATE ============

void updateStateMachine(sensors_event_t &accel) {
  float aMag = accelMagnitude(accel);
  unsigned long now = millis();
  unsigned long stateElapsed = now - stateStartMs;
  
  bool currentTouch = digitalRead(TOUCH_PIN);
  
  switch (currentState) {
    case ST_STANDBY: 
      if (lastTouchState == HIGH && currentTouch == LOW) transitionTo(ST_ARMED, "Touch");
      break;
      
    case ST_ARMED:
      if (lastTouchState == LOW && currentTouch == HIGH) transitionTo(ST_ASCENT, "Fire");
      break;
      
    case ST_ASCENT:
      if (aMag < 2.0 && stateElapsed > 2000) transitionTo(ST_APOGEE, "Apogee");
      break;
      
    case ST_APOGEE:
      if (stateElapsed > 2000) transitionTo(ST_DESCENT, "Chute");
      break;
      
    case ST_DESCENT:
      
      if (abs(aMag - 9.81) < 1.5 && stateElapsed > 3000) transitionTo(ST_LANDED, "Ground");
      break;
      
    case ST_LANDED:
      
      {
        static unsigned long lastBeaconMs = 0;
        if (lastTouchState == LOW && currentTouch == HIGH) transitionTo(ST_STANDBY, "Ready");
        if (now - lastBeaconMs > 2000) {
          lastBeaconMs = now;
          tone(BUZZER_PIN, 2500, 500);
          
        }
      }
      break;
      
    case ST_ABORT:
      if (stateElapsed > 5000) resetMission();
      break;
  }
  
  lastTouchState = currentTouch;
}

// ============ SETUP ============

void setup() {
  
  Serial.begin(115200);
  Serial1.begin(115200); // Communicate with ESP32
  delay(1000);
  
  Serial.println(F("================================="));
  Serial.println(F(" MINISAT-1 OBC v5 (BINARY) LIVE"));
  Serial.println(F("================================="));
  pinMode(LED_BUILTIN_PIN, OUTPUT);
  pinMode(LED_EXT_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(TOUCH_PIN, INPUT_PULLUP);
  
  lcd.init();
  lcd.backlight();
  lcd.print(F("  MINISAT-1"));
  
  Wire.begin();
  if (mpu.begin()) {
    mpu.setAccelerometerRange(MPU6050_RANGE_4_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
  } else {
    lcd.setCursor(0, 1);
    lcd.print(F("  NO IMU FOUND"));
    while(1);
  }
  
  delay(1000);
  beepOK();
}

// ============ LOOP ============

void loop() {
  sensors_event_t accel, gyro, temp;
  if (!readIMU(accel, gyro, temp)) {
    accel.acceleration.x = 0; accel.acceleration.y = 0; accel.acceleration.z = 9.81;
    gyro.gyro.x = 0; gyro.gyro.y = 0; gyro.gyro.z = 0;
  }
  
  updateStateMachine(accel);
  heartbeatLED();
  updateLCD(accel);
  
  if (millis() - lastTelemMs > 100) { 
    lastTelemMs = millis();
    sendTelemetry(accel, gyro);
  }
  

  if (Serial1.available() >= 2) {
    if (Serial1.read() == 0xBB) {
      uint8_t btn = Serial1.read();
      handleCommand(btn);
    }
  }
  
  delay(10);
}
