// Host tests for the voltmeter firmware: range selection with hysteresis,
// accuracy on each range, saturation step-up and over-range detection.
// Build and run: ./test/run_tests.sh
#include "Arduino.h"
int g_pins[32];
SerialStub Serial;
double g_vin = 0;
int g_glitch_reads = 0;
int16_t g_glitch_counts = 0;
int g_reads = 0;

#include "../src/voltmeter/voltmeter.ino"

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf("FAIL %s\n", msg); ++failures; } \
                              else { std::printf("PASS %s\n", msg); } } while (0)

static float measure(double vin, bool &over) {
  g_vin = vin;
  return readVoltageAutoRange(over);
}

int main() {
  setup();

  // --- pure range selection, hysteresis bands ---
  CHECK(selectRange(0.05f, RATIO_1_100) == RATIO_1_1,   "0.05 V -> 1:1");
  CHECK(selectRange(0.11f, RATIO_1_1)   == RATIO_1_1,   "0.11 V stays on 1:1 (band 0.10-0.12)");
  CHECK(selectRange(0.11f, RATIO_1_10)  == RATIO_1_10,  "0.11 V stays on 1:10 (band 0.10-0.12)");
  CHECK(selectRange(4.8f,  RATIO_1_10)  == RATIO_1_10,  "4.8 V stays on 1:10 (band 4.5-5.0)");
  CHECK(selectRange(4.8f,  RATIO_1_50)  == RATIO_1_50,  "4.8 V stays on 1:50 (band 4.5-5.0)");
  CHECK(selectRange(4.4f,  RATIO_1_50)  == RATIO_1_10,  "4.4 V goes back to 1:10");
  CHECK(selectRange(23.f,  RATIO_1_100) == RATIO_1_100, "23 V stays on 1:100 (band 22-25)");
  CHECK(selectRange(23.f,  RATIO_1_50)  == RATIO_1_50,  "23 V stays on 1:50 (band 22-25)");
  CHECK(selectRange(30.f,  RATIO_1_1)   == RATIO_1_100, "30 V -> 1:100 from any range");

  // --- full measurement through the mock ADC ---
  bool over = false;
  float v;
  v = measure(0.05, over);
  CHECK(selectedRange == RATIO_1_1 && std::fabs(v - 0.05) < 0.0005 && !over, "0.050 V measured on 1:1 within 0.5 mV");
  v = measure(2.0, over);
  CHECK(selectedRange == RATIO_1_10 && std::fabs(v - 2.0) < 0.002, "2.000 V measured on 1:10 within 2 mV");
  v = measure(12.0, over);
  CHECK(selectedRange == RATIO_1_50 && std::fabs(v - 12.0) < 0.01, "12.00 V measured on 1:50 within 10 mV");
  v = measure(60.0, over);
  CHECK(selectedRange == RATIO_1_100 && std::fabs(v - 60.0) < 0.02 && !over, "60.00 V measured on 1:100 within 20 mV");

  // --- hysteresis over successive readings ---
  measure(2.0, over);                       // on 1:10
  measure(4.8, over);
  CHECK(selectedRange == RATIO_1_10, "rising to 4.8 V keeps 1:10");
  measure(5.2, over);
  CHECK(selectedRange == RATIO_1_50, "5.2 V switches to 1:50");
  measure(4.8, over);
  CHECK(selectedRange == RATIO_1_50, "falling back to 4.8 V keeps 1:50 (no flicker)");
  measure(4.4, over);
  CHECK(selectedRange == RATIO_1_10, "4.4 V returns to 1:10");

  // --- saturation on the chosen range steps up ---
  g_glitch_reads = 1; g_glitch_counts = 160;  // the 1:100 probe wrongly reads ~3 V
  v = measure(100.0, over);
  CHECK(selectedRange == RATIO_1_50 && std::fabs(v - 100.0) < 0.05 && !over,
        "probe glitch: saturation on 1:10 steps up to 1:50 and reads 100 V");

  // --- over-range on the safest range ---
  v = measure(600.0, over);
  CHECK(over && selectedRange == RATIO_1_100, "600 V flagged OVER-RANGE");

  // --- printed precision follows the range resolution ---
  Serial.out.clear();
  g_vin = 2.0; loop();
  // 2 V -> 1067 counts on 1:10 -> 2.0006 V, printed with 3 decimals (1.9 mV resolution)
  CHECK(Serial.out.find("Voltage: 2.001 V  (Range: 1:10)") != std::string::npos, "serial output uses 3 decimals on 1:10");

  std::printf(failures ? "%d FAILED\n" : "ALL PASSED\n", failures);
  return failures ? 1 : 0;
}
