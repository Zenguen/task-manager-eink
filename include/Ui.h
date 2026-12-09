#pragma once
#include <Arduino.h>
#include <algorithm>
#include <string>
#include <vector>

#include "epd_driver.h"
#include "firasans.h"

#include "Screen.h"
#include "TextLayout.h"

// Rotação da tela em modo retrato. Se a imagem aparecer de cabeça para baixo
// para o jeito que você segura a placa, troque por 270.
#ifndef PORTRAIT_ROTATION
#define PORTRAIT_ROTATION 90
#endif

// Ciclos de limpeza na atualização parcial (a completa usa os 4 da biblioteca). Menos ciclos =
// mais rápido, mas pode deixar fantasmas. Se aparecerem, troque por 4.
#ifndef PARTIAL_CLEAR_CYCLES
#define PARTIAL_CLEAR_CYCLES 2
#endif

// Largura do texto na fonte FiraSans (a única com acentos)
class FontMeasurer : public TextMeasurer {
public:
    int width(const std::string &s) const override {
        if (s.empty()) return 0;
        int32_t x = 0, y = 0, x1, y1, w, h;
        get_text_bounds(&FiraSans, s.c_str(), &x, &y, &x1, &y1, &w, &h, nullptr);
        return w;
    }
};

// Desenha uma Screen no e-paper em modo RETRATO (540 x 960), completa ou só as linhas que mudaram.
//
// A biblioteca da LilyGo só desenha em paisagem (960 x 540). Por isso a tela retrato é desenhada
// em faixas de até 540 px de altura num buffer auxiliar (as funções da biblioteca recortam o que
// sai da área) e cada faixa é girada 90° para o framebuffer real.
// Na atualização parcial, uma faixa horizontal em retrato vira uma faixa vertical na tela física,
// com as 540 linhas físicas: o tempo não depende da altura, então tudo vai numa faixa só.
// Spec: docs/specs/01-telas-e-entrada.md
class Renderer {
public:
    static const int W = EPD_HEIGHT;  // 540: largura lógica (retrato)
    static const int H = EPD_WIDTH;   // 960: altura lógica (retrato)

    bool begin() {
        const size_t size = EPD_WIDTH * EPD_HEIGHT / 2;
        fb = (uint8_t *)ps_calloc(1, size);
        strip = (uint8_t *)ps_calloc(1, size);
        part = (uint8_t *)ps_calloc(1, size);  // faixa parcial, de qualquer altura
        if (!fb || !strip || !part) return false;
        memset(fb, 0xFF, size);
        epd_init();
        return true;
    }

    const TextMeasurer &measurer() const { return font; }

    // Diagnóstico de riscos na tela ("teste-tela"). Cada padrão fica 5 s.
    // 1 e 2 vão direto para a tela física, sem a rotação do nosso código: um risco que aparece
    // neles é da tela/placa (ou da biblioteca). 3 passa pela rotação: um risco só nele é do nosso código.
    // Depois disso o framebuffer é refeito pela próxima atualização completa.
    void screenTest() {
        const size_t size = EPD_WIDTH * EPD_HEIGHT / 2;
        Serial.println("[TESTE] 1/3: preto, direto na tela (sem rotacao). Procure riscos brancos.");
        memset(fb, 0x00, size);
        pushFull();
        delay(5000);
        Serial.println("[TESTE] 2/3: cinza medio, direto na tela (sem rotacao).");
        memset(fb, 0x77, size);
        pushFull();
        delay(5000);
        Serial.println("[TESTE] 3/3: preto passando pela rotacao do retrato.");
        for (oy = 0; oy < H; oy += EPD_HEIGHT) {
            bandH = std::min(EPD_HEIGHT, H - oy);
            memset(strip, 0x00, size);
            rotateStripInto(oy, bandH);
        }
        pushFull();
        delay(5000);
        Serial.println("[TESTE] Fim. Risco em 1 e 2 = tela/placa. Risco so em 3 = software.");
    }

