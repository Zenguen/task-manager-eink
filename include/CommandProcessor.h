#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>

#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"

// Interpreta os comandos de dados (C++ puro). A navegação (next, page, abrir...) fica no ScreenManager.
// Respostas curtas vão para o rodapé da tela; listas longas (help, listar) vão para a saída "print".
class CommandProcessor {
public:
    typedef std::function<void(const std::string &)> Printer;
    typedef std::function<SimpleDate()> TodayFn;
    typedef std::function<void(const SimpleDate &)> SetTodayFn;

    struct Result {
        bool dataChanged;      // precisa redesenhar
        std::string response;  // "[OK] ..." ou "[ERRO] ..."
        Result(bool c = false, const std::string &r = "") : dataChanged(c), response(r) {}
    };

    CommandProcessor(TaskManager &t, NoteManager &n, EventManager &e, Printer print, TodayFn today,
                     SetTodayFn setToday)
        : tasks(t), notes(n), events(e), print(print), today(today), setToday(setToday) {}

    Result execute(const std::string &line) {
        Result r = handle(trim(line));
        if (!r.response.empty()) print(r.response + "\n");
        return r;
    }

    bool awaitingConfirmation() const { return !pendingClear.empty(); }

    static const char *helpText() {
        return "\n=== COMANDOS ===\n"
               "  listar                          mostra tudo no Serial\n"
               "  add-task <titulo>               | toggle-task <id> | del-task <id>\n"
               "  add-note <titulo> | <texto>     | del-note <id>\n"
               "  add-event <titulo> | AAAA-MM-DD | del-event <id>\n"
               "  add-bday <titulo> | MM-DD       (aniversario, repete todo ano)\n"
               "  set-now AAAA-MM-DD              acerta a data do relogio\n"
               "  clear-tasks | clear-notes | clear-events | clear-all   (pede confirmacao)\n"
               "  Navegacao: next | prev | ok | voltar | page <1-4> | abrir <id> | refresh\n"
               "             filtro todos|eventos|aniversarios | contexto <@tag|todos>\n"
               "  Teclas: setas navegam, Enter seleciona, Esc volta/apaga a linha\n"
               "  help\n";
    }

    // ---------- helpers (também usados pelo ScreenManager) ----------
    static std::string trim(const std::string &s) {
        size_t a = s.find_first_not_of(" \t");
        if (a == std::string::npos) return "";
        size_t b = s.find_last_not_of(" \t");
        return s.substr(a, b - a + 1);
    }

    // "comando resto" -> resto, se a linha começa com o comando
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
        id = static_cast<uint32_t>(v);
        return true;
    }

