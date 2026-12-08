#pragma once
#include <string>
#include <cstdint>

// Data simples (sem hora) com calendário real: meses de 28 a 31 dias e anos bissextos
struct SimpleDate {
    int year, month, day;
    SimpleDate(int y = 0, int m = 0, int d = 0) : year(y), month(m), day(d) {}

    static bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

    static int daysInMonth(int y, int m) {
        static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (m < 1 || m > 12) return 0;
        return (m == 2 && isLeap(y)) ? 29 : days[m - 1];
    }

    bool isValid() const { return day >= 1 && day <= daysInMonth(year, month); }

    // Dias desde 1970-01-01 (algoritmo days_from_civil de Howard Hinnant).
    // A diferença entre duas datas é o número exato de dias entre elas.
    long toTotalDays() const {
        long y = year - (month <= 2 ? 1 : 0);
        long era = (y >= 0 ? y : y - 399) / 400;
        long yoe = y - era * 400;                                          // [0, 399]
        long doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;  // [0, 365]
        long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;                  // [0, 146096]
        return era * 146097 + doe - 719468;
    }

    // 0 = domingo ... 6 = sábado
    int weekday() const {
        long d = toTotalDays();  // 1970-01-01 foi quinta (4)
        return static_cast<int>(((d % 7) + 7 + 4) % 7);
    }

    bool operator==(const SimpleDate &o) const { return year == o.year && month == o.month && day == o.day; }
};

// Data + hora (minutos), vinda do RTC
struct DateTime {
    SimpleDate date;
    int hour, minute;
    DateTime(const SimpleDate &d = SimpleDate(), int h = 0, int m = 0) : date(d), hour(h), minute(m) {}
};

struct Event {
    uint32_t id;
    std::string title;
    SimpleDate targetDate;
    bool annual;

    Event(uint32_t id, const std::string &title, SimpleDate date, bool isAnnual = false)
        : id(id), title(title), targetDate(date), annual(isAnnual) {}
};
