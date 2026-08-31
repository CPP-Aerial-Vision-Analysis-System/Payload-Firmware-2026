#include <Wire.h>
#include <Adafruit_LSM6DSO32.h>

// Servo
static const int servoPin = 8;
static const int SERVO_MIN_US = 500;
static const int SERVO_MAX_US = 2400;

// Snag Wire
static const int RELEASE = 5; // ZERO == NOT RELEASED

// Accel Init
Adafruit_LSM6DSO32 dso32;

// LED GPIO
const int ledRed = 11;
const int ledGreen = 10;

// Timer
unsigned long startTime = 0;
bool timerRunning = false;
const float TIME_THRESHOLD = 2000; // delay in milli seconds 

// States
bool armed, release;
float accel_z;
const float ACCEL_THRESHOLD = 0.3;

// LED Flash
void flash(int pin, int del) {
  for(int i = 0; i < 5; i++)
  {
    digitalWrite(pin, HIGH);
    delay(del);
    digitalWrite(pin, LOW);
    delay(del);
  }
}

// Move Servo
void writeServo(int angle)
{
  angle = constrain(angle, 0, 180);

  int pulseWidth = map(angle, 0, 180, 500, 2500);

  // 16-bit resolution
  uint32_t duty = (pulseWidth * 4095UL) / 20000UL;

  ledcWrite(servoPin, duty);
}

// Create Timer
void startTimer() {
  startTime = millis();
  timerRunning = true;
}

void setup() {
  Serial.begin(115200);

  // Servo Pin Setup
  ledcAttach(servoPin, 50, 12);
  writeServo(100);

  // Snag Wire Pin Setup
  pinMode(RELEASE, INPUT_PULLUP);

  // Accel I2C Setup
  Wire.begin(15, 14);

  if (!dso32.begin_I2C())
  {
    while (1) 
    {
      delay(10);
    }
  }

  // Accel Parameters
  dso32.setAccelRange(LSM6DSO32_ACCEL_RANGE_8_G);
  dso32.setGyroRange(LSM6DS_GYRO_RANGE_250_DPS);
  dso32.setAccelDataRate(LSM6DS_RATE_12_5_HZ);
  dso32.setGyroDataRate(LSM6DS_RATE_12_5_HZ);

  // Debug LEDs
  pinMode(ledRed, OUTPUT);
  pinMode(ledGreen, OUTPUT);
  digitalWrite(ledRed, HIGH);
  digitalWrite(ledGreen, LOW);

  // Armed?
  armed = digitalRead(RELEASE);
  release = false;
}

void loop() {
  // Collect Accel events
  sensors_event_t gyro;
  sensors_event_t temp;
  sensors_event_t accel;
  
  // Get data Accel
  dso32.getEvent(&accel, &gyro, &temp);
  accel_z = accel.acceleration.z;

  armed = digitalRead(RELEASE);

  if(armed && abs(accel_z) < ACCEL_THRESHOLD && !release)
  {
    Serial.println("Free Fall Detected | Timer started");
    release = true;
    startTimer();
  }

  if(timerRunning && millis() - startTime >= TIME_THRESHOLD && release)
  {
    timerRunning = false;
    digitalWrite(ledRed, LOW);
    digitalWrite(ledGreen, HIGH);
    Serial.println("Parachute Released");
    writeServo(140);
  }
  else if (timerRunning && release)
  {
    digitalWrite(ledRed, HIGH);  // LED on
    delay(200);

    digitalWrite(ledRed, LOW);   // LED off
    delay(200);
  }

  Serial.print("Accel: ");
  Serial.println(accel_z);
}