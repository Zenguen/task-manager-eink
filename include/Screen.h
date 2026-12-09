#pragma once
#include <string>
#include <vector>

// A tela em linhas de texto, já cortadas para caber (C++ puro).
// O ScreenManager monta; o Renderer (Ui.h) desenha. Spec: docs/specs/01-telas-e-entrada.md
enum class RowStyle { NORMAL, TITLE, MUTED };

struct Row {
    std::string left, right;  // texto à esquerda e alinhado à direita
    bool selected;            // cursor ▶
    RowStyle style;
    bool rightMuted;          // texto da direita em cinza (contextos da tarefa)

    Row(const std::string &l = "", const std::string &r = "", bool sel = false, RowStyle st = RowStyle::NORMAL)
        : left(l), right(r), selected(sel), style(st), rightMuted(false) {}

    bool operator==(const Row &o) const {
        return left == o.left && right == o.right && selected == o.selected && style == o.style &&
               rightMuted == o.rightMuted;
    }
    bool operator!=(const Row &o) const { return !(*this == o); }
};

struct Screen {
    // Índices das linhas
    static const int HEADER_1 = 0;
    static const int HEADER_2 = 1;
    static const int CONTENT_FIRST = 2;
    static const int CONTENT_ROWS = 15;
    static const int FOOTER = CONTENT_FIRST + CONTENT_ROWS;  // 17
    static const int ROW_COUNT = FOOTER + 1;                // 18

    // Geometria em retrato (540 x 960). Tudo par: a área parcial na tela física precisa de largura par.
    static const int WIDTH = 540;
    static const int ROW_H = 50;
    static const int MARGIN = 20;
    static const int INDENT = 40;  // espaço do cursor ▶
    static const int GAP = 20;     // entre o texto da esquerda e o da direita
    static const int HEADER_TEXT_W = WIDTH - 2 * MARGIN;            // 500
    static const int CONTENT_TEXT_W = WIDTH - 2 * MARGIN - INDENT;  // 460

    static int rowTop(int i) {
        if (i < CONTENT_FIRST) return i * ROW_H;                                     // 0, 50
        if (i < FOOTER) return 110 + (i - CONTENT_FIRST) * ROW_H;                    // 110 .. 810
        return 870;                                                                  // rodapé
    }

    int state;  // estado do ScreenManager; mudar de estado pede atualização completa
    std::vector<Row> rows;

    Screen() : state(-1), rows(ROW_COUNT) {}
    Row &content(int i) { return rows[CONTENT_FIRST + i]; }
    const Row &content(int i) const { return rows[CONTENT_FIRST + i]; }
};

// Linhas que mudaram entre duas telas
inline std::vector<int> diffRows(const Screen &a, const Screen &b) {
    std::vector<int> changed;
    for (int i = 0; i < Screen::ROW_COUNT; i++)
        if (a.rows[i] != b.rows[i]) changed.push_back(i);
    return changed;
}

// Decide entre atualização completa e parcial
class RefreshPolicy {
public:
    static const int MAX_PARTIAL_ROWS = 8;      // mais que isso: completa
    static const int FULL_EVERY_N_PARTIALS = 20;  // limpa os fantasmas do e-ink

    struct Decision {
        bool full;
        // Só o cursor ▶ mudou (e, no máximo, o texto da direita da linha 2 do cabeçalho, "2 de 5"):
        // basta a coluna do cursor nas linhas em `rows` e, se headerRight, o canto direito da linha 2 (spec 07)
        bool cursorOnly;
        bool headerRight;
        std::vector<int> rows;  // linhas a redesenhar (vazio + !full = nada a fazer)
        Decision() : full(false), cursorOnly(false), headerRight(false) {}
    };

    // As linhas mudadas diferem só no cursor (ou na direita da linha 2 do cabeçalho)? Tira HEADER_2 de rows.
    static bool onlyCursor(const Screen &a, const Screen &b, Decision &d) {
        std::vector<int> cursorRows;
        for (size_t i = 0; i < d.rows.size(); i++) {
            const int r = d.rows[i];
            Row x = a.rows[r];
            if (r == Screen::HEADER_2) {
                x.right = b.rows[r].right;
                if (x != b.rows[r]) return false;
                d.headerRight = true;
                continue;
            }
            x.selected = b.rows[r].selected;
            if (x != b.rows[r]) return false;
            cursorRows.push_back(r);
        }
        if (cursorRows.empty()) { d.headerRight = false; return false; }  // só o cabeçalho: parcial normal
        d.rows = cursorRows;
        return true;
    }

    Decision decide(const Screen &next, bool forceFull = false) {
        Decision d;
        d.full = forceFull || !hasPrev || next.state != prev.state;
        if (!d.full) {
            d.rows = diffRows(prev, next);
            if (d.rows.empty()) return d;
            if (onlyCursor(prev, next, d)) {  // área pequena: não conta para a completa periódica
                d.cursorOnly = true;
                prev = next;
                return d;
            }
            if ((int)d.rows.size() > MAX_PARTIAL_ROWS || partials >= FULL_EVERY_N_PARTIALS) d.full = true;
        }
        if (d.full) {
            d.rows.clear();
            partials = 0;
        } else {
            partials++;
        }
        prev = next;
        hasPrev = true;
        return d;
    }

    int partialsSinceFull() const { return partials; }

private:
    Screen prev;
    bool hasPrev = false;
    int partials = 0;
};

// Agrupa linhas em faixas contínuas na tela: [primeira, última]
// Primeira e última linha da lista (ordenada, não vazia). A parcial redesenha esse intervalo
// numa faixa só: em retrato toda faixa cobre as 540 linhas físicas, então o tempo não depende
// da altura e duas faixas custam o dobro de uma (medido na placa).
inline std::pair<int, int> rowSpan(const std::vector<int> &rows) {
    return std::make_pair(rows.front(), rows.back());
}
