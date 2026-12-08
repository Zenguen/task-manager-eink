#pragma once
#include <Arduino.h>
#include <algorithm>
#include <string>
#include <vector>

#include "epd_driver.h"
#include "firasans.h"

#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"

enum Page { PAGE_SUMMARY, PAGE_TASKS, PAGE_NOTES, PAGE_EVENTS, PAGE_COUNT };

// Rotação da tela em modo retrato. Se a imagem aparecer de cabeça para baixo
// para o jeito que você segura a placa, troque por 270.
#ifndef PORTRAIT_ROTATION
#define PORTRAIT_ROTATION 90
#endif

// Telas do e-paper em modo RETRATO (540 x 960) e estado de navegação.
//
// A biblioteca da LilyGo só desenha em paisagem (960 x 540). Por isso a tela
// retrato é desenhada em duas faixas de até 540 px de altura num buffer
// auxiliar (as funções da biblioteca recortam o que sai da área) e cada faixa
// é girada 90° para o framebuffer real.
class Ui {
public:
    static const int W = EPD_HEIGHT;  // 540: largura lógica (retrato)
    static const int H = EPD_WIDTH;   // 960: altura lógica (retrato)

    Ui(TaskManager &t, NoteManager &n, EventManager &e) : tasks(t), notes(n), events(e) {}

    bool begin() {
        const size_t size = EPD_WIDTH * EPD_HEIGHT / 2;
        fb = (uint8_t *)ps_calloc(1, size);
        strip = (uint8_t *)ps_calloc(1, size);
        if (!fb || !strip) return false;
        epd_init();
        return true;
    }

    // ---------- Navegação ----------
    Page page() const { return current; }
    void setPage(int p) { current = static_cast<Page>(((p % PAGE_COUNT) + PAGE_COUNT) % PAGE_COUNT); }
    void nextPage() { setPage(current + 1); }

    void nextItem() { moveCursor(+1); }
    void prevItem() { moveCursor(-1); }

    // Ação no item selecionado. Retorna true se alterou dados.
    bool action() {
        if (current == PAGE_TASKS && !tasks.getTasks().empty()) {
            return tasks.toggleTask(tasks.getTasks()[cursor[PAGE_TASKS]].id);
        }
        return false;
    }

    // ---------- Desenho ----------
    void render(const SimpleDate &today) {
        clampCursors();
        // Desenha a tela retrato em faixas de EPD_HEIGHT linhas e gira cada uma
        for (oy = 0; oy < H; oy += EPD_HEIGHT) {
            memset(strip, 0xFF, EPD_WIDTH * EPD_HEIGHT / 2);
            drawPage(today);
            rotateStripInto(oy, std::min(EPD_HEIGHT, H - oy));
        }
        oy = 0;
        epd_poweron();
        epd_clear();
        epd_draw_grayscale_image(epd_full_screen(), fb);
        epd_poweroff();
    }

    // Eventos ordenados: próximos primeiro (mais perto -> mais longe), depois os que já passaram
    typedef std::pair<long, const Event *> DatedEvent;
    std::vector<DatedEvent> sortedEvents(const SimpleDate &today) const {
        std::vector<DatedEvent> list;
        for (const auto &e : events.getEvents()) list.push_back({EventManager::daysUntil(e, today), &e});
        std::sort(list.begin(), list.end(), [](const DatedEvent &a, const DatedEvent &b) {
            bool fa = a.first >= 0, fb = b.first >= 0;
            if (fa != fb) return fa;
            return fa ? a.first < b.first : a.first > b.first;
        });
        return list;
    }

private:
    TaskManager &tasks;
    NoteManager &notes;
    EventManager &events;
    uint8_t *fb = nullptr;     // framebuffer físico (paisagem)
    uint8_t *strip = nullptr;  // faixa da tela retrato sendo desenhada
    int32_t oy = 0;            // deslocamento vertical da faixa atual
    Page current = PAGE_SUMMARY;
    int cursor[PAGE_COUNT] = {0, 0, 0, 0};

