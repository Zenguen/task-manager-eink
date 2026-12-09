#pragma once
// Busca (spec 10): comparação sem acento/maiúsculas, todas as palavras, com "parecidos" de 1 erro.
// C++ puro: não inclua Arduino.h aqui.
#include <algorithm>
#include <string>
#include <vector>

#include "DateParser.h"

namespace Search {

inline std::string normalize(const std::string &s) { return DateParser::normalize(s); }

// Palavras do texto já normalizado (separadas por espaço)
inline std::vector<std::string> words(const std::string &query) {
    std::vector<std::string> out;
    std::string q = normalize(query);
    size_t i = 0;
    while (i < q.size()) {
        size_t end = q.find(' ', i);
        if (end == std::string::npos) end = q.size();
        if (end > i) out.push_back(q.substr(i, end - i));
        i = end + 1;
    }
    return out;
}

// Menor distância de edição entre a palavra e algum trecho do texto (algoritmo de Sellers)
inline int substringDistance(const std::string &word, const std::string &text) {
    const size_t m = word.size();
    std::vector<int> prev(m + 1), cur(m + 1);
    for (size_t i = 0; i <= m; i++) prev[i] = (int)i;
    int best = prev[m];
    for (size_t j = 0; j < text.size(); j++) {
        cur[0] = 0;  // o trecho pode começar em qualquer posição
        for (size_t i = 1; i <= m; i++) {
            int sub = prev[i - 1] + (word[i - 1] == text[j] ? 0 : 1);
            cur[i] = std::min(sub, std::min(prev[i] + 1, cur[i - 1] + 1));
        }
        best = std::min(best, cur[m]);
        prev.swap(cur);
    }
    return best;
}

static const size_t FUZZY_MIN_LEN = 4;

// text já normalizado. fuzzy: palavras de 4+ letras aceitam 1 erro
inline bool matches(const std::vector<std::string> &ws, const std::string &text, bool fuzzy) {
    if (ws.empty()) return false;
    for (size_t i = 0; i < ws.size(); i++) {
        if (text.find(ws[i]) != std::string::npos) continue;
        if (fuzzy && ws[i].size() >= FUZZY_MIN_LEN && substringDistance(ws[i], text) <= 1) continue;
        return false;
    }
    return true;
}

}  // namespace Search
