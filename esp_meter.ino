#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// Change 0x27 to 0x3F if the LCD backlight turns on with blank squares
LiquidCrystal_I2C lcd(0x27, 16, 2);

const int CURRENT_PIN = 34;  // ACS712 OUT
const int VOLTAGE_PIN = 35;  // ZMPT101B OUT

// ESP32 12-bit ADC reference
const float ADC_VREF = 3.3;
const float ADC_MAX  = 4095.0;

// Set ACS712 sensitivity (V/A): 0.185 (5A), 0.100 (20A), or 0.066 (30A).
// If using a 10k/20k divider (ratio 0.667), multiply sensitivity by 0.667.
const float ACS_SENSITIVITY = 0.185;

// Tune against a multimeter on 230 V AC mains
float voltageCal = 250.0;

// Zero out tiny ADC noise when no bulb is switched on (in Amps)
const float CURRENT_NOISE_FLOOR = 0.03;

float currentZero = 2048.0;
float voltageZero = 2048.0;

double totalKWh = 0.0;
unsigned long lastUpdateMs = 0;

// Average midpoint offset at startup (keep load switched OFF during boot)
float measureZeroOffset(int pin, int samples = 1000) {
  double sum = 0;
  for (int i = 0; i < samples; i++) {
    sum += analogRead(pin);
    delayMicroseconds(200);
  }
  return (float)(sum / samples);
}

// Sample over 100 ms (5 full cycles at 50 Hz Indian mains)
void readRms(float &vRms, float &iRms) {
  const unsigned long windowMs = 100;
  unsigned long startMs = millis();
  double sumVSq = 0;
  double sumISq = 0;
  unsigned long count = 0;

  while (millis() - startMs < windowMs) {
    float vCentered = analogRead(VOLTAGE_PIN) - voltageZero;
    float iCentered = analogRead(CURRENT_PIN) - currentZero;

    sumVSq += (double)vCentered * vCentered;
    sumISq += (double)iCentered * iCentered;
    count++;
  }

  float vAdcRms = sqrt(sumVSq / count) * (ADC_VREF / ADC_MAX);
  float iAdcRms = sqrt(sumISq / count) * (ADC_VREF / ADC_MAX);

  vRms = vAdcRms * voltageCal;
  iRms = iAdcRms / ACS_SENSITIVITY;

  if (iRms < CURRENT_NOISE_FLOOR) {
    iRms = 0.0;
  }
  if (vRms < 15.0) {
    vRms = 0.0;
  }
}

void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);

  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Calibrating...");
  lcd.setCursor(0, 1);
  lcd.print("Keep load OFF");

  delay(1000);
  voltageZero = measureZeroOffset(VOLTAGE_PIN);
  currentZero = measureZeroOffset(CURRENT_PIN);

  lcd.clear();
  lastUpdateMs = millis();
}

void loop() {
  float vRms = 0.0;
  float iRms = 0.0;
  readRms(vRms, iRms);

  float powerW = vRms * iRms;

  unsigned long nowMs = millis();
  double elapsedHours = (nowMs - lastUpdateMs) / 3600000.0;
  lastUpdateMs = nowMs;
  totalKWh += (powerW / 1000.0) * elapsedHours;

  int currentMa = (int)(iRms * 1000.0);

  // Line 1: V:229V  C:180mA
  char line1[17];
  snprintf(line1, sizeof(line1), "V:%3dV C:%4dmA", (int)round(vRms), currentMa);

  // Line 2: P:41W  U:0.42kWh
  char line2[17];
  snprintf(line2, sizeof(line2), "P:%3dW U:%.2fkWh", (int)round(powerW), totalKWh);

  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);

  Serial.print(line1);
  Serial.print(" | ");
  Serial.println(line2);

  delay(900);
}
