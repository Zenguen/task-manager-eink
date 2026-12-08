#pragma once
// Log que funciona na placa (Serial) e no PC (stdout)
#ifdef ARDUINO
#include <Arduino.h>
#define LOGF(...) Serial.printf(__VA_ARGS__)
#else
#include <cstdio>
#define LOGF(...) std::printf(__VA_ARGS__)
#endif
