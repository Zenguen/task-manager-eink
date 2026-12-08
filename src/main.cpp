#include <Arduino.h>
#include <Wire.h>
#include <algorithm>
#include <SensorPCF8563.hpp>

#include "epd_driver.h"
#include "firasans.h"
#include "utilities.h"

#include "StorageService.h"
#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"

#ifndef BOARD_HAS_PSRAM
#error "A T5-4.7 S3 precisa de PSRAM habilitada (-DBOARD_HAS_PSRAM)"
#endif

TaskManager taskMgr;
NoteManager noteMgr;
EventManager eventMgr;

SensorPCF8563 rtc;
bool rtcOnline = false;

uint8_t *framebuffer = nullptr;
const GFXfont *FONT = &FiraSans;  // FiraSans tem acentos (Latin-1); as Roboto12/18/32 não

// ==================== LAYOUT ====================
const int MARGIN      = 20;
const int HEADER_H    = 80;
const int COL_W       = EPD_WIDTH / 3;
const int LINE_H      = 50;   // advance_y da FiraSans
const int COL_TITLE_Y = HEADER_H + 55;
const int FIRST_ITEM_Y = COL_TITLE_Y + 65;

// ==================== DATA ====================
SimpleDate currentDate() {
    if (rtcOnline) {
        RTC_DateTime dt = rtc.getDateTime();
        return SimpleDate(dt.getYear(), dt.getMonth(), dt.getDay());
    }
    // Sem RTC: usa a data da compilação como aproximação
    RTC_DateTime dt(__DATE__, __TIME__);
    return SimpleDate(dt.getYear(), dt.getMonth(), dt.getDay());
}

const char *weekdayName(const SimpleDate &d) {
    // Algoritmo de Sakamoto (0 = domingo)
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    static const char *names[] = {"Domingo", "Segunda", "Terça", "Quarta", "Quinta", "Sexta", "Sábado"};
    int y = d.year - (d.month < 3 ? 1 : 0);
    int w = (y + y / 4 - y / 100 + y / 400 + t[d.month - 1] + d.day) % 7;
    return names[w];
}

void initRtc() {
    Wire.begin(BOARD_SDA, BOARD_SCL);
    Wire.beginTransmission(0x51);
    rtcOnline = (Wire.endTransmission() == 0) && rtc.begin(Wire);
    if (!rtcOnline) {
        Serial.println("[RTC] PCF8563 não encontrado, usando data da compilação.");
        return;
    }
    // Se o relógio nunca foi acertado (ou perdeu a bateria), acerta com a hora da compilação
    if (rtc.getDateTime().getYear() < 2025) {
        rtc.setDateTime(RTC_DateTime(__DATE__, __TIME__));
        Serial.println("[RTC] Relógio acertado com a data da compilação.");
    }
}

// ==================== TEXT HELPERS ====================
int32_t textWidth(const std::string &s) {
    if (s.empty()) return 0;
    int32_t x = 0, y = 0, x1, y1, w, h;
    get_text_bounds(FONT, s.c_str(), &x, &y, &x1, &y1, &w, &h, nullptr);
    return w;
}

// Corta o texto (respeitando UTF-8) e adiciona "..." até caber em maxW pixels
std::string fitText(std::string s, int32_t maxW) {
    if (textWidth(s) <= maxW) return s;
    while (!s.empty()) {
        // remove um code point UTF-8 inteiro
        do { s.pop_back(); } while (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0x80);
        if (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0xC0) s.pop_back();
        if (textWidth(s + "...") <= maxW) return s + "...";
    }
    return "...";
}

void drawText(const std::string &s, int32_t x, int32_t y) {
    writeln(FONT, s.c_str(), &x, &y, framebuffer);
}

// ==================== SCREEN ====================
void drawColumnTitle(int col, const char *title, size_t count) {
    char buf[48];
    snprintf(buf, sizeof(buf), "%s (%u)", title, (unsigned)count);
    drawText(buf, col * COL_W + MARGIN, COL_TITLE_Y);
    epd_draw_hline(col * COL_W + MARGIN, COL_TITLE_Y + 15, COL_W - 2 * MARGIN, 0x80, framebuffer);
}

void drawTasks() {
    const auto &tasks = taskMgr.getTasks();
    drawColumnTitle(0, "Tarefas", tasks.size());
    int y = FIRST_ITEM_Y;
    if (tasks.empty()) { drawText("(vazia)", MARGIN, y); return; }
    for (const auto &t : tasks) {
        if (y > EPD_HEIGHT - 10) break;
        std::string line = std::string(t.completed ? "[x] " : "[  ] ") + t.title;
        drawText(fitText(line, COL_W - 2 * MARGIN), MARGIN, y);
        y += LINE_H;
    }
}

