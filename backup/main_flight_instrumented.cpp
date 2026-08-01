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
// Repinned for the ESP32-S3-MINI-1-N8 on payload_v1: STATUS_LED1 (D7, red) and
// STATUS_LED2 (D8, green). The old 33/32 were ESP32-only -- GPIO32 is bonded to
// the module's internal SPI flash. There is no third LED on this board.
const int ledRed = 15;
//const int ledYellow = 13;
const int ledGreen= 14;

//Timer
unsigned long startTime = 0;
bool timerRunning = false;
const float TIME_THRESHOLD = 2500; 

//Vars
bool armed;
bool release;
float accel_z;
const float ACCEL_THRESHOLD = 0.3;

//A deliberately loose sanity net: 3.0 m/s^2 is 0.3 g. The sensor reports in
//m/s^2, not g, so ACCEL_THRESHOLD is 0.03 g -- very tight for a hand drop with
//any tumble. If a drop lights the NEAR state but never FALL, the threshold is
//the problem, not the detection logic.
const float NEAR_THRESHOLD = 3.0;

//LED status codes. These are the only debug channel once Wire.begin() takes
//GPIO19 (USB D-) away from USB. Status only ever moves forward, so whatever the
//board reached during a drop is still on the LEDs after it lands.
//  red slow blink            loop alive, armed, nothing detected
//  red fast blink            loop alive but NOT armed (snag wire reads 0)
//  red solid + green slow    near free fall seen, never crossed ACCEL_THRESHOLD
//  green fast blink          free fall detected, release timer running
//  green solid               released, servo commanded
//  red solid, never blinking loop() is not running
//  red/green alternating     accelerometer never answered on I2C
enum Status { ST_ARMED = 0, ST_NEAR, ST_FALL, ST_RELEASED };
Status status = ST_ARMED;

//---- Boot checkpoint tracer --------------------------------------------------
//A wedged setup() and a wedged loop() both just leave the LEDs frozen, so solid
//red says nothing about where execution stopped. A hardware-timer ISR blinks the
//last checkpoint reached, on repeat, which keeps reporting even while the main
//thread is stuck inside a driver call that never returns.
//  1  LEDs configured
//  2  servo attached
//  3  snag wire configured
//  4  Wire.begin(19,18) returned
//  5  dso32.begin_I2C() returned true
//  6  first dso32.getEvent() returned -- the whole path is healthy
//The count is the last step that COMPLETED, so the hang is in the one after it.
volatile int bootStage = 0;
hw_timer_t *traceTimer = nullptr;
unsigned long traceStopAt = 0;

//Prototype Functions
void startTrace();
void stopTrace();
void updateLeds();
void flash(int pin, int del);
void ccw(Servo& a, int target);
void cw(Servo& a, int target);
void neutral(Servo& s, int neutral_pos);
void startTimer();

