#include <Arduino.h>
#include <Button2.h>

#include "utilities.h"
#include "StorageService.h"
#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"
#include "Clock.h"
#include "Ui.h"
#include "SerialCommands.h"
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
Ui ui(taskMgr, noteMgr, eventMgr);
SerialCommands commands(taskMgr, noteMgr, eventMgr, ui);
Button2 navButton;
AnsiInputParser serialInput;  // modo híbrido: setas/Enter/Esc/texto vindos do PC

bool redrawPending = false;
uint32_t redrawAt = 0;
int lastRenderedDay = -1;
uint32_t lastDayCheck = 0;

// Agenda um redesenho. O atraso junta várias mudanças seguidas num só refresh do e-paper.
void requestRedraw(uint32_t delayMs) {
    redrawPending = true;
    redrawAt = millis() + delayMs;
}

void render() {
    SimpleDate today = Clock::today();
    ui.render(today);
    lastRenderedDay = today.day;
    redrawPending = false;
    Serial.println("[EPD] Tela atualizada.");
}

void setupButton() {
    navButton.begin(NAV_BUTTON_PIN);
    navButton.setLongClickTime(700);
    navButton.setClickHandler([](Button2 &) {
        Serial.println("[BTN] clique -> proximo item");
        ui.nextItem();
        requestRedraw(0);
    });
    navButton.setDoubleClickHandler([](Button2 &) {
        Serial.println("[BTN] duplo clique -> proxima pagina");
        ui.nextPage();
        requestRedraw(0);
    });
    navButton.setLongClickDetectedHandler([](Button2 &) {
        Serial.println("[BTN] segurar -> acao");
        if (ui.action()) requestRedraw(0);
    });
}

// Um evento de entrada (do PC hoje; teclado e roda no futuro). Veja docs/specs/00-fundacao.md.
void handleInput(const InputEvent &ev) {
    switch (ev.type) {
    case InputType::UP:    ui.prevItem(); requestRedraw(0); break;
    case InputType::DOWN:  ui.nextItem(); requestRedraw(0); break;
    case InputType::LEFT:  ui.prevPage(); requestRedraw(0); break;
    case InputType::RIGHT: ui.nextPage(); requestRedraw(0); break;
    case InputType::SELECT:
        if (ui.action()) requestRedraw(0);
        break;
    case InputType::BACK:
        if (!commands.lineEmpty()) Serial.println("[OK] Linha apagada.");
        commands.clearLine();
        break;
    case InputType::CHAR:
        // Enter com a linha vazia = selecionar; com texto = executar o comando
        if (ev.ch == '\n' && commands.lineEmpty()) { handleInput(InputEvent(InputType::SELECT)); break; }
        if (commands.feed(ev.ch)) requestRedraw(1000);  // mudanças de dados esperam 1s para juntar comandos
        break;
    }
}

void pollSerialInput() {
    static std::vector<InputEvent> events;
    events.clear();
    uint32_t now = millis();
    while (Serial.available()) serialInput.feed(static_cast<uint8_t>(Serial.read()), now, events);
    serialInput.tick(now, events);
    for (size_t i = 0; i < events.size(); i++) handleInput(events[i]);
}

void setup() {
    Serial.begin(115200);
    delay(1500);

    if (!ui.begin()) {
        Serial.println("[EPD] Falha ao alocar framebuffer na PSRAM!");
        while (true) delay(1000);
    }

    Clock::init();
    LittleFsStorage::init();

    taskMgr.loadFromFile();
    noteMgr.loadFromFile();
    eventMgr.loadFromFile();

    setupButton();

    Serial.printf("\nTarefas: %u | Notas: %u | Eventos: %u\n",
                  (unsigned)taskMgr.count(), (unsigned)noteMgr.count(), (unsigned)eventMgr.count());
    commands.printHelp();

    render();
}

void loop() {
    navButton.loop();

    // Navegação redesenha na hora; mudanças de dados esperam 1s (para juntar vários comandos)
    pollSerialInput();

    if (redrawPending && (int32_t)(millis() - redrawAt) >= 0) render();

    // Virou o dia: atualiza data e contagem de dias dos eventos
    if (millis() - lastDayCheck > 60 * 1000) {
        lastDayCheck = millis();
        if (Clock::today().day != lastRenderedDay) requestRedraw(0);
    }

    delay(5);
}
