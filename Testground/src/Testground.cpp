#include "Particle.h"
#include "dct.h"

SYSTEM_THREAD(ENABLED);
SYSTEM_MODE(MANUAL);

// -------------------- Pins --------------------
const int Button_Interupt_PIN = D6;

// LED1 Pins (comms LED)
int LED_Pin1_R = D1;
int LED_Pin1_G = D2;

// LED2 Pins (help/motion LED)
int LED_Pin2_R = D3;
int LED_Pin2_G = D4;

// Movement Detection Pin
int MDR_Pin = D8;

// Light Sensor OP-amp output
const int OP = A1;

// Potentiometer & White LED
int Pot_Pin = A0;
int LEDWhite_Pin = A3;

// -------------------- States / Flags --------------------
// Button debounce
int debounceDelay = 750;
unsigned long lastDebounceTime = 0;
volatile bool ButtonInteruptFlag = false;

// Button pressed state
bool buttonPressed = false;

// Simulated Bluetooth connection state
bool Bluetooth = false;

// Lux / LDR variables
const int N = 10;
float luxReadings[N];
int luxIndex = 0;
bool bufferFilled = false;
float Lux = 0;

// For slower serial printing
unsigned long lastPrintTime = 0;
const unsigned long printInterval = 250; // ms

// -------------------- LED1 behaviour --------------------
// LED1 should blink green when NOT connected to BT, solid green when connected.
Timer BlinkTimerLED1(500, []() {
    if (!Bluetooth) {
        digitalWrite(LED_Pin1_R, HIGH);                    
        digitalWrite(LED_Pin1_G, !digitalRead(LED_Pin1_G)); 
    }
});

// -------------------- LED2 State Machine --------------------
// OFF, BLINK_GREEN_MOTION, BLINK_RED_5, SOLID_RED
enum Led2State { OFF, BLINK_GREEN_MOTION, BLINK_RED_5, SOLID_RED };
Led2State led2State = OFF;
unsigned long led2Timer = 0;
int blinkCount = 0;

void updateLed2() {
    unsigned long now = millis();
    
    switch(led2State) {
        case OFF:
            digitalWrite(LED_Pin2_R, HIGH);  
            digitalWrite(LED_Pin2_G, HIGH);  
            break;
            
        case BLINK_GREEN_MOTION:
            if (now - led2Timer > 250) {
                blinkCount++;
                if (blinkCount >= 10) {
                    led2State = OFF;
                    blinkCount = 0;
                } else {
                    static bool greenOn = false;
                    greenOn = !greenOn;
                    digitalWrite(LED_Pin2_R, HIGH);              
                    digitalWrite(LED_Pin2_G, greenOn ? LOW : HIGH);  
                    led2Timer = now;
                }
            }
            break;
            
        case BLINK_RED_5:
            if (now - led2Timer > 250) {
                blinkCount++;
                if (blinkCount >= 10) {  // 5 blinks complete
                    led2State = SOLID_RED;  // Go SOLID RED immediately after blinks
                    blinkCount = 0;
                } else {
                    static bool redOn = false;
                    redOn = !redOn;
                    digitalWrite(LED_Pin2_G, HIGH);              
                    digitalWrite(LED_Pin2_R, redOn ? LOW : HIGH);  
                    led2Timer = now;
                }
            }
            break;
            
        case SOLID_RED:
            digitalWrite(LED_Pin2_R, LOW);   
            digitalWrite(LED_Pin2_G, HIGH);  
            break;
    }
}

// -------------------- LDR functions --------------------
float LUX_Value(float x) {
    float a = 161900.0;
    float b = 0.0005144;
    float c = -161900.0;
    float d = 0.0005143;
    Lux = a * exp(b * x) + c * exp(d * x);
    return Lux;
}

float getFilteredLux(float newLux) {
    luxReadings[luxIndex] = newLux;
    luxIndex = (luxIndex + 1) % N;
    float sum = 0;
    int count = bufferFilled ? N : luxIndex;
    for (int i = 0; i < count; i++) {
        sum += luxReadings[i];
    }
    if (luxIndex == 0) bufferFilled = true;
    return sum / count;
}

