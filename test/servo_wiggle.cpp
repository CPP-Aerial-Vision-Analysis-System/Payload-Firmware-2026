//servo_wiggle.cpp
#include <Arduino.h>


//Servo Pin
static const int P1 = 8;
//LEDC channel, NOT the pin. The S3 only has channels 0-7, and on Arduino core
//2.x ledcWrite() takes the channel -- passing a pin number there is a silent
//no-output.
static const int SERVO_CH = 0;
//Servo Hz
static const int SERVO_FREQ = 50;
//12-bit -> 4096 duty counts across the 20 ms frame
static const int SERVO_RES_BITS = 12;
static const int SERVO_MIN_US = 500;
static const int SERVO_MAX_US = 2500;
static const uint32_t SERVO_PERIOD_US = 20000;

//Same range main.cpp uses: 90 is the armed/neutral hold, 150 is the release throw
static const int NEUTRAL_POS = 90;
static const int RELEASE_POS = 150;

//Pause at each end so you can see where it actually lands
static const int HOLD_MS = 500;

//LEDC has no position readback, so track the last commanded angle ourselves.
//This is what the sweep helpers used to get from Servo::read().
static int servoPos = NEUTRAL_POS;

void writeServo(int angle);
void ccw(int target);
void cw(int target);

void setup() {
    Serial.begin(115200);
    //Native USB CDC: without this, every print blocks the loop for 100 ms once
    //the host disconnects, which stretches the wiggle out of shape
    Serial.setTxTimeoutMs(0);

    ledcSetup(SERVO_CH, SERVO_FREQ, SERVO_RES_BITS);
    ledcAttachPin(P1, SERVO_CH);
    writeServo(NEUTRAL_POS);
    delay(HOLD_MS);
}

void loop() {
    Serial.println("-> 150");
    cw(RELEASE_POS);
    delay(HOLD_MS);

    Serial.println("-> 90");
    ccw(NEUTRAL_POS);
    delay(HOLD_MS);
}

// Angle -> pulse width -> duty count. Deriving the full scale from
// SERVO_RES_BITS keeps this correct if the resolution ever changes.
void writeServo(int angle) {
  angle = constrain(angle, 0, 180);
  uint32_t pulseWidth = map(angle, 0, 180, SERVO_MIN_US, SERVO_MAX_US);
  uint32_t duty = (pulseWidth * (1UL << SERVO_RES_BITS)) / SERVO_PERIOD_US;
  ledcWrite(SERVO_CH, duty);
  servoPos = angle;
}

// Moves clockwise to absolute target (target > current)
void cw(int target) {
  int pos = servoPos;
  for (int i = pos; i <= target; i++) {
    writeServo(i);
    delay(1);
  }
}

// Moves counterclockwise to absolute target (target < current)
void ccw(int target) {
  int pos = servoPos;
  for (int i = pos; i >= target; i--) {
    writeServo(i);
    delay(1);
  }
}
