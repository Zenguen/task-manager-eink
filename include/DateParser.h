#pragma once
// Atalhos de data (spec 08): hoje, amanha, sex, +3d, 15/03, AAAA-MM-DD...
// C++ puro: não inclua Arduino.h aqui.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "Event.h"

namespace DateParser {

// Minúsculas e sem acento (Latin-1 em UTF-8: C3 xx). Outros bytes passam como estão.
inline std::string normalize(const std::string &s) {
    std::string out;
    for (size_t i = 0; i < s.size(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0xC3 && i + 1 < s.size()) {
            unsigned char n = (unsigned char)s[++i] | 0x20;  // 0x80-0x9F (maiúsculas) -> 0xA0-0xBF
            char r = 0;
            if (n >= 0xA0 && n <= 0xA5) r = 'a';
            else if (n == 0xA7) r = 'c';
            else if (n >= 0xA8 && n <= 0xAB) r = 'e';
            else if (n >= 0xAC && n <= 0xAF) r = 'i';
            else if (n >= 0xB2 && n <= 0xB6) r = 'o';
            else if (n >= 0xB9 && n <= 0xBC) r = 'u';
            if (r) out += r;
            else { out += (char)c; out += s[i]; }
            continue;
        }
        out += (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
    }
    // tira espaços nas pontas
    size_t a = out.find_first_not_of(" \t"), b = out.find_last_not_of(" \t");
    return a == std::string::npos ? "" : out.substr(a, b - a + 1);
}

inline SimpleDate fromTotalDays(long z) {
    // civil_from_days (Howard Hinnant), inverso de SimpleDate::toTotalDays
    z += 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097;
    long doe = z - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long y = yoe + era * 400;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    int d = (int)(doy - (153 * mp + 2) / 5 + 1);
    int m = (int)(mp < 10 ? mp + 3 : mp - 9);
    return SimpleDate((int)(y + (m <= 2 ? 1 : 0)), m, d);
}

inline SimpleDate addDays(const SimpleDate &d, long n) { return fromTotalDays(d.toTotalDays() + n); }

// Soma meses mantendo o dia, ajustado ao fim do mês (31/01 + 1m = 28/02)
inline SimpleDate addMonths(const SimpleDate &d, long n) {
    long idx = d.year * 12L + (d.month - 1) + n;
    int y = (int)(idx / 12), m = (int)(idx % 12) + 1;
    int dim = SimpleDate::daysInMonth(y, m);
    return SimpleDate(y, m, d.day > dim ? dim : d.day);
}

// Lê um inteiro sem sinal de s[i..]; avança i. Falha se não houver dígito ou passar de 4 dígitos.
inline bool readNum(const std::string &s, size_t &i, int &out) {
    size_t start = i;
    out = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - start < 4) out = out * 10 + (s[i++] - '0');
    return i > start && (i >= s.size() || s[i] < '0' || s[i] > '9');
}

// Mês e dia sem ano: primeira ocorrência a partir de hoje (inclusive). 29/02 procura o próximo bissexto.
inline bool nextMonthDay(int m, int d, const SimpleDate &today, SimpleDate &out) {
    if (m < 1 || m > 12 || !SimpleDate(2000, m, d).isValid()) return false;
    for (int y = today.year; y <= today.year + 8; y++) {
        SimpleDate c(y, m, d);
        if (c.isValid() && c.toTotalDays() >= today.toTotalDays()) { out = c; return true; }
    }
    return false;
}

// 0 = domingo ... 6 = sábado; -1 se não for dia da semana
inline int weekdayIndex(const std::string &w) {
    static const char *shortNames[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sab"};
    static const char *longNames[] = {"domingo", "segunda", "terca", "quarta", "quinta", "sexta", "sabado"};
    std::string base = w;
    if (base.size() > 6 && base.compare(base.size() - 6, 6, "-feira") == 0) base = base.substr(0, base.size() - 6);
    for (int i = 0; i < 7; i++)
        if (base == shortNames[i] || base == longNames[i]) return i;
    return -1;
}

inline bool parse(const std::string &text, const SimpleDate &today, SimpleDate &out) {
    std::string s = normalize(text);
    if (s.empty()) return false;

    if (s == "hoje") { out = today; return true; }
    if (s == "amanha") { out = addDays(today, 1); return true; }
    if (s == "depois") { out = addDays(today, 2); return true; }

    int wd = weekdayIndex(s);
    if (wd >= 0) {
        int diff = (wd - today.weekday() + 7) % 7;
        out = addDays(today, diff == 0 ? 7 : diff);
        return true;
    }

    size_t i = 0;
    int a, b, c;
    if (s[0] == '+') {
        i = 1;
        if (!readNum(s, i, a) || a > 999) return false;
        char unit = i < s.size() ? s[i++] : 'd';
        if (i != s.size()) return false;
        switch (unit) {
            case 'd': out = addDays(today, a); break;
            case 's': out = addDays(today, 7L * a); break;
            case 'm': out = addMonths(today, a); break;
            case 'a': out = addMonths(today, 12L * a); break;
            default: return false;
        }
        return true;
    }

    if (!readNum(s, i, a)) return false;
    if (i < s.size() && s[i] == '/') {  // DD/MM[/AAAA]
        i++;
        if (!readNum(s, i, b)) return false;
        if (i == s.size()) return nextMonthDay(b, a, today, out);
        if (s[i] != '/') return false;
        i++;
        size_t ys = i;
        if (!readNum(s, i, c) || i != s.size()) return false;
        if (i - ys == 2) c += 2000;
        else if (i - ys != 4) return false;
        out = SimpleDate(c, b, a);
        return c >= 2000 && out.isValid();
    }
    if (i < s.size() && s[i] == '-') {  // AAAA-MM-DD ou MM-DD
        size_t firstLen = i;
        i++;
        if (!readNum(s, i, b)) return false;
        if (i == s.size()) return firstLen <= 2 && nextMonthDay(a, b, today, out);
        if (s[i] != '-' || firstLen != 4) return false;
        i++;
        if (!readNum(s, i, c) || i != s.size()) return false;
        out = SimpleDate(a, b, c);
        return a >= 2000 && out.isValid();
    }
    return false;
}

}  // namespace DateParser
