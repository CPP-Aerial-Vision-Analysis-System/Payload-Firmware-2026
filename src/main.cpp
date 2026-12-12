#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_LSM6DSO32.h>
#include <math.h>

// Active PlatformIO payload flight firmware.
// Board: ESP32-S3-MINI-1 using the ESP32-S3 DevKitM PlatformIO profile.

static const int SERVO_PIN = 8;
static const int SERVO_CHANNEL = 0;
static const int SERVO_FREQ_HZ = 50;
static const int SERVO_RES_BITS = 12;
static const int SERVO_MIN_US = 500;
static const int SERVO_MAX_US = 2500;
static const int SERVO_ARMED_ANGLE = 100;
static const int SERVO_RELEASE_ANGLE = 140;
static const uint32_t SERVO_PERIOD_US = 20000;

static const int RELEASE_PIN = 4; // LOW means not released / not armed.
static const int RELEASE_PIN_2 = 5; 
static const int I2C_SDA_PIN = 15;
static const int I2C_SCL_PIN = 14;

static const int LED_RED_PIN = 11;
static const int LED_GREEN_PIN = 10;

static const uint32_t RELEASE_DELAY_MS = 400; // Delay before releasing the parachute after free fall is detected (in milliseconds).
static const float FREE_FALL_THRESHOLD = 0.3F;

Adafruit_LSM6DSO32 imu;

unsigned long releaseTimerStart = 0;
bool releaseTimerRunning = false;
bool releaseTriggered = false;
bool releaseFirst = true;

void configureStatusLeds();
void configureServo();
void configureImu();
void startReleaseTimer();
void writeServoAngle(int angle);
void showImuFault();
void updateTimerLed();

void setup() {
  Serial.begin(115200);

#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);
#endif

  configureStatusLeds();
  configureServo();

  pinMode(RELEASE_PIN, INPUT_PULLUP);
  pinMode(RELEASE_PIN_2, INPUT_PULLUP);

  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  configureImu();
}

void loop() {
  sensors_event_t accel;
  sensors_event_t gyro;
  sensors_event_t temp;

  //imu.getEvent(&accel, &gyro, &temp);
  //float gyroX = gyro.gyro.x;
  //float gyroY = gyro.gyro.y;
  //float gyroZ = gyro.gyro.z;
  
  //float accelX = accel.acceleration.x;
  //float accelY = accel.acceleration.y;
  //float accelZ = accel.acceleration.z;

  bool armed = (digitalRead(RELEASE_PIN) && digitalRead(RELEASE_PIN_2))== HIGH;

  if (armed && releaseFirst){
    while(armed){
      armed = (digitalRead(RELEASE_PIN) && digitalRead(RELEASE_PIN_2))== HIGH;
      delay(1000);
    }
    releaseFirst = false;
  } else if (!armed && releaseFirst){
    releaseFirst = false; 
  }

  if (armed && !releaseTriggered && !releaseFirst){ //&& (fabsf(accelZ) < FREE_FALL_THRESHOLD) ) {
    //Serial.println("Free Fall Detected | Timer started");
    releaseTriggered = true;
    startReleaseTimer();
    Serial.println("Free Fall Detected | Timer started");
    Serial.println(millis());
  }

  if (releaseTimerRunning && millis() - releaseTimerStart >= RELEASE_DELAY_MS) {
    releaseTimerRunning = false;
    digitalWrite(LED_RED_PIN, LOW);
    digitalWrite(LED_GREEN_PIN, HIGH);
    writeServoAngle(SERVO_RELEASE_ANGLE);
    Serial.println("Parachute Released");
    Serial.println(millis());
  } else if (releaseTimerRunning) {
    updateTimerLed();
  }

  //Serial.print("Accel: ");
  //Serial.println(accelX);
  //Serial.println(accelY);
  //Serial.println(accelZ);
  //Serial.print("Gyro X: ");
  //Serial.println(gyroX);
  //Serial.print("Gyro Y: ");
  //Serial.println(gyroY);
  //Serial.print("Gyro Z: ");
  //Serial.println(gyroZ);
}

void configureStatusLeds() {
  pinMode(LED_RED_PIN, OUTPUT);
  pinMode(LED_GREEN_PIN, OUTPUT);
  digitalWrite(LED_RED_PIN, HIGH);
  digitalWrite(LED_GREEN_PIN, LOW);
}

void configureServo() {
  ledcSetup(SERVO_CHANNEL, SERVO_FREQ_HZ, SERVO_RES_BITS);
  ledcAttachPin(SERVO_PIN, SERVO_CHANNEL);
  writeServoAngle(SERVO_ARMED_ANGLE);
}


void configureImu() {
  if (!imu.begin_I2C()) {
    showImuFault();
  }

  //imu.setAccelRange(LSM6DSO32_ACCEL_RANGE_8_G);
  //imu.setGyroRange(LSM6DS_GYRO_RANGE_250_DPS);
  //imu.setAccelDataRate(LSM6DS_RATE_12_5_HZ);
  //imu.setGyroDataRate(LSM6DS_RATE_12_5_HZ);
}


void startReleaseTimer() {
  releaseTimerStart = millis();
  releaseTimerRunning = true;
}

void writeServoAngle(int angle) {
  angle = constrain(angle, 0, 180);

  uint32_t pulseWidth = map(angle, 0, 180, SERVO_MIN_US, SERVO_MAX_US);
  uint32_t dutyMax = (1UL << SERVO_RES_BITS) - 1UL;
  uint32_t duty = (pulseWidth * (dutyMax + 1UL)) / SERVO_PERIOD_US;
  if (duty > dutyMax) {
    duty = dutyMax;
  }

  ledcWrite(SERVO_CHANNEL, duty);
}


void showImuFault() {
  while (true) {
    digitalWrite(LED_RED_PIN, HIGH);
    digitalWrite(LED_GREEN_PIN, LOW);
    delay(100);
    digitalWrite(LED_RED_PIN, LOW);
    digitalWrite(LED_GREEN_PIN, HIGH);
    delay(100);
  }
}
  

void updateTimerLed() {
  bool ledOn = ((millis() / 200UL) & 1UL) != 0;
  digitalWrite(LED_RED_PIN, ledOn ? HIGH : LOW);
  digitalWrite(LED_GREEN_PIN, LOW);
}
