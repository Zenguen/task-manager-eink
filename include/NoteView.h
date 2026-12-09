#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "EventManager.h"
#include "Screen.h"
#include "TaskManager.h"
#include "TaskView.h"
#include "TextLayout.h"

// Composição da nota na tela de leitura (C++ puro): checklists voláteis e shortcodes
// {{evento:N}} e {{tasks:...}}. O texto salvo nunca muda. Spec: docs/specs/05-shortcodes-e-checklists.md
namespace NoteView {

enum Action { NONE, CHECK, TASK };

struct Line {
    std::string text;
    std::string right;  // contextos da tarefa, em cinza
    RowStyle style;
    Action action;
    uint32_t ref;  // CHECK: índice do item da checklist; TASK: id da tarefa
    Line(const std::string &t = "", RowStyle s = RowStyle::NORMAL, Action a = NONE, uint32_t r = 0)
        : text(t), style(s), action(a), ref(r) {}
};

enum BlockKind { TEXT, CHECKBOX, TASKS };
struct Block {
    BlockKind kind;
    std::string text;  // TEXT: texto; CHECKBOX: texto do item; TASKS: argumento ("3,5" ou "@casa")
    bool checked;      // CHECKBOX: estado escrito no texto
};

inline bool startsWithAt(const std::string &s, size_t pos, const char *p) { return s.compare(pos, strlen(p), p) == 0; }

inline bool isCheckMarker(const std::string &s, size_t pos) {
    return startsWithAt(s, pos, "- [ ] ") || startsWithAt(s, pos, "- [x] ") || startsWithAt(s, pos, "- [X] ");
}

inline std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t");
    return s.substr(a, b - a + 1);
}

// {{nome:arg}} em pos, com um dos nomes aceitos -> arg e fim (depois de "}}")
inline bool shortcodeAt(const std::string &s, size_t pos, const char *const *names, std::string &arg, size_t &end) {
    if (!startsWithAt(s, pos, "{{")) return false;
    for (const char *const *n = names; *n; n++) {
        size_t p = pos + 2 + strlen(*n);
        if (!startsWithAt(s, pos + 2, *n) || p >= s.size() || s[p] != ':') continue;
        size_t close = s.find("}}", p + 1);
        if (close == std::string::npos) return false;
        arg = trim(s.substr(p + 1, close - p - 1));
        end = close + 2;
        return !arg.empty();
    }
    return false;
}

static const char *const TASK_NAMES[] = {"tasks", "task", "tarefas", nullptr};
static const char *const EVENT_NAMES[] = {"evento", "event", nullptr};

inline void pushText(std::vector<Block> &out, const std::string &t) {
    std::string s = trim(t);
    if (s.empty()) return;
    Block b = {TEXT, s, false};
    out.push_back(b);
}

// Divide uma linha (sem '\n') em blocos
inline void splitLine(const std::string &line, std::vector<Block> &out) {
    size_t i = 0, start = 0;
    bool inCheck = false, checked = false;
    auto flush = [&](size_t endPos) {
        std::string piece = line.substr(start, endPos - start);
        if (inCheck) {
            Block b = {CHECKBOX, trim(piece), checked};
            out.push_back(b);
        } else {
            pushText(out, piece);
        }
    };
    if (isCheckMarker(line, 0)) {
        inCheck = true;
        checked = line[3] != ' ';
        start = i = 6;
    }
    while (i < line.size()) {
        std::string arg;
        size_t end;
        if (line[i] == '-' && i > 0 && line[i - 1] == ' ' && isCheckMarker(line, i)) {
            flush(i);
            inCheck = true;
            checked = line[i + 3] != ' ';
            start = i = i + 6;
            continue;
        }
        if (shortcodeAt(line, i, TASK_NAMES, arg, end)) {
            flush(i);
            Block b = {TASKS, arg, false};
            out.push_back(b);
            inCheck = false;
            start = i = end;
            continue;
        }
        i++;
    }
    flush(line.size());
}

inline std::vector<Block> parse(const std::string &content) {
    std::vector<Block> out;
    size_t start = 0;
    for (;;) {
        size_t nl = content.find('\n', start);
        splitLine(content.substr(start, nl == std::string::npos ? std::string::npos : nl - start), out);
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return out;
}

// Troca {{evento:N}} por "Título (em N d)"
inline std::string expandEvents(const std::string &s, const EventManager &events, const SimpleDate &today) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        std::string arg;
        size_t end;
        if (shortcodeAt(s, i, EVENT_NAMES, arg, end)) {
            char *e = nullptr;
            unsigned long id = strtoul(arg.c_str(), &e, 10);
            const Event *ev = nullptr;
            if (*e == '\0') for (const auto &x : events.getEvents()) if (x.id == id) ev = &x;
            char buf[48];
            if (!ev) {
                snprintf(buf, sizeof(buf), "(evento #%s não existe)", arg.c_str());
                out += buf;
            } else {
                long d = EventManager::daysUntil(*ev, today);
                if (d < 0) snprintf(buf, sizeof(buf), " (passou)");
                else if (d == 0) snprintf(buf, sizeof(buf), " (hoje)");
                else if (d == 1) snprintf(buf, sizeof(buf), " (amanhã)");
                else snprintf(buf, sizeof(buf), " (em %ld d)", d);
                out += ev->title + buf;
            }
            i = end;
            continue;
        }
        out += s[i++];
    }
    return out;
}