    void draw(const Screen &s, const RefreshPolicy::Decision &d) {
        if (d.full) {
            drawFull(s);
            lastHeaderRightW = font.width(s.rows[Screen::HEADER_2].right);
            return;
        }
        if (d.rows.empty()) return;
        std::pair<int, int> span = rowSpan(d.rows);
        uint32_t t0 = millis();
        if (d.cursorOnly) {
            renderRows(s, span.first, span.second);
            int hx0 = W;
            if (d.headerRight) {  // canto direito da linha 2 do cabeçalho ("2 de 5"), do maior texto entre o velho e o novo
                const int rw = std::max(lastHeaderRightW, font.width(s.rows[Screen::HEADER_2].right));
                hx0 = std::max(0, (W - Screen::MARGIN - rw - 4) & ~1);
                renderRows(s, Screen::HEADER_2, Screen::HEADER_2);
            }
            epd_poweron();
            pushArea(span.first, span.second, CURSOR_X0, CURSOR_X1);
            if (d.headerRight) pushArea(Screen::HEADER_2, Screen::HEADER_2, hx0, W);
            epd_poweroff();
            lastHeaderRightW = font.width(s.rows[Screen::HEADER_2].right);
            Serial.printf("[EPD] Cursor: linhas %d a %d, %lu ms\n", span.first, span.second, (unsigned long)(millis() - t0));
            return;
        }
        epd_poweron();
        drawBand(s, span.first, span.second);
        epd_poweroff();
        lastHeaderRightW = font.width(s.rows[Screen::HEADER_2].right);
        Serial.printf("[EPD] Parcial: %u linha(s) mudada(s), linhas %d a %d, %lu ms\n", (unsigned)d.rows.size(),
                      span.first, span.second, (unsigned long)(millis() - t0));
    }

private:
    uint8_t *fb = nullptr;     // framebuffer físico (paisagem)
    uint8_t *strip = nullptr;  // faixa da tela retrato sendo desenhada
    uint8_t *part = nullptr;   // retângulo da atualização parcial, já no formato da área
    int32_t oy = 0;            // y (retrato) do topo da faixa atual
    int32_t bandH = 0;         // altura da faixa atual
    FontMeasurer font;

    static const uint8_t MUTED_COLOR = 7;  // cinza médio (0 = preto, 15 = branco)

    void pushFull() {
        epd_poweron();
        epd_clear();
        epd_draw_grayscale_image(epd_full_screen(), fb);
        epd_poweroff();
    }

    // ---------- Completa ----------
    int lastHeaderRightW = 0;  // largura do "2 de 5" desenhado por último

    void drawFull(const Screen &s) {
        uint32_t t0 = millis();
        for (oy = 0; oy < H; oy += EPD_HEIGHT) {
            bandH = std::min(EPD_HEIGHT, H - oy);
            memset(strip, 0xFF, EPD_WIDTH * EPD_HEIGHT / 2);
            for (int i = 0; i < Screen::ROW_COUNT; i++) drawRow(s, i);
            drawDecorations();
            rotateStripInto(oy, bandH);
        }
        epd_poweron();
        epd_clear();
        epd_draw_grayscale_image(epd_full_screen(), fb);
        epd_poweroff();
        Serial.printf("[EPD] Completa: %lu ms\n", (unsigned long)(millis() - t0));
    }

    // ---------- Parcial: linhas first..last numa faixa só ----------
    void drawBand(const Screen &s, int first, int last) {
        renderRows(s, first, last);
        pushArea(first, last, 0, W);
    }

    // Coluna do cursor ▶ em retrato (x), com folga; largura par
    static const int CURSOR_X0 = Screen::MARGIN - 4;   // 16
    static const int CURSOR_X1 = Screen::MARGIN + 20;  // 40

    // Desenha as linhas first..last no buffer retrato e gira para o framebuffer físico
    void renderRows(const Screen &s, int first, int last) {
        const int32_t y0 = Screen::rowTop(first), y1 = Screen::rowTop(last) + Screen::ROW_H;
        // O buffer strip tem no máximo 540 linhas retrato: faixas mais altas são desenhadas em partes
        for (oy = y0; oy < y1; oy += EPD_HEIGHT) {
            bandH = std::min<int32_t>(EPD_HEIGHT, y1 - oy);
            memset(strip, 0xFF, EPD_WIDTH * EPD_HEIGHT / 2);
            for (int i = first; i <= last; i++) drawRow(s, i);
            drawDecorations();  // réguas que caem dentro da faixa (entre o cabeçalho e o conteúdo, por exemplo)
            rotateStripInto(oy, bandH);
        }
    }

