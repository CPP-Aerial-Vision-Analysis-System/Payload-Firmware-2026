#include <Arduino.h>
#include <ESP32Servo.h>
#include <Wire.h>
#include <Adafruit_LSM6DSO32.h>
#include <math.h>

//Servo Init
Servo s1;
//Servo Pin
static const int P1 = 12;
//Servo Hz
static const int SERVO_MIN_US = 500;
static const int SERVO_MAX_US = 2400;

//Snag Wire
static const int RELEASE = 5; //ZERO == NOT RELEASED

//Accel Init
Adafruit_LSM6DSO32 dso32;

// LED GPIO
const int ledRed = 11;
//const int ledYellow = 13;
const int ledGreen= 10;

//Timer
unsigned long startTime = 0;
bool timerRunning = false;
const float TIME_THRESHOLD = 2500;

//Vars
bool armed;
bool release;
float accel_z;
const float ACCEL_THRESHOLD = 0.3;
const float NEAR_THRESHOLD = 3.0;

//LED status codes. Status only moves forward, so whatever the board reached
//during a drop is still showing after it lands.
//  red slow blink            armed, nothing detected
//  red fast blink            not armed (snag wire reads 0)
//  red solid + green slow    near free fall, never crossed ACCEL_THRESHOLD
//  green fast blink          free fall detected, timer running
//  green solid               released
//  red/green alternating     accel never answered on I2C
enum Status { ST_ARMED = 0, ST_NEAR, ST_FALL, ST_RELEASED };
Status status = ST_ARMED;

//Prototype Functions
void updateLeds();
void flash(int pin, int del);
void ccw(Servo& a, int target);
void cw(Servo& a, int target);
void neutral(Servo& s, int neutral_pos);
void startTimer();

void setup(){
    //Begin Serial for debugging
    Serial.begin(115200);
    //while (!Serial)
        //delay(10);

    //Servo
    s1.setPeriodHertz(50);
    s1.attach(P1, SERVO_MIN_US, SERVO_MAX_US);
    s1.write(90);

    //Snag wire
    pinMode(RELEASE, INPUT_PULLUP);

    //Debug LEDs -- before I2C so the failure blink below can use them
    pinMode(ledRed, OUTPUT);
    pinMode(ledGreen, OUTPUT);
    digitalWrite(ledRed, HIGH);
    digitalWrite(ledGreen, LOW);

    //Accel
    //Begin over i2c
    Wire.begin(15,14);

    if (!dso32.begin_I2C()) {
        while (1) {
            digitalWrite(ledRed, HIGH);
            digitalWrite(ledGreen, LOW);
            delay(100);
            digitalWrite(ledRed, LOW);
            digitalWrite(ledGreen, HIGH);
            delay(100);
        }
    }
    //Set ranges
    dso32.setAccelRange(LSM6DSO32_ACCEL_RANGE_8_G);
    dso32.setGyroRange(LSM6DS_GYRO_RANGE_250_DPS);
    dso32.setAccelDataRate(LSM6DS_RATE_12_5_HZ);
    dso32.setGyroDataRate(LSM6DS_RATE_12_5_HZ);

    //Armed?
    armed = digitalRead(RELEASE);
    release = false;
}

void loop(){
    //Collect Accel events
    sensors_event_t gyro;
    sensors_event_t temp;
    sensors_event_t accel;
    //Get data Accel
    dso32.getEvent(&accel, &gyro, &temp);
    accel_z = accel.acceleration.z;

    //Get data armed
    armed = digitalRead(RELEASE);

    //Loose net -- did it get anywhere near free fall at all?
    if (status < ST_NEAR && abs(accel_z) < NEAR_THRESHOLD){
        status = ST_NEAR;
    }

    //Detect free fall and start timer
    if (armed && abs(accel_z) < ACCEL_THRESHOLD && !release){
        Serial.println("Timer started");
        release = true;
        startTimer();
        status = ST_FALL;
    }
    //Timer delay
    if (timerRunning && millis() - startTime >= TIME_THRESHOLD && release) {
        timerRunning = false;
        status = ST_RELEASED;
        Serial.println("Parachute Released");
        cw(s1, 150);
    }

    updateLeds();

    if (abs(accel_z) < ACCEL_THRESHOLD){
        Serial.println("Free Fall Detected");
    }

    Serial.print("Accel: ");
    Serial.println(accel_z);
}

//Non-blocking LED status. millis() over the half-period, low bit, gives a
//square wave with no state to keep and no delay() to block the release timing.
void updateLeds(){
    unsigned long now = millis();
    switch (status) {
        case ST_ARMED:
            digitalWrite(ledRed, (now / (armed ? 400UL : 120UL)) & 1UL);
            digitalWrite(ledGreen, LOW);
            break;
        case ST_NEAR:
            digitalWrite(ledRed, HIGH);
            digitalWrite(ledGreen, (now / 400UL) & 1UL);
            break;
        case ST_FALL:
            digitalWrite(ledRed, LOW);
            digitalWrite(ledGreen, (now / 120UL) & 1UL);
            break;
        case ST_RELEASED:
            digitalWrite(ledRed, LOW);
            digitalWrite(ledGreen, HIGH);
            break;
    }
}

//Flashes LED with del seconds inbetween
void flash(int pin, int del){
  for (int i =0; i<5; i++){
    digitalWrite(pin, HIGH);
    delay(del);
    digitalWrite(pin, LOW);
    delay(del);
  }
}

// Moves clockwise to absolute target (target > current)
void cw(Servo& a, int target) {
  int pos = a.read();
  for (int i = pos; i <= target; i++) {
    a.write(i);
    delay(1);
  }
}

// Moves counterclockwise to absolute target (target < current)
void ccw(Servo& a, int target) {
  int pos = a.read();
  for (int i = pos; i >= target; i--) {
    a.write(i);
    delay(1);
  }
}

// Holds / returns to neutral position
void neutral(Servo& s, int neutral_pos) {
  int pos = s.read();
  if (pos < neutral_pos) {
    for (int i = pos; i <= neutral_pos; i++) {
      s.write(i);
      delay(10);
    }
  } else if (pos > neutral_pos) {
    for (int i = pos; i >= neutral_pos; i--) {
      s.write(i);
      delay(10);
    }
  }
}

void startTimer() {
    startTime = millis();
    timerRunning = true;
}
