#pragma once
#include <Arduino.h>
#include <string>

#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"
#include "Clock.h"
#include "Ui.h"

// Lê comandos digitados no Serial Monitor (mesma sintaxe do simulador desktop)
class SerialCommands {
public:
    SerialCommands(TaskManager &t, NoteManager &n, EventManager &e, Ui &ui)
        : tasks(t), notes(n), events(e), ui(ui) {}

    // Recebe um caractere de qualquer fonte (Serial hoje, teclado físico no futuro).
    // Enter executa a linha; Backspace apaga o último caractere.
    bool feed(char c) {
        if (c == '\r') return false;
        if (c == '\b' || c == 0x7F) {  // apaga um caractere inteiro, mesmo acentuado (UTF-8)
            while (!buffer.empty() && (static_cast<uint8_t>(buffer.back()) & 0xC0) == 0x80) buffer.pop_back();
            if (!buffer.empty()) buffer.pop_back();
            return false;
        }
        if (c == '\n') {
            std::string line = buffer;
            buffer.clear();
            return execute(trim(line));
        }
        if (buffer.size() < 300) buffer += c;
        return false;
    }

    bool lineEmpty() const { return buffer.empty(); }
    void clearLine() { buffer.clear(); }

    // Executa um comando completo. Retorna true quando a tela precisa ser redesenhada.
    bool execute(const std::string &cmd) { return handle(cmd); }

    void printHelp() {
        Serial.println(
            "\n=== COMANDOS ===\n"
            "  listar                          mostra tudo\n"
            "  add-task <titulo>               | toggle-task <id> | del-task <id>\n"
            "  add-note <titulo> | <texto>     | del-note <id>\n"
            "  add-event <titulo> | AAAA-MM-DD | del-event <id>\n"
            "  add-bday <titulo> | MM-DD       (aniversario, repete todo ano)\n"
            "  set-now AAAA-MM-DD              acerta a data do relogio\n"
            "  clear-tasks | clear-notes | clear-events | clear-all   (pede confirmacao)\n"
            "  Navegacao: next | prev | page <1-4> | ok | refresh\n"
            "  help\n");
    }

private:
    TaskManager &tasks;
    NoteManager &notes;
    EventManager &events;
    Ui &ui;
    std::string buffer;
    std::string pendingClear;  // clear-* aguardando confirmação ("tasks", "notes", "events", "all")

    // ---------- helpers ----------
    static std::string trim(const std::string &s) {
        size_t a = s.find_first_not_of(" \t");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t");
        return s.substr(a, b - a + 1);
    }

    static bool startsWith(const std::string &s, const char *prefix, std::string &rest) {
        size_t n = strlen(prefix);
        if (s.compare(0, n, prefix) != 0) return false;
        if (s.size() > n && s[n] != ' ') return false;
        rest = trim(s.substr(n));
        return true;
    }

    static bool parseId(const std::string &s, uint32_t &id) {
        if (s.empty()) return false;
        char *end = nullptr;
        unsigned long v = strtoul(s.c_str(), &end, 10);
        if (*end != '\0' || v == 0) return false;
        id = v;
        return true;
    }

    // "titulo | resto" -> (titulo, resto)
    static bool splitPipe(const std::string &s, std::string &left, std::string &right) {
        size_t p = s.find('|');
        if (p == std::string::npos) return false;
        left = trim(s.substr(0, p));
        right = trim(s.substr(p + 1));
        return !left.empty();
    }

    static bool parseFullDate(const std::string &s, SimpleDate &out) {
        int y, m, d;
        if (sscanf(s.c_str(), "%d-%d-%d", &y, &m, &d) != 3 || y < 2000) return false;
        out = SimpleDate(y, m, d);
        return out.isValid();  // calendário real: rejeita 31/04, 29/02 fora de ano bissexto
    }

    // Aniversários são guardados no ano 2000 (bissexto), então 02-29 é aceito
    static bool parseMonthDay(const std::string &s, int &m, int &d) {
        return sscanf(s.c_str(), "%d-%d", &m, &d) == 2 && SimpleDate(2000, m, d).isValid();
    }

    static void ok(const char *fmt, uint32_t id) {
        Serial.print("[OK] ");
        Serial.printf(fmt, (unsigned)id);
        Serial.println();
    }

    static void err(const char *msg) {
        Serial.print("[ERRO] ");
        Serial.println(msg);
    }

    void printAll() {
        SimpleDate today = Clock::today();
        Serial.printf("\nHoje: %02d/%02d/%04d\n", today.day, today.month, today.year);

        Serial.println("\n--- TAREFAS ---");
        if (tasks.getTasks().empty()) Serial.println("(vazia)");
        for (const auto &t : tasks.getTasks())
            Serial.printf("#%u [%c] %s\n", (unsigned)t.id, t.completed ? 'x' : ' ', t.title.c_str());

        Serial.println("\n--- NOTAS ---");
        if (notes.getNotes().empty()) Serial.println("(vazia)");
        for (const auto &n : notes.getNotes())
            Serial.printf("#%u %s: %s\n", (unsigned)n.id, n.title.c_str(), n.content.c_str());

        Serial.println("\n--- EVENTOS ---");
        if (events.getEvents().empty()) Serial.println("(vazio)");
        for (const auto &de : ui.sortedEvents(today)) {
            const Event &e = *de.second;
            Serial.printf("#%u %s %02d/%02d  %s  (%ld dias)\n", (unsigned)e.id, e.annual ? "Aniv" : "Pont",
                          e.targetDate.day, e.targetDate.month, e.title.c_str(), de.first);
        }
        Serial.println();
    }

