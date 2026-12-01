/*
  ============================================================================
  Auto-Ranging Digital Voltmeter: ADS1115 + CD4051
  ============================================================================
  Author:      Melek Chourabi
  Supervisor:  M. Abd El Krim Ayari, Sagemcom
  Context:     1st-year observation internship (ENIT), summer 2025.
               Revised in 2026; see ../../CHANGELOG.md.

  Hardware:
    - Arduino UNO (ATmega328P)
    - ADS1115 16-bit I2C ADC (Adafruit_ADS1X15 library)
    - CD4051 8-channel analog multiplexer (3 select lines: S0, S1, S2)
    - 4 resistive dividers wired to CD4051 channels X0..X3:
        X0 -> ratio 1:1     (direct link, Rhaut = 0)
        X1 -> ratio 1:10    (Rbas = 10k, Rhaut = 90k)
        X2 -> ratio 1:50    (Rbas = 10k, Rhaut = 490k)
        X3 -> ratio 1:100   (Rbas = 10k, Rhaut = 990k)

  Range selection:
    1. Probe on the safest range (1:100) to estimate the input.
    2. Choose a range from that estimate, with hysteresis: the thresholds to
       move to a less sensitive range are higher than the thresholds to come
       back, so a reading sitting on a boundary does not flicker. When the
       estimate points to 1:10 or 1:1, it is refined on 1:10 before choosing.
    3. Measure on the chosen range. If the ADC saturates there, step up to the
       next, more attenuated range and measure again, up to 1:100.

  Hardware limit (not solved by firmware): the CD4051 sits after the dividers,
  so every divider tap is always connected to a multiplexer input. A tap must
  never exceed the CD4051 supply (5 V), which limits the 1:1 tap to about 5 V
  and the 1:10 tap to about 50 V of input unless each tap is clamped. See
  README, "Known limitations".
  ============================================================================
*/

#include <Wire.h>
#include <Adafruit_ADS1X15.h>

Adafruit_ADS1115 ads;

// ---------------------------------------------------------------------------
// Multiplexer control pins (CD4051: S0, S1, S2)
// ---------------------------------------------------------------------------
const uint8_t MUX_S0 = 2;
const uint8_t MUX_S1 = 3;
const uint8_t MUX_S2 = 4;

// ---------------------------------------------------------------------------
// Divider ratios <-> CD4051 channel mapping (ordered from most to least sensitive)
// ---------------------------------------------------------------------------
enum DividerRatio : uint8_t {
  RATIO_1_1   = 0,  // CD4051 channel X0
  RATIO_1_10  = 1,  // CD4051 channel X1
  RATIO_1_50  = 2,  // CD4051 channel X2
  RATIO_1_100 = 3   // CD4051 channel X3
};

DividerRatio currentDivider = RATIO_1_100;  // range the multiplexer is on now
DividerRatio selectedRange  = RATIO_1_100;  // range used for the last result

// ---------------------------------------------------------------------------
// ADS1115 configuration
//   Gain +-6.144 V -> GAIN_TWOTHIRDS -> 0.1875 mV / LSB (16-bit, 1 sign bit).
//   The input pin itself must stay within GND-0.3 V .. VDD+0.3 V (about 5.3 V);
//   the +-6.144 V scale only avoids clipping the PGA near the top of that window.
// ---------------------------------------------------------------------------
const float ADS_MULTIPLIER_V = 0.0001875f;   // volts per LSB at +-6.144 V
const int16_t ADC_SATURATION_COUNTS = 26000; // ~4.9 V at the pin: margin below VDD

// Averaging for low-voltage / high-resolution readings
const uint8_t NUM_SAMPLES = 10;

// Range-switching thresholds in volts at the input, with hysteresis.
//   *_UP   : estimate above which the next, less sensitive range is used
//   *_DOWN : estimate below which the more sensitive range is used again
const float TH_1_UP   = 0.12f, TH_1_DOWN  = 0.10f;   // 1:1  <-> 1:10
const float TH_10_UP  = 5.0f,  TH_10_DOWN = 4.5f;    // 1:10 <-> 1:50
const float TH_50_UP  = 25.0f, TH_50_DOWN = 22.0f;   // 1:50 <-> 1:100

// Optional single-point calibration (adjust after measuring a known reference)
const float CAL_OFFSET_V = 0.0f;  // additive offset, in volts, at the input
const float CAL_GAIN     = 1.0f;  // multiplicative correction (ideally ~1.0)

// Forward declarations (needed outside the Arduino IDE, harmless inside it)
float readVoltageAutoRange(bool &overRange);
DividerRatio selectRange(float estimate, DividerRatio previous);
float measureOn(DividerRatio ratio, bool &saturated);
float countsToVoltage(int16_t counts);
float applyCalibration(float v);
float readAveraged(uint8_t samples);
void setDividerRatio(DividerRatio ratio);
uint8_t getDividerFactor(DividerRatio ratio);
uint8_t decimalsFor(DividerRatio ratio);

// ---------------------------------------------------------------------------
// Setup
// ---------------------------------------------------------------------------
void setup() {
  Serial.begin(9600);

  pinMode(MUX_S0, OUTPUT);
  pinMode(MUX_S1, OUTPUT);
  pinMode(MUX_S2, OUTPUT);

  // Select the most attenuated range before anything else is read.
  setDividerRatio(RATIO_1_100);

  if (!ads.begin()) {
    Serial.println(F("ERROR: ADS1115 not found. Check wiring/I2C address."));
    while (1) { delay(1000); }
  }

  ads.setGain(GAIN_TWOTHIRDS);   // +-6.144 V full scale

  Serial.println(F("Auto-ranging voltmeter ready."));
}

