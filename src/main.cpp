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

#ifndef BOARD_HAS_PSRAM
#error "A T5-4.7 S3 precisa de PSRAM habilitada (-DBOARD_HAS_PSRAM)"
#endif

// Único botão livre da T5-4.7 S3 (GPIO21, serigrafia "SENSOR_VN").
// O botão STR_IO0 (GPIO0) NÃO pode ser usado: na S3 ele é a linha CFG_STR da tela.
const uint8_t NAV_BUTTON_PIN = BUTTON_1;

TaskManager taskMgr;
NoteManager noteMgr;
EventManager eventMgr;
Ui ui(taskMgr, noteMgr, eventMgr);
SerialCommands commands(taskMgr, noteMgr, eventMgr, ui);
Button2 navButton;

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

void seedExampleData(const SimpleDate &today) {
    if (taskMgr.count() == 0) {
        taskMgr.addTask("Testar a tela e-paper");
        uint32_t id = taskMgr.addTask("Receber a T5-4.7 S3");
        taskMgr.toggleTask(id);
    }
    if (noteMgr.count() == 0) {
        noteMgr.addNote("Ideias de Layout", "Usar fonte 16px para listas e 24px para o relogio.");
        noteMgr.addNote("Atalhos do botão", "Clique: próximo item. Duplo clique: próxima página. Segurar: marcar/desmarcar tarefa.");
    }
    if (eventMgr.count() == 0) {
        eventMgr.addEvent("Ano Novo", SimpleDate(today.year + 1, 1, 1));
        eventMgr.addEvent("Natal", SimpleDate(2000, 12, 25), true);
    }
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

void setup() {
    Serial.begin(115200);
    delay(1500);

    if (!ui.begin()) {
        Serial.println("[EPD] Falha ao alocar framebuffer na PSRAM!");
        while (true) delay(1000);
    }

    Clock::init();
    StorageService::init();

    taskMgr.loadFromFile();
    noteMgr.loadFromFile();
    eventMgr.loadFromFile();
    seedExampleData(Clock::today());

    setupButton();

    Serial.printf("\nTarefas: %u | Notas: %u | Eventos: %u\n",
                  (unsigned)taskMgr.count(), (unsigned)noteMgr.count(), (unsigned)eventMgr.count());
    commands.printHelp();

    render();
}

void loop() {
    navButton.loop();

    // Mudanças de dados esperam 1s (para juntar vários comandos); navegação é imediata
    if (commands.poll()) requestRedraw(1000);

    if (redrawPending && (int32_t)(millis() - redrawAt) >= 0) render();

    // Virou o dia: atualiza data e contagem de dias dos eventos
    if (millis() - lastDayCheck > 60 * 1000) {
        lastDayCheck = millis();
        if (Clock::today().day != lastRenderedDay) requestRedraw(0);
    }

    delay(5);
}