    // Manda para a tela o retângulo retrato [x0, x1) x [linhas first..last].
    // Na tela física: colunas [x, x+h) (de rowTop) e linhas físicas só do intervalo x0..x1 em retrato.
    // As linhas físicas fora da área são puladas rápido pela biblioteca, então área estreita = rápido.
    void pushArea(int first, int last, int x0, int x1) {
        const int32_t y0 = Screen::rowTop(first), y1 = Screen::rowTop(last) + Screen::ROW_H;
        const int32_t h = y1 - y0;
#if PORTRAIT_ROTATION == 270
        int32_t x = EPD_WIDTH - y1;
        int32_t py = x0;  // linha física = x retrato
#else
        int32_t x = y0;
        int32_t py = EPD_HEIGHT - x1;  // linha física = 539 - x retrato
#endif
        const int32_t ph = x1 - x0;
        const int rowBytes = h / 2;  // x e h são pares (Screen::rowTop)
        for (int r = 0; r < ph; r++) memcpy(part + r * rowBytes, fb + (py + r) * (EPD_WIDTH / 2) + x / 2, rowBytes);
        Rect_t area;
        area.x = x;
        area.y = py;
        area.width = h;
        area.height = ph;
        epd_clear_area_cycles(area, PARTIAL_CLEAR_CYCLES, 50);
        epd_draw_grayscale_image(area, part);
    }

    // ---------- Linhas ----------
    void drawRow(const Screen &s, int i) {
        const Row &r = s.rows[i];
        const int top = Screen::rowTop(i);
        const int baseline = top + 38;  // FiraSans: ascender 39, descender 12, linha de 50
        const bool content = i >= Screen::CONTENT_FIRST && i < Screen::FOOTER;
        const int x = content ? Screen::MARGIN + Screen::INDENT : Screen::MARGIN;
        const uint8_t color = r.style == RowStyle::MUTED ? MUTED_COLOR : 0;

        if (r.selected) drawCursor(top);
        if (!r.left.empty()) text(r.left, x, baseline, color);
        if (!r.right.empty())
            text(r.right, W - Screen::MARGIN - font.width(r.right), baseline, r.rightMuted ? MUTED_COLOR : color);
        if (r.style == RowStyle::TITLE) hline(x, top + Screen::ROW_H - 4, W - Screen::MARGIN - x, 0x80);
    }

    void drawDecorations() {
        fillRect(0, 102, W, 3, 0x00);                                    // abaixo do cabeçalho
        hline(Screen::MARGIN, 865, W - 2 * Screen::MARGIN, 0x80);        // acima do rodapé
    }

    // ---------- Rotação ----------
    static inline uint8_t getPx(const uint8_t *buf, int x, int y) {
        uint8_t b = buf[y * (EPD_WIDTH / 2) + x / 2];
        return (x & 1) ? (b >> 4) : (b & 0x0F);
    }
    static inline void setPx(uint8_t *buf, int x, int y, uint8_t v) {
        uint8_t &b = buf[y * (EPD_WIDTH / 2) + x / 2];
        b = (x & 1) ? ((b & 0x0F) | (v << 4)) : ((b & 0xF0) | v);
    }

    // Copia a faixa (x: 0..W-1, y: 0..rows-1, deslocada em yOffset) girada para o framebuffer
    void rotateStripInto(int yOffset, int rows) {
        for (int y = 0; y < rows; y++) {
            int Y = y + yOffset;  // linha na tela retrato
            for (int X = 0; X < W; X++) {
                uint8_t v = getPx(strip, X, y);
#if PORTRAIT_ROTATION == 270
                setPx(fb, EPD_WIDTH - 1 - Y, X, v);
#else
                setPx(fb, Y, EPD_HEIGHT - 1 - X, v);
#endif
            }
        }
    }

    // ---------- Primitivas em coordenadas retrato (recortadas à faixa atual) ----------
    bool inBand(int32_t y0, int32_t y1) const { return y1 > oy && y0 < oy + bandH; }

    void text(const std::string &s, int32_t x, int32_t baseline, uint8_t color) {
        if (!inBand(baseline - 40, baseline + 12)) return;
        int32_t yy = baseline - oy;
        FontProperties props = {};
        props.fg_color = color;
        props.bg_color = 15;
        write_mode(&FiraSans, s.c_str(), &x, &yy, strip, BLACK_ON_WHITE, &props);
    }
    void hline(int32_t x, int32_t y, int32_t len, uint8_t c) {
        if (inBand(y, y + 1)) epd_draw_hline(x, y - oy, len, c, strip);
    }
    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t c) {
        if (inBand(y, y + h)) epd_fill_rect(x, y - oy, w, h, c, strip);
    }
    void drawCursor(int32_t top) {  // marcador ▶ do item selecionado
        int32_t y = top - oy;
        epd_fill_triangle(Screen::MARGIN, y + 12, Screen::MARGIN, y + 38, Screen::MARGIN + 16, y + 25, 0x00, strip);
    }
};
