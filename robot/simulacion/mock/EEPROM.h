#pragma once
#include "Arduino.h"
struct EEPROMSim {
  uint8_t mem[4096];
  EEPROMSim() { memset(mem, 0xFF, sizeof mem); }
  template <typename T> T& get(int dir, T& v) { memcpy(&v, mem + dir, sizeof(T)); return v; }
  template <typename T> const T& put(int dir, const T& v) { memcpy(mem + dir, &v, sizeof(T)); return v; }
};
extern EEPROMSim EEPROM;
