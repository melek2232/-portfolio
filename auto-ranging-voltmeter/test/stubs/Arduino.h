// Minimal Arduino API stand-ins so the sketch compiles and runs on a PC.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <string>
using std::abs;
#define OUTPUT 1
#define F(s) (s)
extern int g_pins[32];
inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int v) { g_pins[pin] = v ? 1 : 0; }
inline void delay(unsigned long) {}
struct SerialStub {
  std::string out;
  void begin(long) {}
  void print(const char *s) { out += s; }
  void print(int v) { out += std::to_string(v); }
  void print(unsigned v) { out += std::to_string(v); }
  void print(double v, int d = 2) { char b[64]; std::snprintf(b, sizeof b, "%.*f", d, v); out += b; }
  void println() { out += "\n"; }
  void println(const char *s) { out += s; out += "\n"; }
};
extern SerialStub Serial;