private:
    TaskManager &tasks;
    NoteManager &notes;
    EventManager &events;
    Printer print;
    TodayFn today;
    SetTodayFn setToday;
    std::string pendingClear;  // clear-* aguardando confirmação ("tasks", "notes", "events", "all")

    static Result ok(const char *fmt, unsigned id) {
        char buf[64];
        snprintf(buf, sizeof(buf), fmt, id);
        return Result(true, std::string("[OK] ") + buf);
    }
    static Result err(const char *msg) { return Result(false, std::string("[ERRO] ") + msg); }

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

    void printAll() {
        SimpleDate t = today();
        char buf[160];
        snprintf(buf, sizeof(buf), "\nHoje: %02d/%02d/%04d\n\n--- TAREFAS ---\n", t.day, t.month, t.year);
        std::string out = buf;
        if (tasks.getTasks().empty()) out += "(vazia)\n";
        for (const auto &task : tasks.getTasks()) {
            snprintf(buf, sizeof(buf), "#%u [%c] ", (unsigned)task.id, task.completed ? 'x' : ' ');
            out += buf + task.title + "\n";
        }
        out += "\n--- NOTAS ---\n";
        if (notes.getNotes().empty()) out += "(vazia)\n";
        for (const auto &n : notes.getNotes()) {
            snprintf(buf, sizeof(buf), "#%u ", (unsigned)n.id);
            out += buf + n.title + ": " + n.content + "\n";
        }
        out += "\n--- EVENTOS ---\n";
        if (events.getEvents().empty()) out += "(vazio)\n";
        for (const auto &de : events.sortedByProximity(t)) {
            const Event &e = *de.second;
            SimpleDate d = EventManager::nextOccurrence(e, t);
            snprintf(buf, sizeof(buf), "#%u %s %02d/%02d/%04d (%ld dias) ", (unsigned)e.id, e.annual ? "Aniv" : "Pont",
                     d.day, d.month, d.year, de.first);
            out += buf + e.title + "\n";
        }
        print(out + "\n");
    }

    Result handle(const std::string &cmd) {
        if (cmd.empty()) return Result();
        std::string arg, a, b;
        uint32_t id;

        // Resposta à confirmação de um clear-* pedido no comando anterior
        if (!pendingClear.empty()) {
            std::string what = pendingClear;
            pendingClear.clear();
            if (cmd != "sim") return Result(false, "[OK] Limpeza cancelada.");
            if (what == "tasks" || what == "all") tasks.clear();
            if (what == "notes" || what == "all") notes.clear();
            if (what == "events" || what == "all") events.clear();
            return Result(true, "[OK] Dados apagados.");
        }
        if (cmd == "clear-tasks" || cmd == "clear-notes" || cmd == "clear-events" || cmd == "clear-all") {
            pendingClear = cmd.substr(6);  // tira o "clear-"
            const char *what = pendingClear == "tasks"  ? "as tarefas"
                             : pendingClear == "notes"  ? "as notas"
                             : pendingClear == "events" ? "os eventos"
                                                        : "tudo";
            return Result(false, std::string("Apagar ") + what + "? Digite sim para confirmar.");
        }

        if (cmd == "help" || cmd == "ajuda") { print(helpText()); return Result(false, "[OK] Ajuda enviada ao Serial."); }
        if (cmd == "listar" || cmd == "list") { printAll(); return Result(false, "[OK] Lista enviada ao Serial."); }

        // Tarefas
        if (startsWith(cmd, "add-task", arg)) {
            if (arg.empty()) return err("Use: add-task <titulo>");
            return ok("Tarefa #%u criada.", tasks.addTask(arg));
        }
        if (startsWith(cmd, "toggle-task", arg)) {
            if (!parseId(arg, id)) return err("Use: toggle-task <id>");
            if (!tasks.toggleTask(id)) return err("Tarefa nao encontrada.");
            return ok("Tarefa #%u alternada.", id);
        }
        if (startsWith(cmd, "del-task", arg)) {
            if (!parseId(arg, id)) return err("Use: del-task <id>");
            if (!tasks.deleteTask(id)) return err("Tarefa nao encontrada.");
            return ok("Tarefa #%u apagada.", id);
        }

        // Notas
        if (startsWith(cmd, "add-note", arg)) {
            if (arg.empty()) return err("Use: add-note <titulo> | <texto>");
            if (!splitPipe(arg, a, b)) { a = arg; b = ""; }
            return ok("Nota #%u criada.", notes.addNote(a, b));
        }
        if (startsWith(cmd, "del-note", arg)) {
            if (!parseId(arg, id)) return err("Use: del-note <id>");
            if (!notes.deleteNote(id)) return err("Nota nao encontrada.");
            return ok("Nota #%u apagada.", id);
        }

        // Eventos
        if (startsWith(cmd, "add-event", arg)) {
            SimpleDate date;
            if (!splitPipe(arg, a, b) || !parseFullDate(b, date)) return err("Use: add-event <titulo> | AAAA-MM-DD");
            return ok("Evento #%u criado.", events.addEvent(a, date));
        }
        if (startsWith(cmd, "add-bday", arg)) {
            int m, d;
            if (!splitPipe(arg, a, b) || !parseMonthDay(b, m, d)) return err("Use: add-bday <titulo> | MM-DD");
            return ok("Aniversario #%u criado.", events.addEvent(a, SimpleDate(2000, m, d), true));
        }
        if (startsWith(cmd, "del-event", arg)) {
            if (!parseId(arg, id)) return err("Use: del-event <id>");
            if (!events.deleteEvent(id)) return err("Evento nao encontrado.");
            return ok("Evento #%u apagado.", id);
        }

        // Relógio
        if (startsWith(cmd, "set-now", arg)) {
            SimpleDate date;
            if (!parseFullDate(arg, date)) return err("Use: set-now AAAA-MM-DD");
            setToday(date);
            char buf[48];
            snprintf(buf, sizeof(buf), "[OK] Data definida: %02d/%02d/%04d", date.day, date.month, date.year);
            return Result(true, buf);
        }

        return err("Comando nao reconhecido. Digite help.");
    }
};
