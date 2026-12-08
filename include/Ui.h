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

// Telas do e-paper (960x540) e estado de navegação (página atual + item selecionado)
class Ui {
public:
    Ui(TaskManager &t, NoteManager &n, EventManager &e) : tasks(t), notes(n), events(e) {}

    bool begin() {
        fb = (uint8_t *)ps_calloc(1, EPD_WIDTH * EPD_HEIGHT / 2);
        if (!fb) return false;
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
        memset(fb, 0xFF, EPD_WIDTH * EPD_HEIGHT / 2);
        drawHeader(today);
        switch (current) {
            case PAGE_SUMMARY: drawSummary(today); break;
            case PAGE_TASKS:   drawTaskPage(); break;
            case PAGE_NOTES:   drawNotePage(); break;
            case PAGE_EVENTS:  drawEventPage(today); break;
            default: break;
        }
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
    uint8_t *fb = nullptr;
    Page current = PAGE_SUMMARY;
    int cursor[PAGE_COUNT] = {0, 0, 0, 0};

    const GFXfont *FONT = &FiraSans;  // FiraSans tem acentos (Latin-1)
    static const int MARGIN = 20;
    static const int HEADER_H = 80;
    static const int LINE_H = 50;
    static const int LIST_TOP = 150;  // baseline da primeira linha das listas
    static const int ROWS = 8;        // linhas visíveis nas páginas de lista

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
    std::vector<std::string> wrapText(const std::string &text, int32_t maxW) const {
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
        for (char c : text) {
            if (c == ' ') { flushWord(); }
            else if (c == '\n') { flushWord(); lines.push_back(line); line.clear(); }
            else { word += c; }
        }
        flushWord();
        if (!line.empty()) lines.push_back(line);
        return lines;
    }

    void drawText(const std::string &s, int32_t x, int32_t y) {
        writeln(FONT, s.c_str(), &x, &y, fb);
    }

    void drawTextRight(const std::string &s, int32_t right, int32_t y) {
        drawText(s, right - textWidth(s), y);
    }

    // Marcador ▶ do item selecionado
    void drawCursor(int32_t y) {
        epd_fill_triangle(MARGIN, y - 30, MARGIN, y - 4, MARGIN + 16, y - 17, 0x00, fb);
    }

    // Primeiro item visível para manter o cursor na tela
    int scrollStart(int sel, int n) const {
        int start = sel - ROWS + 1;
        if (start < 0) start = 0;
        if (start > n - ROWS) start = std::max(0, n - ROWS);
        return start;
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
        static const char *names[] = {"Domingo", "Segunda", "Terça", "Quarta", "Quinta", "Sexta", "Sábado"};
        int y = d.year - (d.month < 3 ? 1 : 0);
        int w = (y + y / 4 - y / 100 + y / 400 + t[(d.month - 1) % 12] + d.day) % 7;
        return names[w];
    }

    // ---------- Partes da tela ----------
    void drawHeader(const SimpleDate &today) {
        static const char *pageNames[] = {"Resumo", "Tarefas", "Notas", "Eventos"};
        char buf[64];
        snprintf(buf, sizeof(buf), "%s, %02d/%02d/%04d", weekdayName(today), today.day, today.month, today.year);
        drawText(buf, MARGIN, 55);
        snprintf(buf, sizeof(buf), "%s  %d/%d", pageNames[current], current + 1, PAGE_COUNT);
        drawTextRight(buf, EPD_WIDTH - MARGIN, 55);
        epd_fill_rect(0, HEADER_H, EPD_WIDTH, 3, 0x00, fb);
    }

    void drawEmpty(const char *msg) {
        drawText(msg, MARGIN + 30, LIST_TOP);
    }

    // Página 1: as três listas lado a lado
    void drawSummary(const SimpleDate &today) {
        const int colW = EPD_WIDTH / 3;
        const int titleY = HEADER_H + 55;
        const int firstY = titleY + 65;
        const int maxW = colW - 2 * MARGIN;

        auto columnTitle = [&](int col, const char *title, size_t count) {
            char buf[48];
            snprintf(buf, sizeof(buf), "%s (%u)", title, (unsigned)count);
            drawText(buf, col * colW + MARGIN, titleY);
            epd_draw_hline(col * colW + MARGIN, titleY + 15, maxW, 0x80, fb);
        };
        epd_draw_vline(colW, HEADER_H + 15, EPD_HEIGHT - HEADER_H - 30, 0x80, fb);
        epd_draw_vline(2 * colW, HEADER_H + 15, EPD_HEIGHT - HEADER_H - 30, 0x80, fb);

        // Tarefas: pendentes primeiro
        columnTitle(0, "Tarefas", tasks.count());
        int y = firstY;
        std::vector<const Task *> ordered;
        for (const auto &t : tasks.getTasks()) if (!t.completed) ordered.push_back(&t);
        for (const auto &t : tasks.getTasks()) if (t.completed) ordered.push_back(&t);
        if (ordered.empty()) drawText("(vazia)", MARGIN, y);
        for (const Task *t : ordered) {
            if (y > EPD_HEIGHT - 10) break;
            drawText(fitText(std::string(t->completed ? "[x] " : "[  ] ") + t->title, maxW), MARGIN, y);
            y += LINE_H;
        }

        columnTitle(1, "Notas", notes.count());
        y = firstY;
        if (notes.getNotes().empty()) drawText("(vazia)", colW + MARGIN, y);
        for (const auto &n : notes.getNotes()) {
            if (y > EPD_HEIGHT - 10) break;
            drawText(fitText("• " + n.title, maxW), colW + MARGIN, y);
            y += LINE_H;
        }

        std::vector<DatedEvent> upcoming;
        for (const auto &de : sortedEvents(today)) if (de.first >= 0) upcoming.push_back(de);
        columnTitle(2, "Eventos", upcoming.size());
        y = firstY;
        const int x = 2 * colW + MARGIN, right = EPD_WIDTH - MARGIN;
        if (upcoming.empty()) drawText("(nenhum)", x, y);
        for (const auto &de : upcoming) {
            if (y > EPD_HEIGHT - 10) break;
            std::string when = daysLabel(de.first);
            int32_t whenW = textWidth(when);
            drawTextRight(when, right, y);
            drawText(fitText(std::string(de.second->annual ? "* " : "") + de.second->title, right - whenW - 15 - x), x, y);
            y += LINE_H;
        }
    }

    // Página 2: tarefas com cursor
    void drawTaskPage() {
        const auto &list = tasks.getTasks();
        if (list.empty()) { drawEmpty("Nenhuma tarefa. Use add-task no Serial."); return; }
        int sel = cursor[PAGE_TASKS];
        int start = scrollStart(sel, list.size());
        int y = LIST_TOP;
        for (int i = start; i < (int)list.size() && i < start + ROWS; i++, y += LINE_H) {
            const Task &t = list[i];
            if (i == sel) drawCursor(y);
            char prefix[24];
            snprintf(prefix, sizeof(prefix), "#%u  %s ", (unsigned)t.id, t.completed ? "[x]" : "[  ]");
            drawText(fitText(prefix + t.title, EPD_WIDTH - 2 * MARGIN - 40), MARGIN + 40, y);
        }
    }

    // Página 3: títulos à esquerda, conteúdo da nota selecionada à direita
    void drawNotePage() {
        const auto &list = notes.getNotes();
        if (list.empty()) { drawEmpty("Nenhuma nota. Use add-note no Serial."); return; }
        const int listW = 360;
        int sel = cursor[PAGE_NOTES];
        int start = scrollStart(sel, list.size());
        int y = LIST_TOP;
        for (int i = start; i < (int)list.size() && i < start + ROWS; i++, y += LINE_H) {
            if (i == sel) drawCursor(y);
            char prefix[16];
            snprintf(prefix, sizeof(prefix), "#%u  ", (unsigned)list[i].id);
            drawText(fitText(prefix + list[i].title, listW - MARGIN - 40), MARGIN + 40, y);
        }
        epd_draw_vline(listW, HEADER_H + 15, EPD_HEIGHT - HEADER_H - 30, 0x80, fb);

        const Note &n = list[sel];
        const int x = listW + MARGIN, maxW = EPD_WIDTH - x - MARGIN;
        y = LIST_TOP;
        drawText(fitText(n.title, maxW), x, y);
        epd_draw_hline(x, y + 15, maxW, 0x80, fb);
        y += LINE_H + 15;
        std::vector<std::string> lines = wrapText(n.content.empty() ? "(sem conteúdo)" : n.content, maxW);
        for (const auto &line : lines) {
            if (y > EPD_HEIGHT - 10) break;
            drawText(line, x, y);
            y += LINE_H;
        }
    }

    // Página 4: todos os eventos com data e dias restantes
    void drawEventPage(const SimpleDate &today) {
        std::vector<DatedEvent> list = sortedEvents(today);
        if (list.empty()) { drawEmpty("Nenhum evento. Use add-event/add-bday."); return; }
        int sel = cursor[PAGE_EVENTS];
        int start = scrollStart(sel, list.size());
        int y = LIST_TOP;
        const int right = EPD_WIDTH - MARGIN;
        for (int i = start; i < (int)list.size() && i < start + ROWS; i++, y += LINE_H) {
            const Event &e = *list[i].second;
            if (i == sel) drawCursor(y);
            std::string when = daysLabel(list[i].first);
            int32_t whenW = textWidth(when);
            drawTextRight(when, right, y);
            char prefix[40];
            snprintf(prefix, sizeof(prefix), "#%u  %s  %s", (unsigned)e.id,
                     dateLabel(e, today).c_str(), e.annual ? "* " : "");
            int x = MARGIN + 40;
            drawText(fitText(prefix + e.title, right - whenW - 20 - x), x, y);
        }
    }
};