// ---------------------------------------------------------------------------
// Main loop
// ---------------------------------------------------------------------------
void loop() {
  bool overRange = false;
  float voltage = readVoltageAutoRange(overRange);

  Serial.print(F("Voltage: "));
  Serial.print(voltage, decimalsFor(selectedRange));
  Serial.print(F(" V  (Range: 1:"));
  Serial.print(getDividerFactor(selectedRange));
  Serial.print(F(")"));

  if (overRange) {
    Serial.print(F("  [OVER-RANGE]"));
  }
  Serial.println();

  delay(1000);
}

// ---------------------------------------------------------------------------
// Auto-ranging measurement
// Returns the reconstructed input voltage; sets overRange if the ADC is
// saturated even on the safest (1:100) range.
// ---------------------------------------------------------------------------
float readVoltageAutoRange(bool &overRange) {
  overRange = false;

  // Step 1: always probe first on the safest range
  bool saturated = false;
  float estimate = measureOn(RATIO_1_100, saturated);
  if (saturated) {
    overRange = true;
    selectedRange = RATIO_1_100;
    return applyCalibration(estimate);
  }

  // Step 2: choose a range from the estimate, with hysteresis
  DividerRatio target = selectRange(estimate, selectedRange);
  if (target <= RATIO_1_10) {
    // Low input: the 1:100 estimate is too coarse (18.8 mV steps) to decide
    // between 1:10 and 1:1, so refine it on 1:10 (1.9 mV steps) first.
    float fine = measureOn(RATIO_1_10, saturated);
    target = saturated ? RATIO_1_50 : selectRange(fine, selectedRange);
  }

  // Step 3: measure; on saturation, step up to a more attenuated range
  float finalVoltage = 0.0f;
  while (true) {
    finalVoltage = measureOn(target, saturated);
    if (!saturated) break;
    if (target == RATIO_1_100) { overRange = true; break; }
    target = (DividerRatio)(target + 1);
  }

  selectedRange = target;
  return applyCalibration(finalVoltage);
}

// Pure range-selection logic (no hardware access), so it can be unit-tested.
// `previous` is the range used for the last result; it decides which side of
// each hysteresis band applies.
DividerRatio selectRange(float estimate, DividerRatio previous) {
  // 1:100 <-> 1:50
  if (estimate >= TH_50_UP) return RATIO_1_100;
  if (previous == RATIO_1_100 && estimate >= TH_50_DOWN) return RATIO_1_100;

  // 1:50 <-> 1:10
  if (estimate >= TH_10_UP) return RATIO_1_50;
  if (previous >= RATIO_1_50 && estimate >= TH_10_DOWN) return RATIO_1_50;

  // 1:10 <-> 1:1
  if (estimate >= TH_1_UP) return RATIO_1_10;
  if (previous >= RATIO_1_10 && estimate >= TH_1_DOWN) return RATIO_1_10;

  return RATIO_1_1;
}

// Switches to `ratio`, lets the network settle, and returns the input voltage.
// The most sensitive range is averaged to reduce noise at low voltages.
float measureOn(DividerRatio ratio, bool &saturated) {
  setDividerRatio(ratio);
  delay(20); // allow the multiplexer / divider network to settle

  int16_t counts = ads.readADC_SingleEnded(0);
  saturated = (abs(counts) >= ADC_SATURATION_COUNTS);

  float vAdc;
  if (ratio == RATIO_1_1 && !saturated) {
    vAdc = readAveraged(NUM_SAMPLES);
  } else {
    vAdc = countsToVoltage(counts);
  }
  return vAdc * getDividerFactor(ratio);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
float countsToVoltage(int16_t counts) {
  return counts * ADS_MULTIPLIER_V;
}

float applyCalibration(float v) {
  return v * CAL_GAIN + CAL_OFFSET_V;
}

float readAveraged(uint8_t samples) {
  long sum = 0;
  for (uint8_t i = 0; i < samples; i++) {
    sum += ads.readADC_SingleEnded(0);
    delay(5);
  }
  return (sum / (float)samples) * ADS_MULTIPLIER_V;
}

void setDividerRatio(DividerRatio ratio) {
  digitalWrite(MUX_S0, (ratio >> 0) & 0x01);
  digitalWrite(MUX_S1, (ratio >> 1) & 0x01);
  digitalWrite(MUX_S2, 0); // only channels X0-X3 are wired, so S2 stays LOW
  currentDivider = ratio;
}

uint8_t getDividerFactor(DividerRatio ratio) {
  switch (ratio) {
    case RATIO_1_1:   return 1;
    case RATIO_1_10:  return 10;
    case RATIO_1_50:  return 50;
    case RATIO_1_100: return 100;
    default:          return 100; // fail safe: most protective factor
  }
}

// Decimals that match the resolution of each range (LSB x divider factor):
// 1:1 -> 0.19 mV, 1:10 -> 1.9 mV, 1:50 -> 9.4 mV, 1:100 -> 18.8 mV.
uint8_t decimalsFor(DividerRatio ratio) {
  switch (ratio) {
    case RATIO_1_1:  return 4;
    case RATIO_1_10: return 3;
    default:         return 2;
  }
}
