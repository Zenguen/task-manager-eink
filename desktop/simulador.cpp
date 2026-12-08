// Simulador de terminal no PC: os mesmos gerenciadores, comandos e telas da placa
// (CommandProcessor + ScreenManager), mostrando a tela retrato como texto.
// Dados em arquivos sim_*.json na pasta atual.
//   pio run -e desktop  &&  .pio/build/desktop/program
//
// Cada linha digitada vai para a linha de comando da agenda, como na placa.
// Navegação: next | prev | ok | voltar | page <1-4> | abrir <id> | filtro ... | contexto ...
// Linha vazia = Enter (selecionar). "sair" fecha o simulador.
#include <cstdio>
#include <iostream>
#include <string>

#include "FileStorage.h"
#include "ScreenManager.h"

static SimpleDate simulatedToday(2026, 12, 8);

static void printScreen(const Screen &s, const TextMeasurer &m) {
    const int cols = 44;  // ~540 px com a FiraSans
    std::string rule(cols, '-');
    for (int i = 0; i < Screen::ROW_COUNT; i++) {
        if (i == Screen::CONTENT_FIRST || i == Screen::FOOTER) std::printf("%s\n", rule.c_str());
        const Row &r = s.rows[i];
        bool content = i >= Screen::CONTENT_FIRST && i < Screen::FOOTER;
        std::string line = content ? (r.selected ? "> " : "  ") : "";
        line += r.left;
        if (r.style == RowStyle::TITLE) line = content ? (r.selected ? "> " : "  ") + std::string("[") + r.left + "]" : line;
        int used = m.width(line), rw = m.width(r.right);
        int pad = cols - used - rw;
        if (!r.right.empty()) line += std::string(pad > 1 ? pad : 1, ' ') + r.right;
        std::printf("%s\n", line.c_str());
    }
}

int main() {
    FileStorage storage("sim_");
    TaskManager tasks(storage);
    NoteManager notes(storage);
    EventManager events(storage);
    tasks.loadFromFile();
    notes.loadFromFile();
    events.loadFromFile();

    CommandProcessor commands(
        tasks, notes, events, [](const std::string &s) { std::printf("%s", s.c_str()); },
        []() { return simulatedToday; }, [](const SimpleDate &d) { simulatedToday = d; });
    MonoMeasurer mono(12);  // ~ largura média da FiraSans
    ScreenManager screens(tasks, notes, events, commands, mono);
    MonoMeasurer cols(1);

    std::printf("=== SIMULADOR (PC) ===  dados em sim_*.json, \"help\" para os comandos, \"sair\" fecha\n\n");
    std::string line;
    for (;;) {
        screens.setNow(DateTime(simulatedToday, 12, 0));
        printScreen(screens.build(), cols);
        std::printf("\n> ");
        std::fflush(stdout);
        if (!std::getline(std::cin, line) || line == "sair" || line == "exit") break;
        for (size_t i = 0; i < line.size(); i++) screens.handle(InputEvent(InputType::CHAR, line[i]));
        screens.handle(InputEvent(InputType::CHAR, '\n'));
        std::printf("\n");
    }
    return 0;
}
