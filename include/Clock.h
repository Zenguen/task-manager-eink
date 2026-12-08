#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <SensorPCF8563.hpp>
#include "Event.h"
#include "utilities.h"

// Data atual vinda do RTC PCF8563 da placa (ou de um valor em memória se o RTC não responder)
namespace Clock {

inline SensorPCF8563 &rtc() { static SensorPCF8563 r; return r; }
inline bool &online() { static bool o = false; return o; }
inline SimpleDate &fallback() {
    static SimpleDate d = [] {
        RTC_DateTime dt(__DATE__, __TIME__);
        return SimpleDate(dt.getYear(), dt.getMonth(), dt.getDay());
    }();
    return d;
}

inline void init() {
    Wire.begin(BOARD_SDA, BOARD_SCL);
    Wire.beginTransmission(0x51);
    online() = (Wire.endTransmission() == 0) && rtc().begin(Wire);
    if (!online()) {
        Serial.println("[RTC] PCF8563 nao encontrado, usando data da compilacao.");
        return;
    }
    // Relógio nunca acertado (ou sem bateria): usa a data/hora da compilação
    if (rtc().getDateTime().getYear() < 2025) {
        rtc().setDateTime(RTC_DateTime(__DATE__, __TIME__));
        Serial.println("[RTC] Relogio acertado com a data da compilacao.");
    }
}

inline SimpleDate today() {
    if (!online()) return fallback();
    RTC_DateTime dt = rtc().getDateTime();
    return SimpleDate(dt.getYear(), dt.getMonth(), dt.getDay());
}

// Data e hora (minutos)
inline DateTime now() {
    if (!online()) return DateTime(fallback(), 0, 0);
    RTC_DateTime dt = rtc().getDateTime();
    return DateTime(SimpleDate(dt.getYear(), dt.getMonth(), dt.getDay()), dt.getHour(), dt.getMinute());
}

// Troca só a data, mantendo a hora atual
inline void setToday(const SimpleDate &d) {
    if (!online()) { fallback() = d; return; }
    RTC_DateTime now = rtc().getDateTime();
    rtc().setDateTime(d.year, d.month, d.day, now.getHour(), now.getMinute(), now.getSecond());
}

}  // namespace Clock
