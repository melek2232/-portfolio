// Mock ADS1115: converts a simulated input voltage through the divider that
// the CD4051 select pins (D2, D3) currently choose.
#pragma once
#include "Arduino.h"
enum { GAIN_TWOTHIRDS = 0 };
extern double g_vin;          // simulated input voltage
extern int g_glitch_reads;    // next N reads return g_glitch_counts instead
extern int16_t g_glitch_counts;
extern int g_reads;
class Adafruit_ADS1115 {
 public:
  bool begin() { return true; }
  void setGain(int) {}
  int16_t readADC_SingleEnded(int) {
    ++g_reads;
    if (g_glitch_reads > 0) { --g_glitch_reads; return g_glitch_counts; }
    static const double factor[4] = {1, 10, 50, 100};
    int ch = g_pins[2] | (g_pins[3] << 1);
    double counts = g_vin / factor[ch] / 0.0001875;
    if (counts > 32767) counts = 32767;
    if (counts < -32768) counts = -32768;
    return (int16_t)std::lround(counts);
  }
};
