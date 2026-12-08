// Simulador de terminal no PC. Usa os gerenciadores REAIS (include/*Manager.h),
// gravando em arquivos sim_*.json na pasta atual.
//   pio run -e desktop  &&  .pio/build/desktop/program
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

#include "FileStorage.h"
#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"

static SimpleDate simulatedNow(2026, 1, 1);

static std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t");
    return s.substr(a, b - a + 1);
}

// "comando resto" -> resto, se a linha começa com o comando
static bool startsWith(const std::string &s, const char *prefix, std::string &rest) {
    size_t n = std::string(prefix).size();
    if (s.compare(0, n, prefix) != 0) return false;
    if (s.size() > n && s[n] != ' ') return false;
    rest = trim(s.substr(n));
    return true;
}

static bool splitPipe(const std::string &s, std::string &left, std::string &right) {
    size_t p = s.find('|');
    if (p == std::string::npos) return false;
    left = trim(s.substr(0, p));
    right = trim(s.substr(p + 1));
    return !left.empty();
}

static bool parseId(const std::string &s, uint32_t &id) {
    char *end = nullptr;
    unsigned long v = std::strtoul(s.c_str(), &end, 10);
    if (s.empty() || *end != '\0' || v == 0) return false;
    id = static_cast<uint32_t>(v);
    return true;
}

static bool parseFullDate(const std::string &s, SimpleDate &out) {
    int y, m, d;
    if (std::sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3 || y < 2000) return false;
    out = SimpleDate(y, m, d);
    return out.isValid();
}

static void printTasks(const TaskManager &mgr) {
    std::printf("\n--- TAREFAS ---\n");
    if (mgr.getTasks().empty()) std::printf("(vazia)\n");
    for (const auto &t : mgr.getTasks())
        std::printf("#%u [%c] %s\n", (unsigned)t.id, t.completed ? 'x' : ' ', t.title.c_str());
}

static void printNotes(const NoteManager &mgr) {
    std::printf("\n--- NOTAS ---\n");
    if (mgr.getNotes().empty()) std::printf("(vazia)\n");
    for (const auto &n : mgr.getNotes())
        std::printf("#%u %s: %s\n", (unsigned)n.id, n.title.c_str(), n.content.c_str());
}

static void printEvents(const EventManager &mgr) {
    std::printf("\n--- EVENTOS (hoje: %02d/%02d/%04d) ---\n", simulatedNow.day, simulatedNow.month, simulatedNow.year);
    if (mgr.getEvents().empty()) std::printf("(vazio)\n");
    for (const auto &de : mgr.sortedByProximity(simulatedNow)) {
        const Event &e = *de.second;
        SimpleDate d = EventManager::nextOccurrence(e, simulatedNow);
        std::string falta = de.first < 0 ? "passou" : de.first == 0 ? "hoje" : std::to_string(de.first) + " dias";
        std::printf("#%u %s %02d/%02d/%04d  %-10s %s\n", (unsigned)e.id, e.annual ? "Aniv" : "Pont",
                    d.day, d.month, d.year, falta.c_str(), e.title.c_str());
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

    std::printf(
        "=== SIMULADOR (PC) ===  dados em sim_*.json\n"
        "  listar | tasks | notes | events\n"
        "  add-task <titulo>            | toggle-task <id> | del-task <id>\n"
        "  add-note <titulo> | <texto>  | del-note <id>\n"
        "  add-event <titulo> | AAAA-MM-DD | add-bday <titulo> | MM-DD | del-event <id>\n"
        "  set-now AAAA-MM-DD           (data simulada)\n"
        "  exit\n\n");

    std::string line, arg, a, b;
    uint32_t id;
    while (true) {
        std::printf("> ");
        std::fflush(stdout);
        if (!std::getline(std::cin, line)) break;
        std::string cmd = trim(line);
        if (cmd == "exit") break;
        if (cmd.empty()) continue;

        if (cmd == "listar" || cmd == "list") { printTasks(tasks); printNotes(notes); printEvents(events); }
        else if (cmd == "tasks") printTasks(tasks);
        else if (cmd == "notes") printNotes(notes);
        else if (cmd == "events") printEvents(events);
        else if (startsWith(cmd, "set-now", arg)) {
            SimpleDate d;
            if (!parseFullDate(arg, d)) { std::printf("[ERRO] Use: set-now AAAA-MM-DD\n"); continue; }
            simulatedNow = d;
            printEvents(events);
        }
        else if (startsWith(cmd, "add-task", arg)) {
            if (arg.empty()) { std::printf("[ERRO] Use: add-task <titulo>\n"); continue; }
            std::printf("[OK] Tarefa #%u criada.\n", (unsigned)tasks.addTask(arg));
        }
        else if (startsWith(cmd, "toggle-task", arg)) {
            if (!parseId(arg, id) || !tasks.toggleTask(id)) { std::printf("[ERRO] Tarefa nao encontrada.\n"); continue; }
            std::printf("[OK] Tarefa #%u alternada.\n", (unsigned)id);
        }
        else if (startsWith(cmd, "del-task", arg)) {
            if (!parseId(arg, id) || !tasks.deleteTask(id)) { std::printf("[ERRO] Tarefa nao encontrada.\n"); continue; }
            std::printf("[OK] Tarefa #%u apagada.\n", (unsigned)id);
        }
        else if (startsWith(cmd, "add-note", arg)) {
            if (arg.empty()) { std::printf("[ERRO] Use: add-note <titulo> | <texto>\n"); continue; }
            if (!splitPipe(arg, a, b)) { a = arg; b = ""; }
            std::printf("[OK] Nota #%u criada.\n", (unsigned)notes.addNote(a, b));
        }
        else if (startsWith(cmd, "del-note", arg)) {
            if (!parseId(arg, id) || !notes.deleteNote(id)) { std::printf("[ERRO] Nota nao encontrada.\n"); continue; }
            std::printf("[OK] Nota #%u apagada.\n", (unsigned)id);
        }
        else if (startsWith(cmd, "add-event", arg)) {
            SimpleDate d;
            if (!splitPipe(arg, a, b) || !parseFullDate(b, d)) { std::printf("[ERRO] Use: add-event <titulo> | AAAA-MM-DD\n"); continue; }
            std::printf("[OK] Evento #%u criado.\n", (unsigned)events.addEvent(a, d));
        }
        else if (startsWith(cmd, "add-bday", arg)) {
            int m, d;
            if (!splitPipe(arg, a, b) || std::sscanf(b.c_str(), "%d-%d", &m, &d) != 2 || !SimpleDate(2000, m, d).isValid()) {
                std::printf("[ERRO] Use: add-bday <titulo> | MM-DD\n");
                continue;
            }
            std::printf("[OK] Aniversario #%u criado.\n", (unsigned)events.addEvent(a, SimpleDate(2000, m, d), true));
        }
        else if (startsWith(cmd, "del-event", arg)) {
            if (!parseId(arg, id) || !events.deleteEvent(id)) { std::printf("[ERRO] Evento nao encontrado.\n"); continue; }
            std::printf("[OK] Evento #%u apagado.\n", (unsigned)id);
        }
        else std::printf("[ERRO] Comando nao reconhecido.\n");
    }
    return 0;
}
