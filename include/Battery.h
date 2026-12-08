#pragma once
#include <Arduino.h>
#include <esp_adc_cal.h>
#include "epd_driver.h"
#include "utilities.h"

// Bateria pelo ADC (GPIO14, divisor 1:2), como no exemplo da LilyGo.
// A leitura só funciona com a alimentação da tela ligada (epd_poweron).
// Spec: docs/specs/01-telas-e-entrada.md, item 6. Valores ainda não validados na placa.
namespace Battery {

inline int &vref() { static int v = 1100; return v; }

inline void init() {
    esp_adc_cal_characteristics_t chars;
    esp_adc_cal_value_t type = esp_adc_cal_characterize(ADC_UNIT_2,
#if ESP_ARDUINO_VERSION < ESP_ARDUINO_VERSION_VAL(2, 0, 17)
                                                         ADC_ATTEN_DB_11,
#else
                                                         ADC_ATTEN_DB_12,
#endif
                                                         ADC_WIDTH_BIT_12, 1100, &chars);
    if (type == ESP_ADC_CAL_VAL_EFUSE_VREF) vref() = chars.vref;
}

inline float volts() {
    epd_poweron();
    delay(10);
    uint16_t v = analogRead(BATT_PIN);
    epd_poweroff();
    return (float)v / 4095.0f * 2.0f * 3.3f * (vref() / 1000.0f);
}

// 0..100, ou -1 quando não parece haver bateria (só USB)
inline int percent() {
    float v = volts();
    Serial.printf("[BAT] %.2f V\n", v);
    if (v < 3.0f || v > 4.3f) return -1;
    int p = (int)((v - 3.3f) / (4.2f - 3.3f) * 100.0f + 0.5f);
    return p < 0 ? 0 : (p > 100 ? 100 : p);
}

}  // namespace Battery