void drawNotes() {
    const auto &notes = noteMgr.getNotes();
    drawColumnTitle(1, "Notas", notes.size());
    int x = COL_W + MARGIN;
    int y = FIRST_ITEM_Y;
    if (notes.empty()) { drawText("(vazia)", x, y); return; }
    for (const auto &n : notes) {
        if (y > EPD_HEIGHT - 10) break;
        drawText(fitText("• " + n.title, COL_W - 2 * MARGIN), x, y);
        y += LINE_H;
    }
}

void drawEvents(const SimpleDate &today) {
    // Ordena os próximos eventos pelo número de dias que faltam (ignora os que já passaram)
    typedef std::pair<long, const Event *> Upcoming;
    std::vector<Upcoming> upcoming;
    for (const auto &e : eventMgr.getEvents()) {
        long d = EventManager::daysUntil(e, today);
        if (d >= 0) upcoming.push_back({d, &e});
    }
    std::sort(upcoming.begin(), upcoming.end(),
              [](const Upcoming &a, const Upcoming &b) { return a.first < b.first; });

    drawColumnTitle(2, "Eventos", upcoming.size());
    int x = 2 * COL_W + MARGIN;
    int right = 3 * COL_W - MARGIN;
    int y = FIRST_ITEM_Y;
    if (upcoming.empty()) { drawText("(nenhum)", x, y); return; }

    for (const Upcoming &u : upcoming) {
        long days = u.first;
        const Event *e = u.second;
        if (y > EPD_HEIGHT - 10) break;
        std::string when = days == 0 ? "hoje" : (days == 1 ? "1 dia" : std::to_string(days) + " d");
        int32_t whenW = textWidth(when);
        drawText(when, right - whenW, y);
        std::string title = std::string(e->annual ? "* " : "") + e->title;
        drawText(fitText(title, right - whenW - 15 - x), x, y);
        y += LINE_H;
    }
}

void renderScreen() {
    SimpleDate today = currentDate();
    memset(framebuffer, 0xFF, EPD_WIDTH * EPD_HEIGHT / 2);  // branco

    // Cabeçalho: dia da semana e data
    char header[64];
    snprintf(header, sizeof(header), "%s, %02d/%02d/%04d",
             weekdayName(today), today.day, today.month, today.year);
    drawText(header, MARGIN, 55);
    epd_fill_rect(0, HEADER_H, EPD_WIDTH, 3, 0x00, framebuffer);

    // Separadores verticais das colunas
    epd_draw_vline(COL_W, HEADER_H + 15, EPD_HEIGHT - HEADER_H - 30, 0x80, framebuffer);
    epd_draw_vline(2 * COL_W, HEADER_H + 15, EPD_HEIGHT - HEADER_H - 30, 0x80, framebuffer);

    drawTasks();
    drawNotes();
    drawEvents(today);

    epd_poweron();
    epd_clear();
    epd_draw_grayscale_image(epd_full_screen(), framebuffer);
    epd_poweroff();
    Serial.println("[EPD] Tela atualizada.");
}

// ==================== SETUP / LOOP ====================
void seedExampleData(const SimpleDate &today) {
    if (taskMgr.count() == 0) {
        taskMgr.addTask("Testar a tela e-paper");
        uint32_t id = taskMgr.addTask("Receber a T5-4.7 S3");
        taskMgr.toggleTask(id);
    }
    if (noteMgr.count() == 0) {
        noteMgr.addNote("Ideias de Layout", "Usar fonte 16px para listas e 24px para o relogio.");
        noteMgr.addNote("Atalhos do Jog Dial", "Girar: rolar itens. Clicar: selecionar.");
    }
    if (eventMgr.count() == 0) {
        eventMgr.addEvent("Ano Novo", SimpleDate(today.year + 1, 1, 1));
        eventMgr.addEvent("Natal", SimpleDate(2000, 12, 25), true);
    }
}

int lastRenderedDay = -1;

void setup() {
    Serial.begin(115200);
    delay(1500);

    framebuffer = (uint8_t *)ps_calloc(1, EPD_WIDTH * EPD_HEIGHT / 2);
    if (!framebuffer) {
        Serial.println("[EPD] Falha ao alocar framebuffer na PSRAM!");
        while (true) delay(1000);
    }
    epd_init();

    initRtc();
    StorageService::init();

    taskMgr.loadFromFile();
    noteMgr.loadFromFile();
    eventMgr.loadFromFile();
    seedExampleData(currentDate());

    Serial.println("\n=== STATUS DO SISTEMA ===");
    Serial.printf("Tarefas: %u | Notas: %u | Eventos: %u\n",
                  (unsigned)taskMgr.count(), (unsigned)noteMgr.count(), (unsigned)eventMgr.count());

    renderScreen();
    lastRenderedDay = currentDate().day;
}

void loop() {
    // Redesenha quando o dia muda (atualiza a data e a contagem de dias dos eventos)
    delay(60 * 1000);
    if (rtcOnline && currentDate().day != lastRenderedDay) {
        renderScreen();
        lastRenderedDay = currentDate().day;
    }
}
