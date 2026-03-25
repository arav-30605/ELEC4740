#include "Particle.h"
#include "dct.h"

SYSTEM_THREAD(ENABLED);
SYSTEM_MODE(MANUAL);

// -------------------- Pin Definitions --------------------
const int BUTTON_INT_PIN = D6;   // Help button (interrupt)
const int LED1_R = D1;           // Help LED (near button) – red
const int LED1_G = D2;           // Help LED – green
const int LED2_R = D3;           // Movement indicator – red
const int LED2_G = D4;           // Movement indicator – green
const int PIR_PIN = D8;          // Motion sensor (digital)
const int OP_PIN = A1;           // LDR op‑amp output (analog)
const int POT_PIN = A0;          // Potentiometer (analog)
const int WHITE_LED_PIN = A3;    // Bedside white LED (PWM)

// -------------------- Button Debounce --------------------
volatile bool buttonFlag = false;
unsigned long lastDebounceTime = 0;
const unsigned long debounceDelay = 200; // ms
bool helpActive = false;                 // Call for help state

// -------------------- Lux Filter -------------------------
const int N = 10;
float luxBuffer[N] = {0};
int luxIndex = 0;
bool luxFilled = false;

// -------------------- Motion / LED2 ----------------------
unsigned long lastMovementTime = 0;
const unsigned long noMovementTimeout = 5000; // 5 s
bool led2Red = false;                         // true=flash red, false=flash green

Timer blinkLED1Timer(500, []() {
    // Help LED near button
    // If helpActive: flash red, else flash green
    if (helpActive) {
        digitalWrite(LED1_G, HIGH);                        // off
        digitalWrite(LED1_R, !digitalRead(LED1_R));        // toggle red
    } else {
        digitalWrite(LED1_R, HIGH);                        // off
        digitalWrite(LED1_G, !digitalRead(LED1_G));        // toggle green
    }
});

Timer blinkLED2Timer(500, []() {
    // Movement indicator LED2
    if (led2Red) {
        digitalWrite(LED2_G, HIGH);
        digitalWrite(LED2_R, !digitalRead(LED2_R));
    } else {
        digitalWrite(LED2_R, HIGH);
        digitalWrite(LED2_G, !digitalRead(LED2_G));
    }
});

// -------------------- Prototypes -------------------------
float luxFromADC(float x);
float filteredLux(float newLux);
void buttonISR();

// ========================================================
// SETUP
// ========================================================
void setup() {
    Serial.begin(9600);

    pinMode(OP_PIN, INPUT);
    pinMode(POT_PIN, INPUT);
    pinMode(PIR_PIN, INPUT);

    pinMode(BUTTON_INT_PIN, INPUT_PULLDOWN);  // adjust if needed
    attachInterrupt(BUTTON_INT_PIN, buttonISR, RISING);

    pinMode(LED1_R, OUTPUT);
    pinMode(LED1_G, OUTPUT);
    pinMode(LED2_R, OUTPUT);
    pinMode(LED2_G, OUTPUT);
    pinMode(WHITE_LED_PIN, OUTPUT);

    // All indicator LEDs off (active LOW)
    digitalWrite(LED1_R, HIGH);
    digitalWrite(LED1_G, HIGH);
    digitalWrite(LED2_R, HIGH);
    digitalWrite(LED2_G, HIGH);

    Serial.println("SN1 Part 1 starting...");
}

// ========================================================
// LOOP
// ========================================================
void loop() {
    // 1. Handle button state (debounced, edge from ISR)
    if (buttonFlag) {
        buttonFlag = false;
        helpActive = !helpActive;  // toggle call for help

        if (helpActive) {
            Serial.println("Help call ACTIVATED");
        } else {
            Serial.println("Help call CLEARED");
        }

        // Turn on flashing for help LED (LED1)
        if (!blinkLED1Timer.isActive()) {
            blinkLED1Timer.start();
        }
    }

    // 2. Read Lux (analog light sensor)
    float adc = analogRead(OP_PIN);           // 0–4095
    float luxRaw = luxFromADC(adc);           // your calibration
    float lux = filteredLux(luxRaw);          // moving average

    Serial.print("ADC: ");
    Serial.print(adc);
    Serial.print("  Lux: ");
    Serial.println(lux);

    // 3. Movement detection + LED2 flashing for 5 s
    int motion = digitalRead(PIR_PIN);
    if (motion == HIGH) {
        lastMovementTime = millis();

        // LED2 should flash for 5 s:
        // red if helpActive, green otherwise (spec) [file:2]
        led2Red = helpActive;

        if (!blinkLED2Timer.isActive()) {
            blinkLED2Timer.start();
        }
    } else if ((millis() - lastMovementTime) > noMovementTimeout) {
        // No movement for >5 s: LED2 off
        blinkLED2Timer.stop();
        digitalWrite(LED2_R, HIGH);
        digitalWrite(LED2_G, HIGH);
    }

    // 4. White LED intensity from potentiometer (Part 1 only) [file:2]
    int potValue = analogRead(POT_PIN);          // 0–4095
    int pwm = map(potValue, 0, 4095, 0, 255);    // Photon PWM range
    analogWrite(WHITE_LED_PIN, pwm);

    delay(10); // small delay to reduce spam
}

// ========================================================
// Functions
// ========================================================

// Example LUX calibration function – replace with your fitted curve
float luxFromADC(float x) {
    // Your existing exponential fit; keep it if it matches your lab data.
    float a = 161900.0;
    float b = 0.0005144;
    float c = -161900.0;
    float d = 0.0005143;
    float Lux = a * exp(b * x) + c * exp(d * x);
    return Lux;
}

// Moving average filter
float filteredLux(float newLux) {
    luxBuffer[luxIndex] = newLux;
    luxIndex = (luxIndex + 1) % N;

    if (luxIndex == 0) luxFilled = true;

    float sum = 0;
    int count = luxFilled ? N : luxIndex;
    for (int i = 0; i < count; i++) {
        sum += luxBuffer[i];
    }
    return sum / count;
}

// Button ISR
void buttonISR() {
    unsigned long now = millis();
    if (now - lastDebounceTime > debounceDelay) {
        buttonFlag = true;               // handled in loop()
        lastDebounceTime = now;
    }
}
