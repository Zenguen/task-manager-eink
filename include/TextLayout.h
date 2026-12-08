#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Mede a largura de um texto em pixels. Na placa usa a fonte FiraSans (Ui.h);
// nos testes, uma largura fixa por caractere (MonoMeasurer).
class TextMeasurer {
public:
    virtual ~TextMeasurer() {}
    virtual int width(const std::string &s) const = 0;
};

// Largura fixa por caractere (conta caracteres UTF-8, não bytes)
class MonoMeasurer : public TextMeasurer {
public:
    explicit MonoMeasurer(int charWidth = 20) : cw(charWidth) {}
    int width(const std::string &s) const override {
        int n = 0;
        for (size_t i = 0; i < s.size(); i++)
            if ((static_cast<uint8_t>(s[i]) & 0xC0) != 0x80) n++;
        return n * cw;
    }

private:
    int cw;
};

namespace TextLayout {

inline bool isContinuation(char c) { return (static_cast<uint8_t>(c) & 0xC0) == 0x80; }

// Remove o último caractere (inteiro, mesmo que tenha vários bytes em UTF-8)
inline void popCodePoint(std::string &s) {
    while (!s.empty() && isContinuation(s[s.size() - 1])) s.erase(s.size() - 1);
    if (!s.empty()) s.erase(s.size() - 1);
}

// Remove o primeiro caractere (inteiro)
inline void popFrontCodePoint(std::string &s) {
    if (s.empty()) return;
    size_t n = 1;
    while (n < s.size() && isContinuation(s[n])) n++;
    s.erase(0, n);
}

// Corta o fim e põe "..." até caber em maxW
inline std::string fit(const TextMeasurer &m, std::string s, int maxW) {
    if (m.width(s) <= maxW) return s;
    while (!s.empty()) {
        popCodePoint(s);
        if (m.width(s + "...") <= maxW) return s + "...";
    }
    return "...";
}

// Corta o começo e põe "..." na frente até caber em maxW (mostra o final do texto)
inline std::string fitTail(const TextMeasurer &m, std::string s, int maxW) {
    if (m.width(s) <= maxW) return s;
    while (!s.empty()) {
        popFrontCodePoint(s);
        if (m.width("..." + s) <= maxW) return "..." + s;
    }
    return "...";
}

// Quebra em linhas que caibam em maxW. '\n' força quebra; palavra maior que a linha é cortada com "..."
inline std::vector<std::string> wrap(const TextMeasurer &m, const std::string &str, int maxW) {
    std::vector<std::string> lines;
    std::string line, word;
    struct Flush {
        static void word(const TextMeasurer &m, int maxW, std::string &line, std::string &word,
                         std::vector<std::string> &lines) {
            if (word.empty()) return;
            std::string candidate = line.empty() ? word : line + " " + word;
            if (m.width(candidate) <= maxW) {
                line = candidate;
            } else {
                if (!line.empty()) lines.push_back(line);
                line = fit(m, word, maxW);
            }
            word.clear();
        }
    };
    for (size_t i = 0; i < str.size(); i++) {
        char c = str[i];
        if (c == ' ') Flush::word(m, maxW, line, word, lines);
        else if (c == '\n') { Flush::word(m, maxW, line, word, lines); lines.push_back(line); line.clear(); }
        else word += c;
    }
    Flush::word(m, maxW, line, word, lines);
    if (!line.empty()) lines.push_back(line);
    return lines;
}

}  // namespace TextLayout
