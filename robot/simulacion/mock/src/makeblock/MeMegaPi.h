// Sustituto de la librería Makeblock: cada clase lee/escribe el mundo físico simulado
#pragma once
#include "../../Arduino.h"
#define PORT_5 5
#define PORT_6 6
#define PORT_7 7
#define PORT_8 8
#define DIRECT_MODE 0x02
#define S1_IN_S2_IN 0x00

// Interfaz con la física (fisica.cpp)
long simPulsos(int ranura);
void simFijarPulsos(int ranura, long p);
void simPwm(int ranura, int pwm);
double simRumboGiroscopio();
bool simGiroscopioPresente();
double simUltrasonido();
uint8_t simSigueLineas();
void simColor(uint16_t& r, uint16_t& g, uint16_t& b, uint16_t& c);

class MeEncoderOnBoard {
 public:
  void reset(uint8_t s) { slot = s; }
  uint8_t getIntNum() const { return slot; }
  uint8_t getPortB() const { return slot; }
  void pulsePosMinus() {}
  void pulsePosPlus() {}
  void setPulse(int) {}
  void setRatio(float) {}
  void setMotionMode(int) {}
  void setMotorPwm(int pwm) { simPwm(slot, pwm); }
  long getPulsePos() const { return simPulsos(slot); }
  void setPulsePos(long p) { simFijarPulsos(slot, p); }
  uint8_t slot = 0;
};

class MeGyro {
 public:
  MeGyro(uint8_t, uint8_t) {}
  void begin() {}
  void update() {}
  double getAngleZ() const { return simRumboGiroscopio(); }
  double getAccX() const { return 0; }
  double getAccY() const { return 0; }
  double getAccZ() const { return simGiroscopioPresente() ? 1.0 : 0.0; }
};

class MeUltrasonicSensor {
 public:
  explicit MeUltrasonicSensor(uint8_t) {}
  double distanceCm(uint16_t = 400) { return simUltrasonido(); }
};

class MeLineFollower {
 public:
  explicit MeLineFollower(uint8_t) {}
  uint8_t readSensors() { return simSigueLineas(); }
};

class MeColorSensor {
 public:
  explicit MeColorSensor(uint8_t) {}
  void SensorInit() {}
  void ColorDataRead() { simColor(r, g, b, c); }
  uint16_t ReturnRedData() { return r; }
  uint16_t ReturnGreenData() { return g; }
  uint16_t ReturnBlueData() { return b; }
  uint16_t ReturnColorData() { return c; }
  uint16_t r = 0, g = 0, b = 0, c = 0;
};
