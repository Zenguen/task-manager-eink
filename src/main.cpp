#include <Arduino.h>
#include <Button2.h>

#include "utilities.h"
#include "StorageService.h"
#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"
#include "Clock.h"
#include "Battery.h"
#include "Ui.h"
#include "CommandProcessor.h"
#include "ScreenManager.h"
#include "InputService.h"

#ifndef BOARD_HAS_PSRAM
#error "A T5-4.7 S3 precisa de PSRAM habilitada (-DBOARD_HAS_PSRAM)"
#endif

// Único botão livre da T5-4.7 S3 (GPIO21, serigrafia "SENSOR_VN").
// O botão STR_IO0 (GPIO0) NÃO pode ser usado: na S3 ele é a linha CFG_STR da tela.
const uint8_t NAV_BUTTON_PIN = BUTTON_1;

LittleFsStorage storage;
TaskManager taskMgr(storage);
NoteManager noteMgr(storage);
EventManager eventMgr(storage);
Renderer renderer;
CommandProcessor commands(
    taskMgr, noteMgr, eventMgr, [](const std::string &s) { Serial.print(s.c_str()); },
    []() { return Clock::today(); }, [](const SimpleDate &d) { Clock::setToday(d); });
ScreenManager screens(taskMgr, noteMgr, eventMgr, commands, renderer.measurer());
RefreshPolicy refreshPolicy;
Button2 navButton;
AnsiInputParser serialInput;  // modo híbrido: setas/Enter/Esc/texto vindos do PC

bool redrawPending = false;
bool forceFull = false;
bool strongClear = false;  // algo além da digitação mudou: limpeza completa na parcial (spec 07)
uint32_t redrawAt = 0;
int battery = -1;
uint32_t lastBatteryRead = 0;
uint32_t lastClockCheck = 0;

// Agenda um redesenho. O atraso junta várias mudanças seguidas num só refresh do e-paper.
void requestRedraw(uint32_t delayMs, bool typing = false) {
    if (!typing) strongClear = true;
    uint32_t at = millis() + delayMs;
    if (!redrawPending || (int32_t)(at - redrawAt) < 0) redrawAt = at;
    redrawPending = true;
}

bool typedSinceFull = false;  // houve redesenho de digitação (limpeza curta) desde a última completa

void render() {
    redrawPending = false;
    // Os restos da digitação no rodapé não saem com a parcial (medido na placa). Na primeira mudança
    // depois de digitar (resposta do comando, Esc + navegação), vai a completa, que leva quase o
    // mesmo tempo (~1,9 s contra ~1,8 s) e limpa tudo. Spec 07.
    if (strongClear && typedSinceFull) forceFull = true;
    if (!strongClear) typedSinceFull = true;
    Screen s = screens.build(battery);
    RefreshPolicy::Decision d = refreshPolicy.decide(s, forceFull);
    forceFull = false;
    if (d.full) typedSinceFull = false;
    renderer.draw(s, d, !strongClear);  // só digitação: limpeza curta
    strongClear = false;
}

// Atrasos da spec 01, item 4
void onChange(ScreenManager::Change c) {
    switch (c) {
    case ScreenManager::NAV:          requestRedraw(0); break;
    case ScreenManager::TYPING:       requestRedraw(300, true); break;
    case ScreenManager::DATA:         requestRedraw(1000); break;
    case ScreenManager::FULL_REFRESH: forceFull = true; requestRedraw(0); break;
    case ScreenManager::SCREEN_TEST:  renderer.screenTest(); forceFull = true; requestRedraw(0); break;
    default: break;
    }
}

void setupButton() {
    navButton.begin(NAV_BUTTON_PIN);
    navButton.setLongClickTime(700);
    navButton.setClickHandler([](Button2 &) {
        Serial.println("[BTN] clique -> proximo item");
        onChange(screens.buttonClick());
    });
    navButton.setDoubleClickHandler([](Button2 &) {
        Serial.println("[BTN] duplo clique -> proxima secao");
        onChange(screens.handle(InputEvent(InputType::RIGHT)));
    });
    navButton.setLongClickDetectedHandler([](Button2 &) {
        Serial.println("[BTN] segurar -> selecionar");
        onChange(screens.handle(InputEvent(InputType::SELECT)));
    });
}

void pollSerialInput() {
    static std::vector<InputEvent> events;
    events.clear();
    uint32_t now = millis();
    while (Serial.available()) serialInput.feed(static_cast<uint8_t>(Serial.read()), now, events);
    serialInput.tick(now, events);
    for (size_t i = 0; i < events.size(); i++) onChange(screens.handle(events[i]));
}

// Relógio: o minuto mudou -> linha 1 do cabeçalho (parcial); o dia mudou -> completa
void checkClock() {
    DateTime before = screens.getNow();
    DateTime now = Clock::now();
    if (now.minute == before.minute && now.hour == before.hour && now.date == before.date) return;
    screens.setNow(now);
    if (!(now.date == before.date)) forceFull = true;
    requestRedraw(0);
}

void setup() {
    Serial.begin(115200);
    delay(1500);

    if (!renderer.begin()) {
        Serial.println("[EPD] Falha ao alocar os buffers na PSRAM!");
        while (true) delay(1000);
    }

    Clock::init();
    Battery::init();
    LittleFsStorage::init();

    taskMgr.loadFromFile();
    noteMgr.loadFromFile();
    eventMgr.loadFromFile();

    setupButton();

    Serial.printf("\nTarefas: %u | Notas: %u | Eventos: %u\n",
                  (unsigned)taskMgr.count(), (unsigned)noteMgr.count(), (unsigned)eventMgr.count());
    Serial.println("Digite help para ver as teclas e os comandos.");

    screens.setNow(Clock::now());
    battery = Battery::percent();
    lastBatteryRead = millis();
    render();
}

void loop() {
    navButton.loop();
    pollSerialInput();

    if (millis() - lastClockCheck > 1000) {
        lastClockCheck = millis();
        checkClock();
    }
    if (millis() - lastBatteryRead > 5UL * 60 * 1000) {
        lastBatteryRead = millis();
        int b = Battery::percent();
        if (b != battery) { battery = b; requestRedraw(0); }
    }

    if (redrawPending && (int32_t)(millis() - redrawAt) >= 0) render();

    delay(5);
}
