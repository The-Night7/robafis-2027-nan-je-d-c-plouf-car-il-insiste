// Arduino simulado para ejecutar el firmware ColonyAFIS en un PC (ver ../fisica.cpp)
#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <strings.h>
#include <deque>
#include <string>
#include <random>
#include <vector>
#include <algorithm>
#include <utility>

typedef bool boolean;
typedef uint8_t byte;
class __FlashStringHelper;
#define F(x) (reinterpret_cast<const __FlashStringHelper*>(x))
#define PROGMEM

#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define constrain(x, a, b) ((x) < (a) ? (a) : ((x) > (b) ? (b) : (x)))
#define sq(x) ((x) * (x))
#define DEG_TO_RAD 0.017453292519943295
#define RAD_TO_DEG 57.29577951308232
#define RISING 3
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define _BV(b) (1 << (b))
#define WGM10 0
#define WGM12 3
#define WGM20 0
#define WGM21 1
#define WGM30 0
#define WGM32 3
#define WGM40 0
#define WGM42 3
#define CS10 0
#define CS11 1
#define CS22 2
#define CS30 0
#define CS31 1
#define CS40 0
#define CS41 1
extern int TCCR1A, TCCR1B, TCCR2A, TCCR2B, TCCR3A, TCCR3B, TCCR4A, TCCR4B;

uint32_t millis();
void delay(uint32_t ms);
inline void delayMicroseconds(unsigned) {}
inline void noInterrupts() {}
inline void interrupts() {}
inline void attachInterrupt(int, void (*)(), int) {}
inline void detachInterrupt(int) {}
inline int digitalRead(int) { return 0; }
inline void digitalWrite(int, int) {}
inline void pinMode(int, int) {}
inline void analogWrite(int, int) {}

class Print {
 public:
  virtual size_t write(uint8_t c) = 0;
  virtual ~Print() {}
  size_t print(const char* s) { size_t n = 0; while (*s) n += write(*s++); return n; }
  size_t print(const __FlashStringHelper* s) { return print(reinterpret_cast<const char*>(s)); }
  size_t print(char c) { return write(c); }
  size_t printNum(long long v) { char b[24]; snprintf(b, sizeof b, "%lld", v); return print(b); }
  size_t print(int v) { return printNum(v); }
  size_t print(unsigned v) { return printNum(v); }
  size_t print(long v) { return printNum(v); }
  size_t print(unsigned long v) { return printNum(v); }
  size_t print(unsigned char v) { return printNum(v); }
  size_t print(signed char v) { return printNum(v); }
  size_t print(short v) { return printNum(v); }
  size_t print(unsigned short v) { return printNum(v); }
  size_t print(double v, int d = 2) { char b[40]; snprintf(b, sizeof b, "%.*f", d, v); return print(b); }
  size_t println(const char* s = "") { return print(s) + write('\n'); }
};

class Stream : public Print {
 public:
  virtual int available() = 0;
  virtual int read() = 0;
};

class HardwareSerial : public Stream {
 public:
  explicit HardwareSerial(int id) : id_(id) {}
  void begin(long) {}
  int available() override { return (int)entrada.size(); }
  int read() override { if (entrada.empty()) return -1; int c = entrada.front(); entrada.pop_front(); return c; }
  size_t write(uint8_t c) override;
  operator bool() { return true; }
  void inyectar(const std::string& s) { for (char c : s) entrada.push_back(c); entrada.push_back('\n'); }
  std::deque<char> entrada;
  int id_;
};
extern HardwareSerial Serial, Serial2, Serial3;