    // ---------- comandos ----------
    bool handle(const std::string &cmd) {
        if (cmd.empty()) return false;
        std::string arg, a, b;
        uint32_t id;

        // Resposta à confirmação de um clear-* pedido no comando anterior
        if (!pendingClear.empty()) {
            std::string what = pendingClear;
            pendingClear.clear();
            if (cmd != "sim") { Serial.println("[OK] Limpeza cancelada."); return false; }
            if (what == "tasks" || what == "all") tasks.clear();
            if (what == "notes" || what == "all") notes.clear();
            if (what == "events" || what == "all") events.clear();
            Serial.println("[OK] Dados apagados.");
            return true;
        }
        if (cmd == "clear-tasks" || cmd == "clear-notes" || cmd == "clear-events" || cmd == "clear-all") {
            pendingClear = cmd.substr(6);  // tira o "clear-"
            const char *what = pendingClear == "tasks"  ? "TODAS as tarefas"
                             : pendingClear == "notes"  ? "TODAS as notas"
                             : pendingClear == "events" ? "TODOS os eventos"
                                                        : "TODAS as tarefas, notas e eventos";
            Serial.printf("Isso apaga %s. Digite 'sim' para confirmar (qualquer outra coisa cancela):\n", what);
            return false;
        }

        if (cmd == "help" || cmd == "ajuda") { printHelp(); return false; }
        if (cmd == "listar" || cmd == "list") { printAll(); return false; }

        // Navegação
        if (cmd == "next")    { ui.nextItem(); return true; }
        if (cmd == "prev")    { ui.prevItem(); return true; }
        if (cmd == "ok")      { ui.action(); return true; }
        if (cmd == "refresh") { return true; }
        if (startsWith(cmd, "page", arg)) {
            if (arg.empty()) ui.nextPage();
            else ui.setPage(atoi(arg.c_str()) - 1);
            return true;
        }

        // Tarefas
        if (startsWith(cmd, "add-task", arg)) {
            if (arg.empty()) { err("Use: add-task <titulo>"); return false; }
            ok("Tarefa #%u criada.", tasks.addTask(arg));
            return true;
        }
        if (startsWith(cmd, "toggle-task", arg)) {
            if (!parseId(arg, id)) { err("Use: toggle-task <id>"); return false; }
            if (!tasks.toggleTask(id)) { err("Tarefa nao encontrada."); return false; }
            ok("Tarefa #%u alternada.", id);
            return true;
        }
        if (startsWith(cmd, "del-task", arg)) {
            if (!parseId(arg, id)) { err("Use: del-task <id>"); return false; }
            if (!tasks.deleteTask(id)) { err("Tarefa nao encontrada."); return false; }
            ok("Tarefa #%u apagada.", id);
            return true;
        }

        // Notas
        if (startsWith(cmd, "add-note", arg)) {
            if (arg.empty()) { err("Use: add-note <titulo> | <texto>"); return false; }
            if (!splitPipe(arg, a, b)) { a = arg; b = ""; }
            ok("Nota #%u criada.", notes.addNote(a, b));
            return true;
        }
        if (startsWith(cmd, "del-note", arg)) {
            if (!parseId(arg, id)) { err("Use: del-note <id>"); return false; }
            if (!notes.deleteNote(id)) { err("Nota nao encontrada."); return false; }
            ok("Nota #%u apagada.", id);
            return true;
        }

        // Eventos
        if (startsWith(cmd, "add-event", arg)) {
            SimpleDate date;
            if (!splitPipe(arg, a, b) || !parseFullDate(b, date)) { err("Use: add-event <titulo> | AAAA-MM-DD"); return false; }
            ok("Evento #%u criado.", events.addEvent(a, date));
            return true;
        }
        if (startsWith(cmd, "add-bday", arg)) {
            int m, d;
            if (!splitPipe(arg, a, b) || !parseMonthDay(b, m, d)) { err("Use: add-bday <titulo> | MM-DD"); return false; }
            ok("Aniversario #%u criado.", events.addEvent(a, SimpleDate(2000, m, d), true));
            return true;
        }
        if (startsWith(cmd, "del-event", arg)) {
            if (!parseId(arg, id)) { err("Use: del-event <id>"); return false; }
            if (!events.deleteEvent(id)) { err("Evento nao encontrado."); return false; }
            ok("Evento #%u apagado.", id);
            return true;
        }

        // Relógio
        if (startsWith(cmd, "set-now", arg)) {
            SimpleDate date;
            if (!parseFullDate(arg, date)) { err("Use: set-now AAAA-MM-DD"); return false; }
            Clock::setToday(date);
            Serial.printf("[OK] Data definida: %02d/%02d/%04d\n", date.day, date.month, date.year);
            return true;
        }

        err("Comando nao reconhecido. Digite help.");
        return false;
    }
};