// -------------------- ISR --------------------
void ButtonHandleInterrupt() {
    unsigned long now = millis();
    if (now - lastDebounceTime > debounceDelay) {
        ButtonInteruptFlag = true;
        lastDebounceTime = now;
    }
}

// =================================================
// setup
// =================================================
void setup() {
    Serial.begin(9600);

    pinMode(OP, INPUT);
    pinMode(Pot_Pin, INPUT);
    pinMode(MDR_Pin, INPUT);
    pinMode(Button_Interupt_PIN, INPUT_PULLUP);
    attachInterrupt(Button_Interupt_PIN, ButtonHandleInterrupt, RISING);

    pinMode(LED_Pin1_R, OUTPUT);
    pinMode(LED_Pin1_G, OUTPUT);
    pinMode(LED_Pin2_R, OUTPUT);
    pinMode(LED_Pin2_G, OUTPUT);
    pinMode(LEDWhite_Pin, OUTPUT);

    digitalWrite(LED_Pin1_R, HIGH);
    digitalWrite(LED_Pin1_G, HIGH);
    digitalWrite(LED_Pin2_R, HIGH);
    digitalWrite(LED_Pin2_G, HIGH);

    BlinkTimerLED1.start();

    Serial.println("STARTING...");
}

// =================================================
// loop
// =================================================
void loop() {
    bool pir = (digitalRead(MDR_Pin) == HIGH);
    
    // --------- Handle button ----------
    if (ButtonInteruptFlag) {
        ButtonInteruptFlag = false;
        buttonPressed = !buttonPressed;  
        
        blinkCount = 0;
        led2Timer = millis();
        
        if (buttonPressed) {
            led2State = BLINK_RED_5;  // ALWAYS start 5 red blinks on press
        } else {
            led2State = OFF;  // Release → OFF
        }
    }
    
    // Continuous check DURING button press
    if (buttonPressed) {
        if (pir) {
            // Motion detected + button: 5 red blinks (restart if needed)
            if (led2State == SOLID_RED) {
                led2State = BLINK_RED_5;
                blinkCount = 0;
                led2Timer = millis();
            }
        } else {
            // NO motion + button: SOLID RED (go/set after blinks)
            if (led2State == BLINK_RED_5 && blinkCount >= 10) {
                led2State = SOLID_RED;
            }
        }
    }
    
    // Motion green ONLY if button released AND OFF
    if (!buttonPressed && pir && led2State == OFF) {
        led2State = BLINK_GREEN_MOTION;
        blinkCount = 0;
        led2Timer = millis();
    }

    // --------- Always update LED2 ----------
    updateLed2();

    // --------- LED1: Bluetooth state ----------
    if (Bluetooth) {
        if (BlinkTimerLED1.isActive()) BlinkTimerLED1.stop();
        digitalWrite(LED_Pin1_R, HIGH);
        digitalWrite(LED_Pin1_G, LOW);
    } else {
        if (!BlinkTimerLED1.isActive()) BlinkTimerLED1.start();
    }

    // --------- LDR reading ----------
    float OP_Value = analogRead(OP);
    float LUX = LUX_Value(OP_Value);
    float filteredLux = getFilteredLux(LUX);

    // --------- Pot → White LED PWM ----------
    int pwmValue = analogRead(Pot_Pin);
    pwmValue = map(pwmValue, 0, 4095, 0, 255);
    analogWrite(LEDWhite_Pin, pwmValue);

    // --------- Slow Serial printing ----------
    unsigned long now = millis();
    if (now - lastPrintTime >= printInterval) {
        lastPrintTime = now;
        Serial.print("PIR: "); Serial.print(pir);
        Serial.print(" | Button: "); Serial.print(buttonPressed);
        Serial.print(" | LUX: "); Serial.print(LUX);
        Serial.print(" | Filtered: "); Serial.println(filteredLux);
    }

    delay(10);
}
