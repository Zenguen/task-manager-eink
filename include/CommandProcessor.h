#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>

#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"
#include "DateParser.h"
#include "HelpText.h"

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

    static std::string helpText() { return Help::serialText(); }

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

    // Nível de prioridade: alta|normal|baixa, a|n|b ou 2|1|0 (spec 09)
    static bool parsePriority(const std::string &s, Priority &out) {
        std::string l = DateParser::normalize(s);
        if (l == "alta" || l == "a" || l == "2") out = Priority::PRIORITY_HIGH;
        else if (l == "normal" || l == "n" || l == "1") out = Priority::PRIORITY_MEDIUM;
        else if (l == "baixa" || l == "b" || l == "0") out = Priority::PRIORITY_LOW;
        else return false;
        return true;
    }

    static const char *priorityName(Priority p) {
        return p == Priority::PRIORITY_HIGH ? "alta" : p == Priority::PRIORITY_LOW ? "baixa" : "normal";
    }

    // Tira do título as palavras feitas só de "!" e devolve a prioridade pela maior delas:
    // ! baixa, !! normal, !!! (ou mais) alta; sem nenhuma, normal (spec 09)
    static Priority takeBangs(std::string &title) {
        std::string out;
        size_t most = 0;
        size_t i = 0;
        while (i < title.size()) {
            size_t end = title.find(' ', i);
            if (end == std::string::npos) end = title.size();
            std::string w = title.substr(i, end - i);
            if (!w.empty() && w.find_first_not_of('!') == std::string::npos) most = std::max(most, w.size());
            else if (!w.empty()) out += (out.empty() ? "" : " ") + w;
            i = end + 1;
        }
        if (most == 0) return Priority::PRIORITY_MEDIUM;
        title = out;
        return most == 1 ? Priority::PRIORITY_LOW : most == 2 ? Priority::PRIORITY_MEDIUM : Priority::PRIORITY_HIGH;
    }

    static Result badDate() { return err("Data invalida. Veja help."); }

    // Atalhos de data (spec 08). Aniversários guardam só mês e dia, no ano 2000 (bissexto, aceita 29/02).
    bool parseDate(const std::string &s, bool annual, SimpleDate &out) const {
        if (!DateParser::parse(s, today(), out)) return false;
        if (annual) out = SimpleDate(2000, out.month, out.day);
        return true;
    }

    // "[OK] Evento #7 criado: sex 11/12/2026" / "[OK] Aniversario #8 criado: 15/03"
    static Result dated(const char *kind, unsigned id, const char *verb, const SimpleDate &d, bool annual) {
        static const char *wd[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
        char buf[80];
        if (annual)
            snprintf(buf, sizeof(buf), "[OK] %s #%u %s: %02d/%02d", kind, id, verb, d.day, d.month);
        else
            snprintf(buf, sizeof(buf), "[OK] %s #%u %s: %s %02d/%02d/%04d", kind, id, verb, wd[d.weekday()], d.day,
                     d.month, d.year);
        return Result(true, buf);
    }

    // "<id> resto" -> (id, resto)
    static bool splitId(const std::string &s, uint32_t &id, std::string &rest) {
        size_t sp = s.find(' ');
        if (!parseId(s.substr(0, sp), id)) return false;
        rest = sp == std::string::npos ? "" : trim(s.substr(sp + 1));
        return true;
    }

    // "esquerda | direita" sem exigir a esquerda; hasPipe diz se havia "|"
    static void splitEdit(const std::string &s, std::string &left, std::string &right, bool &hasPipe) {
        size_t p = s.find('|');
        hasPipe = p != std::string::npos;
        left = trim(s.substr(0, p));
        right = hasPipe ? trim(s.substr(p + 1)) : "";
    }

    const Event *findEvent(uint32_t id) const {
        for (const auto &e : events.getEvents()) if (e.id == id) return &e;
        return nullptr;
    }

    void printAll() {
        SimpleDate t = today();
        char buf[160];
        snprintf(buf, sizeof(buf), "\nHoje: %02d/%02d/%04d\n\n--- TAREFAS ---\n", t.day, t.month, t.year);
        std::string out = buf;
        if (tasks.getTasks().empty()) out += "(vazia)\n";
        for (const auto &task : tasks.getTasks()) {
            snprintf(buf, sizeof(buf), "#%u [%c] %s", (unsigned)task.id, task.completed ? 'x' : ' ',
                     task.priority == Priority::PRIORITY_HIGH ? "! " : "");
            out += buf + task.title + (task.priority == Priority::PRIORITY_LOW ? " (baixa)" : "") + "\n";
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

        if (cmd == "help" || cmd == "ajuda") { print(helpText()); return Result(false, "[OK] Ajuda na tela e no Serial."); }
        if (cmd == "listar" || cmd == "list") { printAll(); return Result(false, "[OK] Lista enviada ao Serial."); }

        // Tarefas
        if (startsWith(cmd, "add-task", arg)) {
            Priority p = takeBangs(arg);
            if (arg.empty()) return err("Use: add-task <titulo>");
            return ok("Tarefa #%u criada.", tasks.addTask(arg, p));
        }
        if (startsWith(cmd, "prio-task", arg)) {
            std::string level;
            Priority p;
            if (!splitId(arg, id, level) || !parsePriority(level, p)) return err("Use: prio-task <id> alta|normal|baixa");
            if (!tasks.setPriority(id, p)) return err("Tarefa nao encontrada.");
            char buf[64];
            snprintf(buf, sizeof(buf), "[OK] Tarefa #%u: prioridade %s.", (unsigned)id, priorityName(p));
            return Result(true, buf);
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

        if (startsWith(cmd, "edit-task", arg)) {
            if (!splitId(arg, id, a) || a.empty()) return err("Use: edit-task <id> <titulo>");
            if (!tasks.renameTask(id, a)) return err("Tarefa nao encontrada.");
            return ok("Tarefa #%u editada.", id);
        }

        // Notas
        if (startsWith(cmd, "add-note", arg)) {
            if (arg.empty()) return err("Use: add-note <titulo> | <texto>");
            if (!splitPipe(arg, a, b)) { a = arg; b = ""; }
            return ok("Nota #%u criada.", notes.addNote(a, b));
        }
        if (startsWith(cmd, "edit-note", arg)) {
            bool pipe;
            std::string rest;
            if (!splitId(arg, id, rest) || rest.empty()) return err("Use: edit-note <id> <titulo> | <texto>");
            const Note *n = notes.getNote(id);
            if (!n) return err("Nota nao encontrada.");
            splitEdit(rest, a, b, pipe);
            std::string title = a.empty() ? n->title : a;
            std::string content = pipe ? b : n->content;  // com "|", texto vazio apaga o texto
            notes.updateNote(id, title, content);
            return ok("Nota #%u editada.", id);
        }
        if (startsWith(cmd, "del-note", arg)) {
            if (!parseId(arg, id)) return err("Use: del-note <id>");
            if (!notes.deleteNote(id)) return err("Nota nao encontrada.");
            return ok("Nota #%u apagada.", id);
        }

        // Eventos
        if (startsWith(cmd, "add-event", arg)) {
            SimpleDate date;
            if (!splitPipe(arg, a, b)) return err("Use: add-event <titulo> | <data>");
            if (!parseDate(b, false, date)) return badDate();
            return dated("Evento", events.addEvent(a, date), "criado", date, false);
        }
        if (startsWith(cmd, "add-bday", arg)) {
            SimpleDate date;
            if (!splitPipe(arg, a, b)) return err("Use: add-bday <titulo> | <data>");
            if (!parseDate(b, true, date)) return badDate();
            return dated("Aniversario", events.addEvent(a, date, true), "criado", date, true);
        }
        if (startsWith(cmd, "edit-event", arg)) {
            bool pipe;
            std::string rest;
            const char *use = "Use: edit-event <id> <titulo> | <data>";
            if (!splitId(arg, id, rest) || rest.empty()) return err(use);
            const Event *e = findEvent(id);
            if (!e) return err("Evento nao encontrado.");
            splitEdit(rest, a, b, pipe);
            if (a.empty() && b.empty()) return err("Nada para mudar.");
            SimpleDate date = e->targetDate;
            if (!b.empty() && !parseDate(b, e->annual, date)) return badDate();
            bool annual = e->annual;
            events.updateEvent(id, a.empty() ? e->title : a, date);
            if (!b.empty()) return dated(annual ? "Aniversario" : "Evento", id, "editado", date, annual);
            return ok(annual ? "Aniversario #%u editado." : "Evento #%u editado.", id);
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
