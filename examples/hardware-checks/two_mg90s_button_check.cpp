#include <Arduino.h>
#include <ESP32Servo.h>

Servo servoA;
Servo servoB;

static const int SERVO_A_PIN = 13;
static const int SERVO_B_PIN = 12;
static const int BUTTON_PIN = 35;

static const int SERVO_MIN_US = 500;
static const int SERVO_MAX_US = 2500;

static const int CLOSED_POSITION = 0;
static const int OPEN_POSITION = 80;
static const int CLOSED_PULSE_US = 500;
static const int OPEN_PULSE_US = 1400;

static const uint32_t DEBOUNCE_MS = 25;

bool lastButtonReading = HIGH;
bool debouncedButtonState = HIGH;
unsigned long lastDebounceTime = 0;
int currentPosition = CLOSED_POSITION;
bool isOpen = false;

int positionToPulseUs(int position);
void writePairPosition(int position);
void sweepPairTo(int targetPosition);

void setup() {
  Serial.begin(115200);

#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
  Serial.setTxTimeoutMs(0);
#endif

  pinMode(BUTTON_PIN, INPUT_PULLUP);

  servoA.setPeriodHertz(50);
  servoB.setPeriodHertz(50);
  servoA.attach(SERVO_A_PIN, SERVO_MIN_US, SERVO_MAX_US);
  servoB.attach(SERVO_B_PIN, SERVO_MIN_US, SERVO_MAX_US);

  writePairPosition(CLOSED_POSITION);
  Serial.println("Ready: button released -> position 0, button pressed -> position 80");
}

void loop() {
  bool reading = digitalRead(BUTTON_PIN);

  if (reading != lastButtonReading) {
    lastDebounceTime = millis();
    lastButtonReading = reading;
  }

  if (millis() - lastDebounceTime >= DEBOUNCE_MS && reading != debouncedButtonState) {
    debouncedButtonState = reading;

    if (debouncedButtonState == LOW) {
      isOpen = !isOpen;
      if (isOpen) {
        Serial.println("Button pressed: opening to position 80");
        sweepPairTo(OPEN_POSITION);
      } else {
        Serial.println("Button pressed: closing to position 0");
        sweepPairTo(CLOSED_POSITION);
      }
    }
  }
}

int positionToPulseUs(int position) {
  position = constrain(position, CLOSED_POSITION, OPEN_POSITION);
  return map(position, CLOSED_POSITION, OPEN_POSITION, CLOSED_PULSE_US, OPEN_PULSE_US);
}

void writePairPosition(int position) {
  int pulseUs = positionToPulseUs(position);
  servoA.writeMicroseconds(pulseUs);
  servoB.writeMicroseconds(pulseUs);
  currentPosition = position;
}

void sweepPairTo(int targetPosition) {
  targetPosition = constrain(targetPosition, CLOSED_POSITION, OPEN_POSITION);

  int step = targetPosition >= currentPosition ? 1 : -1;
  while (currentPosition != targetPosition) {
    writePairPosition(currentPosition + step);
    delay(10);
  }
}