void setup(){
    //Begin Serial for debugging
    Serial.begin(115200);
    //Bounded wait: on USB CDC, !Serial stays true until a host opens the port,
    //so an unbounded wait never returns when flying untethered.
    unsigned long serialWait = millis();
    //while (!Serial && millis() - serialWait < 2000)
    //    delay(10);

#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
    //Serial output only survives until Wire.begin() below -- SDA is GPIO19,
    //which is the S3's USB D- pad, so starting I2C tears down USB CDC. Once a
    //host has been seen, HWCDC defaults to a 100ms TX timeout, which would make
    //every later print block that long with the queue full. Verified against
    //HWCDC.cpp. Zero makes writes drop instead of stall, so a print can never
    //skew the release timing.
    Serial.setTxTimeoutMs(0);
#endif
    Serial.println();
    Serial.println("=== payload_v1 boot ===");

    //Debug LEDs -- brought up before I2C on purpose. USB CDC is dead from
    //Wire.begin() onward, so the LEDs are the only status channel after it.
    pinMode(ledRed, OUTPUT);
    pinMode(ledGreen, OUTPUT);
    digitalWrite(ledRed, HIGH);
    digitalWrite(ledGreen, LOW);

    //Green has never actually been seen lit, so prove the LED and GPIO14 work
    //before trusting them to report anything. This also doubles as a reset
    //detector: if this sequence replays mid-test, the board rebooted (a landing
    //impact browning out the battery would look exactly like "never released").
    for (int i = 0; i < 3; i++) {
        digitalWrite(ledGreen, HIGH);
        delay(120);
        digitalWrite(ledGreen, LOW);
        delay(120);
    }

    //From here on the tracer owns the red LED and reports how far we got.
    startTrace();
    bootStage = 1;

    //Servo
    s1.setPeriodHertz(50);
    s1.attach(P1, SERVO_MIN_US, SERVO_MAX_US);
    s1.write(90);
    bootStage = 2;

    //Snag wire
    pinMode(RELEASE, INPUT_PULLUP);
    bootStage = 3;

    //Accel
    //Begin over i2c on the ESP32_SDA/ESP32_SCL nets. NOTE: SDA is GPIO19, which
    //is also the S3's USB D- line, so USB/serial drops once this runs. Hold BOOT
    //and tap RESET to get back into the bootloader for reflashing.
    Wire.begin(19,18);
    bootStage = 4;

    if (!dso32.begin_I2C()) {
        //USB CDC is already gone at this point, so report on the LEDs instead:
        //fast alternating red/green means the accelerometer never answered.
        //Hand the red LED back from the tracer first, or the two will fight.
        stopTrace();
        while (1) {
            digitalWrite(ledRed, HIGH);
            digitalWrite(ledGreen, LOW);
            delay(100);
            digitalWrite(ledRed, LOW);
            digitalWrite(ledGreen, HIGH);
            delay(100);
        }
    }
    bootStage = 5;

    //Set ranges
    dso32.setAccelRange(LSM6DSO32_ACCEL_RANGE_8_G);
    dso32.setGyroRange(LSM6DS_GYRO_RANGE_250_DPS);
    dso32.setAccelDataRate(LSM6DS_RATE_12_5_HZ);
    dso32.setGyroDataRate(LSM6DS_RATE_12_5_HZ);

    //Debug LEDs are already configured above, before Wire.begin().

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

    //Surviving a full I2C read means every risky call returned. Hold the
    //all-clear code long enough to read, then give the LEDs to the flight status.
    if (bootStage < 6) {
        bootStage = 6;
        traceStopAt = millis() + 6000;
    }
    if (traceTimer && millis() > traceStopAt) {
        stopTrace();
    }


    //Get data armed
    armed = digitalRead(RELEASE);

    //Loose sanity net -- did the board get anywhere near free fall at all?
    if (status < ST_NEAR && abs(accel_z) < NEAR_THRESHOLD) {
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

    //Drive the LEDs from the latched status. Kept free of delay() so a status
    //update can never shift the release timing. Skipped while the tracer still
    //owns the red LED.
    if (!traceTimer) {
        updateLeds();
    }

    if (abs(accel_z) < ACCEL_THRESHOLD){
        Serial.println("Free Fall Detected");
    }

    Serial.print("Accel: ");
    Serial.println(accel_z);
}

//Raw register writes only -- digitalWrite() can reach into flash, which is not
//safe from an ISR. Both LEDs are below GPIO32, so one W1TS/W1TC register covers
//them.
void IRAM_ATTR traceIsr() {
    static uint32_t t = 0;
    uint32_t n = bootStage < 1 ? 1UL : (uint32_t)bootStage;
    uint32_t blinkTicks = n * 40UL;         //40 ticks = 400ms per blink
    uint32_t cycle = blinkTicks + 160UL;    //1.6s gap so the count stays countable
    if (t < blinkTicks && (t % 40UL) < 20UL) {
        REG_WRITE(GPIO_OUT_W1TS_REG, 1UL << ledRed);
    } else {
        REG_WRITE(GPIO_OUT_W1TC_REG, 1UL << ledRed);
    }
    if (++t >= cycle) {
        t = 0;
    }
}

void startTrace() {
    traceTimer = timerBegin(0, 80, true);       //80MHz/80 = 1MHz tick
    timerAttachInterrupt(traceTimer, &traceIsr, true);
    timerAlarmWrite(traceTimer, 10000, true);   //fire every 10ms
    timerAlarmEnable(traceTimer);
}

void stopTrace() {
    if (traceTimer) {
        timerAlarmDisable(traceTimer);
        timerDetachInterrupt(traceTimer);
        timerEnd(traceTimer);
        traceTimer = nullptr;
    }
}

//Non-blocking LED status. Dividing millis() by the half-period and taking the
//low bit gives a square wave with no state to keep and no delay() to block on.
void updateLeds(){
    unsigned long now = millis();
    switch (status) {
        case ST_ARMED:
            //Fast red means the snag wire reads 0, so nothing can ever trigger.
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
