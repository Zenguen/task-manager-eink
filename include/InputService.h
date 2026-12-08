#pragma once
#include <cstdint>
#include <vector>

// Eventos de entrada, independentes da fonte (Serial/PC hoje; teclado e roda no futuro)
enum class InputType {
    UP,      // roda para cima / seta para cima
    DOWN,    // roda para baixo / seta para baixo
    LEFT,    // página anterior
    RIGHT,   // próxima página
    SELECT,  // clique da roda (o parser de Serial não gera: Enter vira CHAR '\n')
    BACK,    // Esc
    CHAR     // caractere digitado; '\n' = Enter, '\b' = Backspace
};

struct InputEvent {
    InputType type;
    char ch;
    InputEvent(InputType t, char c = 0) : type(t), ch(c) {}
};

// Converte bytes de um terminal (sequências ANSI) em InputEvent.
// C++ puro: o tempo vem de fora (millis() na placa), então é testável no PC.
class AnsiInputParser {
public:
    static const uint32_t ESC_TIMEOUT_MS = 50;

    void feed(uint8_t b, uint32_t nowMs, std::vector<InputEvent> &out) {
        switch (state) {
        case ESC:
            if (b == '[') { state = CSI; return; }
            // ESC seguido de outra coisa: foi um Esc sozinho
            state = NORMAL;
            out.push_back(InputEvent(InputType::BACK));
            break;  // e o byte atual segue como normal
        case CSI:
            if (b >= 0x40 && b <= 0x7E) {  // byte final da sequência
                state = NORMAL;
                if (b == 'A') out.push_back(InputEvent(InputType::UP));
                else if (b == 'B') out.push_back(InputEvent(InputType::DOWN));
                else if (b == 'C') out.push_back(InputEvent(InputType::RIGHT));
                else if (b == 'D') out.push_back(InputEvent(InputType::LEFT));
                // outras sequências (F1, Home, ...) são ignoradas
            }
            return;  // parâmetros (dígitos, ';') são ignorados
        case NORMAL:
            break;
        }

        if (b == 0x1B) { state = ESC; escAt = nowMs; lastWasCR = false; return; }
        if (b == '\n' && lastWasCR) { lastWasCR = false; return; }  // \r\n vira um Enter só
        lastWasCR = (b == '\r');
        if (b == '\r' || b == '\n') { out.push_back(InputEvent(InputType::CHAR, '\n')); return; }
        if (b == 0x08 || b == 0x7F) { out.push_back(InputEvent(InputType::CHAR, '\b')); return; }
        out.push_back(InputEvent(InputType::CHAR, static_cast<char>(b)));
    }

    // Chame no loop: um Esc sem continuação depois de ESC_TIMEOUT_MS vira BACK
    void tick(uint32_t nowMs, std::vector<InputEvent> &out) {
        if (state == ESC && nowMs - escAt >= ESC_TIMEOUT_MS) {
            state = NORMAL;
            out.push_back(InputEvent(InputType::BACK));
        }
    }

private:
    enum State { NORMAL, ESC, CSI };
    State state = NORMAL;
    uint32_t escAt = 0;
    bool lastWasCR = false;
};