struct TaskRef {
    const Task *task;  // nullptr: id não existe
    std::string raw;   // como foi escrito
};

inline const Task *findTask(const TaskManager &tasks, uint32_t id) {
    for (const auto &t : tasks.getTasks()) if (t.id == id) return &t;
    return nullptr;
}

// Tarefas de um {{tasks:...}}: ids separados por vírgula ou um @contexto
inline std::vector<TaskRef> taskRefs(const std::string &arg, const TaskManager &tasks) {
    std::vector<TaskRef> ids;
    if (arg[0] == '@') {
        for (int pass = 0; pass < 2; pass++)  // pendentes primeiro
            for (const auto &t : tasks.getTasks())
                if (t.completed == (pass == 1) && t.hasContext(arg)) {
                    TaskRef r = {&t, ""};
                    ids.push_back(r);
                }
        size_t pending = 0;
        while (pending < ids.size() && !ids[pending].task->completed) pending++;
        std::stable_sort(ids.begin(), ids.begin() + pending,
                         [](const TaskRef &a, const TaskRef &b) { return Task::byPriority(a.task, b.task); });
        return ids;
    }
    size_t start = 0;
    for (;;) {
        size_t comma = arg.find(',', start);
        std::string one = trim(arg.substr(start, comma == std::string::npos ? std::string::npos : comma - start));
        char *e = nullptr;
        unsigned long id = strtoul(one.c_str(), &e, 10);
        TaskRef r = {(!one.empty() && *e == '\0') ? findTask(tasks, (uint32_t)id) : nullptr, one};
        ids.push_back(r);
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    return ids;
}

// Item marcável: prefixo + texto inteiro (as linhas seguintes usam a largura toda)
inline void pushItem(std::vector<Line> &out, const TextMeasurer &m, const std::string &prefix, const std::string &text,
                     Action a, uint32_t ref) {
    std::vector<std::string> w = TextLayout::wrap(m, text, Screen::CONTENT_TEXT_W - m.width(prefix));
    out.push_back(Line(prefix + (w.empty() ? std::string() : w[0]), RowStyle::NORMAL, a, ref));
    std::string rest;
    for (size_t i = 1; i < w.size(); i++) rest += (i > 1 ? " " : "") + w[i];
    if (rest.empty()) return;
    std::vector<std::string> more = TextLayout::wrap(m, rest, Screen::CONTENT_TEXT_W);
    for (size_t i = 0; i < more.size(); i++) out.push_back(Line(more[i], RowStyle::NORMAL, a, ref));
}

// flipped: índices de itens da checklist marcados/desmarcados na memória (invertem o estado do texto)
inline std::vector<Line> layout(const std::string &content, const TextMeasurer &m, const TaskManager &tasks,
                                const EventManager &events, const SimpleDate &today, const std::set<int> &flipped) {
    std::vector<Line> out;
    std::vector<Block> blocks = parse(content);
    int checkIndex = 0;
    for (size_t b = 0; b < blocks.size(); b++) {
        const Block &bl = blocks[b];
        if (bl.kind == TEXT) {
            std::vector<std::string> w = TextLayout::wrap(m, expandEvents(bl.text, events, today), Screen::CONTENT_TEXT_W);
            for (size_t i = 0; i < w.size(); i++) out.push_back(Line(w[i]));
        } else if (bl.kind == CHECKBOX) {
            bool on = bl.checked != (flipped.count(checkIndex) > 0);
            pushItem(out, m, on ? "[x] " : "[  ] ", expandEvents(bl.text, events, today), CHECK, (uint32_t)checkIndex);
            checkIndex++;
        } else {
            std::vector<TaskRef> ids = taskRefs(bl.text, tasks);
            if (ids.empty()) out.push_back(Line("(nenhuma tarefa " + bl.text + ")", RowStyle::MUTED));
            for (size_t i = 0; i < ids.size(); i++) {
                const Task *t = ids[i].task;
                if (!t) {
                    out.push_back(Line("(tarefa #" + ids[i].raw + " não existe)", RowStyle::MUTED));
                    continue;
                }
                char buf[24];
                snprintf(buf, sizeof(buf), "%s #%u ", t->completed ? "[x]" : "[  ]", (unsigned)t->id);
                std::vector<Row> rows = TaskView::rows(*t, buf, m);
                for (size_t k = 0; k < rows.size(); k++) {
                    Line ln(rows[k].left, rows[k].style, TASK, t->id);
                    ln.right = rows[k].right;
                    out.push_back(ln);
                }
            }
        }
    }
    return out;
}

// Linhas do mesmo item (tarefa ou checklist de várias linhas); texto comum: cada linha é um item
inline bool sameUnit(const Line &a, const Line &b) { return a.action != NONE && a.action == b.action && a.ref == b.ref; }
inline int unitStart(const std::vector<Line> &l, int i) {
    while (i > 0 && sameUnit(l[i - 1], l[i])) i--;
    return i;
}
inline int unitEnd(const std::vector<Line> &l, int i) {
    while (i + 1 < (int)l.size() && sameUnit(l[i], l[i + 1])) i++;
    return i;
}

inline bool interactive(const std::vector<Line> &lines) {
    for (size_t i = 0; i < lines.size(); i++) if (lines[i].action != NONE) return true;
    return false;
}

}  // namespace NoteView
