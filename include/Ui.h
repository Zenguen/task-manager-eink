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
// Na atualização parcial, uma faixa horizontal em retrato vira uma faixa vertical na tela física:
// ela é copiada para um buffer pequeno e enviada com epd_clear_area + epd_draw_grayscale_image.
// Spec: docs/specs/01-telas-e-entrada.md
class Renderer {
public:
    static const int W = EPD_HEIGHT;  // 540: largura lógica (retrato)
    static const int H = EPD_WIDTH;   // 960: altura lógica (retrato)
    static const int MAX_BAND_H = 480;  // faixa parcial mais alta; acima disso, atualização completa

    bool begin() {
        const size_t size = EPD_WIDTH * EPD_HEIGHT / 2;
        fb = (uint8_t *)ps_calloc(1, size);
        strip = (uint8_t *)ps_calloc(1, size);
        part = (uint8_t *)ps_calloc(1, EPD_HEIGHT * MAX_BAND_H / 2);  // ~130 KB
        if (!fb || !strip || !part) return false;
        memset(fb, 0xFF, size);
        epd_init();
        return true;
    }

    const TextMeasurer &measurer() const { return font; }

    void draw(const Screen &s, const RefreshPolicy::Decision &d) {
        if (d.full) { drawFull(s); return; }
        if (d.rows.empty()) return;
        std::vector<std::pair<int, int> > bands = rowBands(d.rows);
        for (size_t i = 0; i < bands.size(); i++) {
            int y0 = Screen::rowTop(bands[i].first), y1 = Screen::rowTop(bands[i].second) + Screen::ROW_H;
            if (y1 - y0 > MAX_BAND_H) { drawFull(s); return; }
        }
        uint32_t t0 = millis();
        epd_poweron();
        for (size_t i = 0; i < bands.size(); i++) drawBand(s, bands[i].first, bands[i].second);
        epd_poweroff();
        Serial.printf("[EPD] Parcial: %u linha(s) em %u faixa(s), %lu ms\n", (unsigned)d.rows.size(),
                      (unsigned)bands.size(), (unsigned long)(millis() - t0));
    }

private:
    uint8_t *fb = nullptr;     // framebuffer físico (paisagem)
    uint8_t *strip = nullptr;  // faixa da tela retrato sendo desenhada
    uint8_t *part = nullptr;   // retângulo da atualização parcial, já no formato da área
    int32_t oy = 0;            // y (retrato) do topo da faixa atual
    int32_t bandH = 0;         // altura da faixa atual
    FontMeasurer font;

    static const uint8_t MUTED_COLOR = 7;  // cinza médio (0 = preto, 15 = branco)

    // ---------- Completa ----------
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

    // ---------- Parcial: linhas first..last (contínuas) ----------
    void drawBand(const Screen &s, int first, int last) {
        oy = Screen::rowTop(first);
        bandH = Screen::rowTop(last) + Screen::ROW_H - oy;
        memset(strip, 0xFF, bandH * EPD_WIDTH / 2);
        for (int i = first; i <= last; i++) drawRow(s, i);
        drawDecorations();  // réguas que caem dentro da faixa (entre o cabeçalho e o conteúdo, por exemplo)
        rotateStripInto(oy, bandH);

        // A faixa [oy, oy+bandH) em retrato é a coluna [x, x+bandH) da tela física, com 540 de altura
#if PORTRAIT_ROTATION == 270
        int32_t x = EPD_WIDTH - (oy + bandH);
#else
        int32_t x = oy;
#endif
        const int rowBytes = bandH / 2;  // x e bandH são pares (Screen::rowTop)
        for (int r = 0; r < EPD_HEIGHT; r++) memcpy(part + r * rowBytes, fb + r * (EPD_WIDTH / 2) + x / 2, rowBytes);
        Rect_t area;
        area.x = x;
        area.y = 0;
        area.width = bandH;
        area.height = EPD_HEIGHT;
        epd_clear_area(area);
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
        if (!r.right.empty()) text(r.right, W - Screen::MARGIN - font.width(r.right), baseline, color);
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