    const GFXfont *FONT = &FiraSans;  // FiraSans tem acentos (Latin-1)
    static const int MARGIN = 20;
    static const int HEADER_H = 80;
    static const int LINE_H = 50;
    static const int LIST_TOP = 150;  // baseline da primeira linha das listas
    static const int INDENT = 40;     // espaço do marcador ▶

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

    // ---------- Primitivas em coordenadas retrato ----------
    void text(const std::string &s, int32_t x, int32_t y) {
        int32_t yy = y - oy;
        if (yy < -LINE_H || yy > EPD_HEIGHT + LINE_H) return;
        writeln(FONT, s.c_str(), &x, &yy, strip);
    }
    void textRight(const std::string &s, int32_t right, int32_t y) { text(s, right - textWidth(s), y); }
    void hline(int32_t x, int32_t y, int32_t len, uint8_t c) { epd_draw_hline(x, y - oy, len, c, strip); }
    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint8_t c) { epd_fill_rect(x, y - oy, w, h, c, strip); }
    void drawCursor(int32_t y) {  // marcador ▶ do item selecionado
        epd_fill_triangle(MARGIN, y - 30 - oy, MARGIN, y - 4 - oy, MARGIN + 16, y - 17 - oy, 0x00, strip);
    }

    // ---------- Navegação (interno) ----------
    int itemCount(Page p) const {
        switch (p) {
            case PAGE_TASKS:  return tasks.getTasks().size();
            case PAGE_NOTES:  return notes.getNotes().size();
            case PAGE_EVENTS: return events.getEvents().size();
            default: return 0;
        }
    }

    void moveCursor(int delta) {
        int n = itemCount(current);
        if (n == 0) return;
        cursor[current] = ((cursor[current] + delta) % n + n) % n;
    }

    void clampCursors() {
        for (int p = 0; p < PAGE_COUNT; p++) {
            int n = itemCount(static_cast<Page>(p));
            if (cursor[p] >= n) cursor[p] = n > 0 ? n - 1 : 0;
        }
    }

    // Primeiro item visível para manter o cursor na tela
    static int scrollStart(int sel, int n, int rows) {
        int start = sel - rows + 1;
        if (start < 0) start = 0;
        if (start > n - rows) start = std::max(0, n - rows);
        return start;
    }

    // ---------- Texto ----------
    int32_t textWidth(const std::string &s) const {
        if (s.empty()) return 0;
        int32_t x = 0, y = 0, x1, y1, w, h;
        get_text_bounds(FONT, s.c_str(), &x, &y, &x1, &y1, &w, &h, nullptr);
        return w;
    }

    static void popCodePoint(std::string &s) {
        do { s.pop_back(); } while (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0x80);
        if (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0xC0) s.pop_back();
    }

    // Corta o texto (respeitando UTF-8) e adiciona "..." até caber em maxW pixels
    std::string fitText(std::string s, int32_t maxW) const {
        if (textWidth(s) <= maxW) return s;
        while (!s.empty()) {
            popCodePoint(s);
            if (textWidth(s + "...") <= maxW) return s + "...";
        }
        return "...";
    }

    // Quebra o texto em linhas que caibam em maxW pixels
    std::vector<std::string> wrapText(const std::string &str, int32_t maxW) const {
        std::vector<std::string> lines;
        std::string line, word;
        auto flushWord = [&]() {
            if (word.empty()) return;
            std::string candidate = line.empty() ? word : line + " " + word;
            if (textWidth(candidate) <= maxW) {
                line = candidate;
            } else {
                if (!line.empty()) lines.push_back(line);
                line = fitText(word, maxW);
            }
            word.clear();
        };
        for (char c : str) {
            if (c == ' ') { flushWord(); }
            else if (c == '\n') { flushWord(); lines.push_back(line); line.clear(); }
            else { word += c; }
        }
        flushWord();
        if (!line.empty()) lines.push_back(line);
        return lines;
    }

    static std::string daysLabel(long days) {
        if (days < 0) return "passou";
        if (days == 0) return "hoje";
        if (days == 1) return "amanhã";
        return std::to_string(days) + " d";
    }

    static std::string dateLabel(const Event &e, const SimpleDate &today) {
        char buf[16];
        int year = e.targetDate.year;
        if (e.annual) year = today.year + ((today.month * 100 + today.day) > (e.targetDate.month * 100 + e.targetDate.day) ? 1 : 0);
        snprintf(buf, sizeof(buf), "%02d/%02d/%04d", e.targetDate.day, e.targetDate.month, year);
        return buf;
    }

    static const char *weekdayName(const SimpleDate &d) {
        static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
        static const char *names[] = {"Dom", "Seg", "Ter", "Qua", "Qui", "Sex", "Sáb"};
        int y = d.year - (d.month < 3 ? 1 : 0);
        int w = (y + y / 4 - y / 100 + y / 400 + t[(d.month - 1) % 12] + d.day) % 7;
        return names[w];
    }

    // ---------- Páginas ----------
    void drawPage(const SimpleDate &today) {
        drawHeader(today);
        switch (current) {
            case PAGE_SUMMARY: drawSummary(today); break;
            case PAGE_TASKS:   drawTaskPage(); break;
            case PAGE_NOTES:   drawNotePage(); break;
            case PAGE_EVENTS:  drawEventPage(today); break;
            default: break;
        }
    }

    void drawHeader(const SimpleDate &today) {
        static const char *pageNames[] = {"Resumo", "Tarefas", "Notas", "Eventos"};
        char buf[48];
        snprintf(buf, sizeof(buf), "%s  %d/%d", pageNames[current], current + 1, PAGE_COUNT);
        std::string pageLabel = buf;
        int32_t labelW = textWidth(pageLabel);
        textRight(pageLabel, W - MARGIN, 55);

        snprintf(buf, sizeof(buf), "%s %02d/%02d/%04d", weekdayName(today), today.day, today.month, today.year);
        text(fitText(buf, W - 2 * MARGIN - labelW - 20), MARGIN, 55);
        fillRect(0, HEADER_H, W, 3, 0x00);
    }

    void drawEmpty(const char *line1, const char *line2) {
        text(line1, MARGIN, LIST_TOP);
        text(line2, MARGIN, LIST_TOP + LINE_H);
    }

    // Página 1: as três listas empilhadas
    void drawSummary(const SimpleDate &today) {
        const int sectionH = (H - HEADER_H) / 3;  // ~293 px por seção
        const int rows = 4;
        const int maxW = W - 2 * MARGIN;

        auto sectionTitle = [&](int idx, const char *title, size_t count) -> int {
            int top = HEADER_H + idx * sectionH;
            char buf[48];
            snprintf(buf, sizeof(buf), "%s (%u)", title, (unsigned)count);
            text(buf, MARGIN, top + 55);
            hline(MARGIN, top + 70, maxW, 0x80);
            return top + 120;  // baseline do primeiro item
        };

        // Tarefas: pendentes primeiro
        int y = sectionTitle(0, "Tarefas", tasks.count());
        std::vector<const Task *> ordered;
        for (const auto &t : tasks.getTasks()) if (!t.completed) ordered.push_back(&t);
        for (const auto &t : tasks.getTasks()) if (t.completed) ordered.push_back(&t);
        if (ordered.empty()) text("(vazia)", MARGIN, y);
        for (int i = 0; i < (int)ordered.size() && i < rows; i++, y += LINE_H) {
            text(fitText(std::string(ordered[i]->completed ? "[x] " : "[  ] ") + ordered[i]->title, maxW), MARGIN, y);
        }

        y = sectionTitle(1, "Notas", notes.count());
        const auto &nl = notes.getNotes();
        if (nl.empty()) text("(vazia)", MARGIN, y);
        for (int i = 0; i < (int)nl.size() && i < rows; i++, y += LINE_H) {
            text(fitText("• " + nl[i].title, maxW), MARGIN, y);
        }

        std::vector<DatedEvent> upcoming;
        for (const auto &de : sortedEvents(today)) if (de.first >= 0) upcoming.push_back(de);
        y = sectionTitle(2, "Eventos", upcoming.size());
        if (upcoming.empty()) text("(nenhum)", MARGIN, y);
        for (int i = 0; i < (int)upcoming.size() && i < rows; i++, y += LINE_H) {
            std::string when = daysLabel(upcoming[i].first);
            int32_t whenW = textWidth(when);
            textRight(when, W - MARGIN, y);
            const Event *e = upcoming[i].second;
            text(fitText(std::string(e->annual ? "* " : "") + e->title, maxW - whenW - 15), MARGIN, y);
        }
    }

    // Página 2: tarefas com cursor
    void drawTaskPage() {
        const auto &list = tasks.getTasks();
        if (list.empty()) { drawEmpty("Nenhuma tarefa.", "Use add-task no Serial."); return; }
        const int rows = (H - LIST_TOP - 20) / LINE_H + 1;  // 16
        int sel = cursor[PAGE_TASKS];
        int start = scrollStart(sel, list.size(), rows);
        int y = LIST_TOP;
        for (int i = start; i < (int)list.size() && i < start + rows; i++, y += LINE_H) {
            const Task &t = list[i];
            if (i == sel) drawCursor(y);
            char prefix[24];
            snprintf(prefix, sizeof(prefix), "#%u %s ", (unsigned)t.id, t.completed ? "[x]" : "[  ]");
            text(fitText(prefix + t.title, W - MARGIN - INDENT - MARGIN), MARGIN + INDENT, y);
        }
    }

    // Página 3: títulos em cima, conteúdo da nota selecionada embaixo
    void drawNotePage() {
        const auto &list = notes.getNotes();
        if (list.empty()) { drawEmpty("Nenhuma nota.", "Use add-note no Serial."); return; }
        const int rows = 6;
        int sel = cursor[PAGE_NOTES];
        int start = scrollStart(sel, list.size(), rows);
        int y = LIST_TOP;
        for (int i = start; i < (int)list.size() && i < start + rows; i++, y += LINE_H) {
            if (i == sel) drawCursor(y);
            char prefix[16];
            snprintf(prefix, sizeof(prefix), "#%u  ", (unsigned)list[i].id);
            text(fitText(prefix + list[i].title, W - MARGIN - INDENT - MARGIN), MARGIN + INDENT, y);
        }

        const int boxTop = LIST_TOP + rows * LINE_H - 10;  // 440
        fillRect(0, boxTop, W, 3, 0x00);

        const Note &n = list[sel];
        const int maxW = W - 2 * MARGIN;
        y = boxTop + 60;
        text(fitText(n.title, maxW), MARGIN, y);
        hline(MARGIN, y + 15, maxW, 0x80);
        y += LINE_H + 15;
        for (const auto &line : wrapText(n.content.empty() ? "(sem conteúdo)" : n.content, maxW)) {
            if (y > H - 10) break;
            text(line, MARGIN, y);
            y += LINE_H;
        }
    }

    // Página 4: cada evento em duas linhas (título + dias / data)
    void drawEventPage(const SimpleDate &today) {
        std::vector<DatedEvent> list = sortedEvents(today);
        if (list.empty()) { drawEmpty("Nenhum evento.", "Use add-event / add-bday."); return; }
        const int itemH = 2 * LINE_H + 10;
        const int rows = (H - LIST_TOP + LINE_H) / itemH;  // 7
        int sel = cursor[PAGE_EVENTS];
        int start = scrollStart(sel, list.size(), rows);
        int y = LIST_TOP;
        const int x = MARGIN + INDENT, right = W - MARGIN;
        for (int i = start; i < (int)list.size() && i < start + rows; i++, y += itemH) {
            const Event &e = *list[i].second;
            if (i == sel) drawCursor(y);
            std::string when = daysLabel(list[i].first);
            int32_t whenW = textWidth(when);
            textRight(when, right, y);
            char prefix[16];
            snprintf(prefix, sizeof(prefix), "#%u  ", (unsigned)e.id);
            text(fitText(prefix + e.title, right - whenW - 20 - x), x, y);
            text(dateLabel(e, today) + (e.annual ? "  · aniversário" : ""), x, y + LINE_H);
        }
    }
};
