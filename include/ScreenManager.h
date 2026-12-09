#pragma once
#include <algorithm>
#include <set>
#include <cstdio>
#include <string>
#include <vector>

#include "CommandProcessor.h"
#include "EventManager.h"
#include "HelpText.h"
#include "InputService.h"
#include "NoteManager.h"
#include "NoteView.h"
#include "Search.h"
#include "Screen.h"
#include "TaskManager.h"
#include "TaskView.h"
#include "TextLayout.h"

// Máquina de estados das telas (C++ puro, testada no PC).
// Recebe InputEvent, guarda estado/cursores/filtros/linha de comando e monta a Screen.
// Spec: docs/specs/01-telas-e-entrada.md
class ScreenManager {
public:
    enum State { HOME, TASKS, EVENTS, NOTES, READ_NOTE, HELP, SEARCH, STATE_COUNT };
    enum EventFilter { FILTER_ALL, FILTER_EVENTS_ONLY, FILTER_BIRTHDAYS_ONLY };

    // O que mudou, para o main.cpp decidir quando redesenhar
    enum Change {
        NO_CHANGE,
        NAV,           // navegação: redesenha na hora
        TYPING,        // digitação no rodapé: espera 300 ms
        DATA,          // dados mudaram por comando: espera 1 s
        FULL_REFRESH,  // "refresh": completa na hora
        SCREEN_TEST    // "teste-tela": padrões de diagnóstico, depois completa
    };

    static const size_t MAX_LINE = 300;

    ScreenManager(TaskManager &t, NoteManager &n, EventManager &e, CommandProcessor &cmd, const TextMeasurer &m)
        : tasks(t), notes(n), events(e), commands(cmd), measure(m) {
        for (int i = 0; i < STATE_COUNT; i++) { sel[i] = 0; top[i] = 0; selKey[i] = Item(); }
    }

    // ---------- Entrada ----------
    void setNow(const DateTime &dt) {
        bool dayChanged = !(dt.date == now.date);
        now = dt;
        if (dayChanged) resyncAll();  // a ordem dos eventos depende do dia
    }
    const DateTime &getNow() const { return now; }

    State state() const { return current; }
    const std::string &line() const { return lineBuf; }
    EventFilter eventFilter() const { return evFilter; }
    const std::string &taskContext() const { return ctxFilter; }
    int cursor() const { return sel[current]; }

    Change handle(const InputEvent &ev) {
        if (ev.type == InputType::CHAR) return handleChar(ev.ch);
        footerMsg.clear();
        switch (ev.type) {
        case InputType::UP:     return move(-1, false);
        case InputType::DOWN:   return move(+1, false);
        case InputType::LEFT:   return side(-1);
        case InputType::RIGHT:  return side(+1);
        case InputType::SELECT: return select();
        case InputType::BACK:   return back();
        default:                return NO_CHANGE;
        }
    }

    // Clique do botão GPIO21: próximo item, voltando ao primeiro no fim (é o único jeito de subir)
    Change buttonClick() {
        footerMsg.clear();
        return move(+1, true);
    }

    // ---------- Saída ----------
    // battery: 0..100, ou -1 para não mostrar
    Screen build(int battery = -1) const {
        Screen s;
        s.state = current;
        buildHeader(s, battery);
        switch (current) {
        case HOME:      buildHome(s); break;
        case TASKS:
        case EVENTS:
        case NOTES:
        case SEARCH:    buildList(s); break;
        case READ_NOTE: buildReadNote(s); break;
        case HELP:
            for (int r = 0; r < Screen::CONTENT_ROWS && top[HELP] + r < (int)helpRows().size(); r++)
                s.content(r) = helpRows()[top[HELP] + r];
            break;
        default: break;
        }
        buildFooter(s);
        return s;
    }

    static std::string daysLabel(long days) {
        if (days < 0) return "passou";
        if (days == 0) return "hoje";
        if (days == 1) return "amanhã";
        char buf[24];
        snprintf(buf, sizeof(buf), "%ld d", days);
        return buf;
    }

private:
    enum ItemKind { ITEM_NONE, ITEM_SECTION, ITEM_FILTER, ITEM_TASK, ITEM_EVENT, ITEM_NOTE };
    struct Item {
        ItemKind kind;
        uint32_t id;
        Item(ItemKind k = ITEM_NONE, uint32_t i = 0) : kind(k), id(i) {}
        bool operator==(const Item &o) const { return kind == o.kind && id == o.id; }
    };

    TaskManager &tasks;
    NoteManager &notes;
    EventManager &events;
    CommandProcessor &commands;
    const TextMeasurer &measure;

    DateTime now;
    State current = HOME;
    int sel[STATE_COUNT];   // cursor (índice do item)
    int top[STATE_COUNT];   // primeiro item visível (READ_NOTE: primeira linha visível)
    Item selKey[STATE_COUNT];  // item selecionado, para manter o cursor nele quando a lista muda
    std::string ctxFilter;  // "" = todos
    EventFilter evFilter = FILTER_ALL;
    uint32_t openNote = 0;
    State beforeHelp = HOME;  // para onde a ajuda volta
    std::string query;        // texto da busca (spec 10)
    State searchBack = HOME;  // para onde a busca volta
    State noteBack = NOTES;   // para onde Ler nota volta (Notas ou Busca)
    mutable std::vector<Row> helpCache;  // linhas da ajuda (dependem só da fonte)
    std::string lineBuf;
    std::string footerMsg;
    std::set<int> noteFlipped;  // checklist volátil da nota aberta (spec 05)
    std::string noteSnapshot;   // texto da nota quando foi aberta: se mudar, o estado volátil some

    // ---------- Listas ----------
    std::vector<const Task *> visibleTasks() const { return orderedTasks(ctxFilter); }

    std::vector<const Task *> orderedTasks(const std::string &ctx) const {
        std::vector<const Task *> out;
        for (int pass = 0; pass < 2; pass++)  // pendentes antes das concluídas
            for (const auto &t : tasks.getTasks())
                if (t.completed == (pass == 1) && (ctx.empty() || t.hasContext(ctx))) out.push_back(&t);
        size_t pending = 0;
        while (pending < out.size() && !out[pending]->completed) pending++;
        std::stable_sort(out.begin(), out.begin() + pending, Task::byPriority);  // spec 09
        return out;
    }

    std::vector<EventManager::DatedEvent> visibleEvents() const {
        std::vector<EventManager::DatedEvent> out;
        for (const auto &de : events.sortedByProximity(now.date)) {
            bool annual = de.second->annual;
            if (evFilter == FILTER_EVENTS_ONLY && annual) continue;
            if (evFilter == FILTER_BIRTHDAYS_ONLY && !annual) continue;
            out.push_back(de);
        }
        return out;
    }

    std::vector<Item> items(State st) const {
        std::vector<Item> out;
        switch (st) {
        case HOME: {
            std::vector<HomeLine> lines = homeLines();
            for (size_t i = 0; i < lines.size(); i++) if (lines[i].item.kind != ITEM_NONE) out.push_back(lines[i].item);
            break;
        }
        case TASKS: {
            out.push_back(Item(ITEM_FILTER));
            std::vector<const Task *> l = visibleTasks();
            for (size_t i = 0; i < l.size(); i++) out.push_back(Item(ITEM_TASK, l[i]->id));
            break;
        }
        case EVENTS: {
            out.push_back(Item(ITEM_FILTER));
            std::vector<EventManager::DatedEvent> l = visibleEvents();
            for (size_t i = 0; i < l.size(); i++) out.push_back(Item(ITEM_EVENT, l[i].second->id));
            break;
        }
        case NOTES:
            for (const auto &n : notes.getNotes()) out.push_back(Item(ITEM_NOTE, n.id));
            break;
        case SEARCH: {
            bool fuzzy;
            out = searchResults(fuzzy);
            break;
        }
        default: break;
        }
        return out;
    }

    // Resultados da busca: exatos; se não houver nenhum, os parecidos (spec 10)
    std::vector<Item> searchResults(bool &fuzzy) const {
        std::vector<Item> out;
        std::vector<std::string> ws = Search::words(query);
        for (int pass = 0; pass < 2 && out.empty(); pass++) {
            fuzzy = pass == 1;
            std::vector<const Task *> tl = orderedTasks("");
            for (size_t i = 0; i < tl.size(); i++)
                if (Search::matches(ws, Search::normalize(tl[i]->title), fuzzy)) out.push_back(Item(ITEM_TASK, tl[i]->id));
            for (const auto &de : events.sortedByProximity(now.date))
                if (Search::matches(ws, Search::normalize(de.second->title), fuzzy))
                    out.push_back(Item(ITEM_EVENT, de.second->id));
            for (const auto &n : notes.getNotes())
                if (Search::matches(ws, Search::normalize(n.title + "\n" + n.content), fuzzy))
                    out.push_back(Item(ITEM_NOTE, n.id));
        }
        return out;
    }

    // Linha do texto da nota que contém uma das palavras; senão, a primeira linha com texto
    std::string noteSnippet(const Note &n) const {
        std::vector<std::string> ws = Search::words(query);
        std::string first;
        size_t i = 0;
        while (i <= n.content.size()) {
            size_t nl = n.content.find('\n', i);
            if (nl == std::string::npos) nl = n.content.size();
            std::string line = CommandProcessor::trim(n.content.substr(i, nl - i));
            if (!line.empty()) {
                if (first.empty()) first = line;
                std::string norm = Search::normalize(line);
                for (size_t k = 0; k < ws.size(); k++) {
                    std::vector<std::string> one(1, ws[k]);
                    if (Search::matches(one, norm, true)) return line;
                }
            }
            i = nl + 1;
        }
        return first;
    }

    Change startSearch(const std::string &q) {
        if (q.empty()) return fail("Use: busca <texto>");
        if (current != SEARCH && current != HELP && !(current == READ_NOTE && noteBack == SEARCH)) searchBack = current;
        query = q;
        sel[SEARCH] = 0;
        top[SEARCH] = 0;
        selKey[SEARCH] = Item();
        return goTo(SEARCH);
    }

    std::vector<NoteView::Line> noteLines() const {
        const Note *n = notes.getNote(openNote);
        if (!n || n->content.empty()) return std::vector<NoteView::Line>();
        return NoteView::layout(n->content, measure, tasks, events, now.date, noteFlipped);
    }

    // Depois de uma mudança na lista: mantém o cursor no mesmo item (pelo id) ou na mesma posição
    void resync(State st) {
        if (st == READ_NOTE || st == HELP) return;
        std::vector<Item> l = items(st);
        int found = -1;
        for (size_t i = 0; i < l.size(); i++) if (l[i] == selKey[st]) { found = (int)i; break; }
        if (found >= 0) sel[st] = found;
        if (sel[st] >= (int)l.size()) sel[st] = (int)l.size() - 1;
        if (sel[st] < 0) sel[st] = 0;
        selKey[st] = l.empty() ? Item() : l[sel[st]];
        ensureVisible(st, l);
    }

    void resyncAll() {
        for (int st = 0; st < STATE_COUNT; st++) resync(static_cast<State>(st));
        if (current == READ_NOTE && !notes.getNote(openNote)) current = NOTES;
        const Note *n = notes.getNote(openNote);
        if (n && n->content != noteSnapshot) { noteFlipped.clear(); noteSnapshot = n->content; }
        int total = (int)noteLines().size();
        if (sel[READ_NOTE] >= total) sel[READ_NOTE] = std::max(0, total - 1);
    }

    // Ajusta a rolagem para o item selecionado caber nas 15 linhas
    void ensureVisible(State st, const std::vector<Item> &l) {
        if (st == HOME) { top[st] = 0; return; }
        if (sel[st] < top[st]) top[st] = sel[st];
        for (;;) {
            int used = 0;
            for (int i = top[st]; i <= sel[st] && i < (int)l.size(); i++) used += itemHeight(l[i], st);
            if (used <= Screen::CONTENT_ROWS || top[st] >= sel[st]) break;
            top[st]++;
        }
        if (top[st] < 0) top[st] = 0;
    }

    // ---------- Navegação ----------
    Change move(int delta, bool wrap) {
        if (current == READ_NOTE) {  // nota com itens marcáveis: cursor por linha
            std::vector<NoteView::Line> lines = noteLines();
            if (NoteView::interactive(lines)) {  // anda por item: um item de várias linhas é uma parada (spec 07)
                int n = (int)lines.size();
                int s = sel[READ_NOTE];
                if (delta > 0) {
                    int next = NoteView::unitEnd(lines, s) + 1;
                    if (next >= n) {
                        if (!wrap) return NO_CHANGE;
                        next = 0;
                    }
                    s = next;
                } else {
                    if (s == 0) return NO_CHANGE;
                    s = NoteView::unitStart(lines, s - 1);
                }
                sel[READ_NOTE] = s;
                int end = NoteView::unitEnd(lines, s);
                if (end >= top[READ_NOTE] + Screen::CONTENT_ROWS) top[READ_NOTE] = end - Screen::CONTENT_ROWS + 1;
                if (s < top[READ_NOTE]) top[READ_NOTE] = s;
                return NAV;
            }
        }
        if (current == READ_NOTE || current == HELP) {  // textos: rolam uma linha
            int total = current == HELP ? (int)helpRows().size() : (int)noteLines().size();
            int maxTop = std::max(0, total - Screen::CONTENT_ROWS);
            int t = top[current] + delta;
            if (wrap && t > maxTop) t = 0;
            t = std::max(0, std::min(maxTop, t));
            if (t == top[current]) return NO_CHANGE;
            top[current] = t;
            return NAV;
        }
        std::vector<Item> l = items(current);
        if (l.empty()) return NO_CHANGE;
        int s = sel[current] + delta;
        if (wrap && s >= (int)l.size()) s = 0;
        s = std::max(0, std::min((int)l.size() - 1, s));
        if (s == sel[current]) return NO_CHANGE;
        sel[current] = s;
        selKey[current] = l[s];
        ensureVisible(current, l);
        return NAV;
    }

    Change goTo(State st) {
        current = st;
        resync(st);
        return NAV;
    }

    // Esquerda/direita: seção anterior/próxima (Início → Tarefas → Eventos → Notas); na nota: nota vizinha
    Change side(int delta) {
        if (current == HELP || current == SEARCH) return NO_CHANGE;
        if (current == READ_NOTE) {
            const std::vector<Note> &l = notes.getNotes();
            for (size_t i = 0; i < l.size(); i++) {
                if (l[i].id != openNote) continue;
                int j = (int)i + delta;
                if (j < 0 || j >= (int)l.size()) return NO_CHANGE;
                return openNoteId(l[j].id);
            }
            return NO_CHANGE;
        }
        static const State order[] = {HOME, TASKS, EVENTS, NOTES};
        int idx = 0;
        for (int i = 0; i < 4; i++) if (order[i] == current) idx = i;
        return goTo(order[((idx + delta) % 4 + 4) % 4]);
    }

    Change openNoteId(uint32_t id) {
        if (!notes.getNote(id)) return NO_CHANGE;
        openNote = id;
        top[READ_NOTE] = 0;
        sel[READ_NOTE] = 0;
        noteFlipped.clear();  // checklist volta ao que está no texto
        noteSnapshot = notes.getNote(id)->content;
        current = READ_NOTE;
        noteBack = NOTES;
        // Na volta, o cursor de Notas fica nesta nota
        selKey[NOTES] = Item(ITEM_NOTE, id);
        resync(NOTES);
        return NAV;
    }

    Change select() {
        if (current == READ_NOTE) return selectInNote();
        std::vector<Item> l = items(current);
        if (current == HELP || l.empty()) return NO_CHANGE;
        const Item &it = l[sel[current]];
        switch (it.kind) {
        case ITEM_SECTION: return goTo(static_cast<State>(it.id));
        case ITEM_FILTER:
            if (current == TASKS) cycleContext();
            else evFilter = static_cast<EventFilter>((evFilter + 1) % 3);
            resync(current);
            return NAV;
        case ITEM_TASK:
            if (!tasks.toggleTask(it.id)) return NO_CHANGE;
            if (current == HOME) {  // a tarefa some do Início: avisa no rodapé
                char buf[48];
                snprintf(buf, sizeof(buf), "[OK] Tarefa #%u concluída.", (unsigned)it.id);
                footerMsg = buf;
            }
            resyncAll();
            return NAV;
        case ITEM_EVENT:  // no Início e na Busca: abre Eventos com o cursor no evento
            if (current != HOME && current != SEARCH) return NO_CHANGE;
            evFilter = FILTER_ALL;
            selKey[EVENTS] = it;
            return goTo(EVENTS);
        case ITEM_NOTE: {
            bool fromSearch = current == SEARCH;
            Change c = openNoteId(it.id);
            if (fromSearch) noteBack = SEARCH;
            return c;
        }
        default: return NO_CHANGE;
        }
    }

    Change selectInNote() {
        std::vector<NoteView::Line> lines = noteLines();
        if (sel[READ_NOTE] >= (int)lines.size()) return NO_CHANGE;
        const NoteView::Line &ln = lines[sel[READ_NOTE]];
        if (ln.action == NoteView::CHECK) {
            int k = (int)ln.ref;
            if (noteFlipped.count(k)) noteFlipped.erase(k);
            else noteFlipped.insert(k);
            return NAV;
        }
        if (ln.action == NoteView::TASK) {
            if (!tasks.toggleTask(ln.ref)) return NO_CHANGE;
            const Task *t = findTask(ln.ref);
            char buf[48];
            snprintf(buf, sizeof(buf), "[OK] Tarefa #%u %s.", (unsigned)ln.ref, t && t->completed ? "concluída" : "reaberta");
            footerMsg = buf;
            resyncAll();
            return NAV;
        }
        return NO_CHANGE;
    }

    std::vector<std::string> allContexts() const {
        std::vector<std::string> all;
        for (const auto &t : tasks.getTasks()) {
            std::vector<std::string> c = t.contexts();
            all.insert(all.end(), c.begin(), c.end());
        }
        std::sort(all.begin(), all.end());
        all.erase(std::unique(all.begin(), all.end()), all.end());
        return all;
    }

    void cycleContext() {
        std::vector<std::string> all = allContexts();
        // todos -> primeiro contexto -> ... -> último -> todos (ordem alfabética)
        if (ctxFilter.empty()) { ctxFilter = all.empty() ? "" : all[0]; return; }
        std::vector<std::string>::iterator it = std::upper_bound(all.begin(), all.end(), ctxFilter);
        ctxFilter = (it == all.end()) ? "" : *it;
    }

    Change back() {
        if (!lineBuf.empty()) { lineBuf.clear(); return TYPING; }
        if (current == HELP) return goTo(beforeHelp);
        if (current == SEARCH) return goTo(searchBack);
        if (current == READ_NOTE) return goTo(noteBack);
        if (current != HOME) return goTo(HOME);
        return NAV;  // o rodapé pode ter sido limpo
    }

    // ---------- Linha de comando ----------
    Change handleChar(char c) {
        if (c == '\n') {
            if (lineBuf.empty()) { footerMsg.clear(); return select(); }
            std::string cmd = lineBuf;
            lineBuf.clear();
            footerMsg.clear();
            return runLine(CommandProcessor::trim(cmd));
        }
        if (c == '\b') {
            if (lineBuf.empty()) return NO_CHANGE;
            TextLayout::popCodePoint(lineBuf);
            return TYPING;
        }
        if (static_cast<uint8_t>(c) < 0x20) return NO_CHANGE;  // outros controles
        if (lineBuf.size() >= MAX_LINE) return NO_CHANGE;
        footerMsg.clear();
        lineBuf += c;
        return TYPING;
    }

    Change runLine(const std::string &cmd) {
        std::string arg;
        if (!commands.awaitingConfirmation()) {
            if (cmd == "next")   { move(+1, false); return NAV; }
            if (cmd == "prev")   { move(-1, false); return NAV; }
            if (cmd == "ok")     { select(); return NAV; }
            if (cmd == "voltar") { back(); return NAV; }
            if (cmd == "refresh") return FULL_REFRESH;
            if (cmd == "teste-tela") { footerMsg = "[OK] Teste da tela feito. Veja o Serial."; return SCREEN_TEST; }
            if (cmd == "help" || cmd == "ajuda") {
                commands.execute(cmd);  // também imprime no Serial
                if (current != HELP) beforeHelp = current;
                current = HELP;
                top[HELP] = 0;
                footerMsg = "Esc fecha a ajuda.";
                return NAV;
            }
            if (CommandProcessor::startsWith(cmd, "edit", arg)) return editCurrent(arg);
            if (CommandProcessor::startsWith(cmd, "nota", arg)) return noteFromEvent(arg);
            if (CommandProcessor::startsWith(cmd, "prio", arg)) return priorityCurrent(arg);
            if (CommandProcessor::startsWith(cmd, "busca", arg)) return startSearch(arg);
            if (!cmd.empty() && cmd[0] == '/') return startSearch(CommandProcessor::trim(cmd.substr(1)));
            if (CommandProcessor::startsWith(cmd, "page", arg)) {
                static const State order[] = {HOME, TASKS, EVENTS, NOTES};
                if (arg.empty()) return side(+1);
                int p = atoi(arg.c_str());
                if (p < 1 || p > 4) return fail("Use: page <1-4>");
                return goTo(order[p - 1]);
            }
            if (CommandProcessor::startsWith(cmd, "abrir", arg)) {
                uint32_t id;
                if (!CommandProcessor::parseId(arg, id) || openNoteId(id) == NO_CHANGE) return fail("Nota nao encontrada.");
                return NAV;
            }
            if (CommandProcessor::startsWith(cmd, "filtro", arg)) {
                if (arg == "todos") evFilter = FILTER_ALL;
                else if (arg == "eventos") evFilter = FILTER_EVENTS_ONLY;
                else if (arg == "aniversarios") evFilter = FILTER_BIRTHDAYS_ONLY;
                else return fail("Use: filtro todos|eventos|aniversarios");
                current = EVENTS;
                resync(EVENTS);
                return NAV;
            }
            if (CommandProcessor::startsWith(cmd, "contexto", arg)) {
                if (arg == "todos") ctxFilter.clear();
                else if (arg.size() > 1 && arg[0] == '@') ctxFilter = arg;
                else return fail("Use: contexto <@tag|todos>");
                current = TASKS;
                resync(TASKS);
                return NAV;
            }
        }
        return runData(cmd);
    }

    Change runData(const std::string &cmd) {
        CommandProcessor::Result r = commands.execute(cmd);
        footerMsg = r.response;
        if (r.dataChanged) { resyncAll(); return DATA; }
        return NAV;
    }

    // ---------- Edição do item do cursor (spec 03) ----------
    // Item sob o cursor em Tarefas/Eventos/Notas, ou a nota aberta
    bool editTarget(Item &out) const {
        if (current == READ_NOTE) {
            if (!notes.getNote(openNote)) return false;
            out = Item(ITEM_NOTE, openNote);
            return true;
        }
        if (current != HOME && current != TASKS && current != EVENTS && current != NOTES && current != SEARCH) return false;
        std::vector<Item> l = items(current);
        if (l.empty()) return false;
        out = l[sel[current]];
        return out.kind == ITEM_TASK || out.kind == ITEM_EVENT || out.kind == ITEM_NOTE;
    }

    // Texto atual do item, no formato que "edit <texto>" aceita
    std::string editText(const Item &it) const {
        if (it.kind == ITEM_TASK) return findTask(it.id)->title;
        if (it.kind == ITEM_NOTE) {
            const Note *n = notes.getNote(it.id);
            return n->title + " | " + n->content;
        }
        const Event *e = findEvent(it.id);
        char buf[16];
        if (e->annual) snprintf(buf, sizeof(buf), "%02d/%02d", e->targetDate.day, e->targetDate.month);
        else snprintf(buf, sizeof(buf), "%02d/%02d/%04d", e->targetDate.day, e->targetDate.month, e->targetDate.year);
        return e->title + " | " + buf;
    }

    // "nota [texto]": nota nova com o evento do cursor já incluído (spec 06)
    Change noteFromEvent(const std::string &arg) {
        Item it;
        const Event *e = nullptr;
        if (editTarget(it) && it.kind == ITEM_EVENT) e = findEvent(it.id);
        if (!e) return fail("Nenhum evento no cursor.");
        char buf[32];
        snprintf(buf, sizeof(buf), "{{evento:%u}}", (unsigned)e->id);
        uint32_t id = notes.addNote(e->title, arg.empty() ? std::string(buf) : std::string(buf) + " " + arg);
        resyncAll();
        openNoteId(id);
        snprintf(buf, sizeof(buf), "[OK] Nota #%u criada.", (unsigned)id);
        footerMsg = buf;
        return DATA;
    }

    Change editCurrent(const std::string &arg) {
        Item it;
        if (!editTarget(it)) return fail("Nenhum item no cursor.");
        if (arg.empty()) {  // "edit" sozinho: pré-preenche a linha para corrigir
            lineBuf = "edit " + editText(it);
            footerMsg.clear();
            return TYPING;
        }
        const char *cmd = it.kind == ITEM_TASK ? "edit-task" : it.kind == ITEM_NOTE ? "edit-note" : "edit-event";
        char buf[32];
        snprintf(buf, sizeof(buf), "%s %u ", cmd, (unsigned)it.id);
        return runData(buf + arg);
    }

    // "prio <nível>": tarefa do cursor, na lista, no Início ou numa linha de {{tasks}} da nota (spec 09)
    Change priorityCurrent(const std::string &arg) {
        uint32_t id = 0;
        if (current == READ_NOTE) {
            std::vector<NoteView::Line> lines = noteLines();
            if (sel[READ_NOTE] < (int)lines.size() && lines[sel[READ_NOTE]].action == NoteView::TASK)
                id = lines[sel[READ_NOTE]].ref;
        } else {
            Item it;
            if (editTarget(it) && it.kind == ITEM_TASK) id = it.id;
        }
        if (!id) return fail("Nenhuma tarefa no cursor.");
        char buf[24];
        snprintf(buf, sizeof(buf), "prio-task %u ", (unsigned)id);
        return runData(buf + arg);
    }

    Change fail(const char *msg) {
        footerMsg = std::string("[ERRO] ") + msg;
        return NAV;
    }

    // ---------- Montagem da tela ----------
    // Texto da esquerda inteiro; o da direita só aparece se couber
    void headerRow(Row &r, const std::string &left, const std::string &right, bool cutLeft) const {
        int rw = right.empty() ? 0 : measure.width(right) + Screen::GAP;
        if (cutLeft) {
            r.left = TextLayout::fit(measure, left, Screen::HEADER_TEXT_W - rw);
            r.right = right;
            return;
        }
        r.left = TextLayout::fit(measure, left, Screen::HEADER_TEXT_W);
        r.right = measure.width(r.left) + rw <= Screen::HEADER_TEXT_W ? right : "";
    }

    // Linha de conteúdo: o texto da direita fica inteiro e o da esquerda é cortado com "..."
    Row contentRow(const std::string &left, const std::string &right = "", bool selected = false,
                   RowStyle st = RowStyle::NORMAL) const {
        int rw = right.empty() ? 0 : measure.width(right) + Screen::GAP;
        return Row(TextLayout::fit(measure, left, Screen::CONTENT_TEXT_W - rw), right, selected, st);
    }

    void buildHeader(Screen &s, int battery) const {
        static const char *weekdays[] = {"Domingo", "Segunda", "Terça", "Quarta", "Quinta", "Sexta", "Sábado"};
        const SimpleDate &d = now.date;
        char buf[48];
        snprintf(buf, sizeof(buf), "%s, %02d/%02d/%04d", d.isValid() ? weekdays[d.weekday()] : "?", d.day, d.month,
                 d.year);
        std::string left = buf;
        snprintf(buf, sizeof(buf), "%02d:%02d", now.hour, now.minute);
        std::string right = buf;
        if (battery >= 0) {
            snprintf(buf, sizeof(buf), "  %d%%", battery);
            right += buf;
        }
        headerRow(s.rows[Screen::HEADER_1], left, right, false);

        static const char *names[] = {"Início", "Tarefas", "Eventos", "Notas", "", "Ajuda", "Busca"};
        if (current == SEARCH) {
            headerRow(s.rows[Screen::HEADER_2], "Busca: " + query, position(), true);
            return;
        }
        if (current == HELP) {
            snprintf(buf, sizeof(buf), "linha %d de %d", top[HELP] + 1, (int)helpRows().size());
            headerRow(s.rows[Screen::HEADER_2], names[HELP], buf, false);
            return;
        }
        if (current == READ_NOTE) {
            const Note *n = notes.getNote(openNote);
            std::string pos;
            std::vector<NoteView::Line> lines = noteLines();
            int total = (int)lines.size();
            bool cursor = NoteView::interactive(lines);
            if (total > Screen::CONTENT_ROWS || cursor) {
                snprintf(buf, sizeof(buf), "linha %d de %d", (cursor ? sel[READ_NOTE] : top[READ_NOTE]) + 1, total);
                pos = buf;
            }
            headerRow(s.rows[Screen::HEADER_2], n ? n->title : "", pos, true);
            return;
        }
        headerRow(s.rows[Screen::HEADER_2], names[current], position(), false);
    }

    // "2 de 5", ou a contagem quando o cursor está no filtro
    std::string position() const {
        if (current == HOME) return "";
        char buf[32];
        if (current == SEARCH) {
            bool fuzzy;
            int n = (int)searchResults(fuzzy).size();
            if (n == 0) return "";
            if (sel[SEARCH] == 0) return plural(n, fuzzy ? "parecido" : "resultado", fuzzy ? "parecidos" : "resultados");
            snprintf(buf, sizeof(buf), "%d de %d", sel[SEARCH] + 1, n);
            return buf;
        }
        std::vector<Item> l = items(current);
        int first = (current == NOTES) ? 0 : 1;  // pula a linha de filtro
        int n = (int)l.size() - first;
        if (n <= 0) return "";
        if (sel[current] < first) {
            const char *what = current == TASKS ? (n == 1 ? "tarefa" : "tarefas") : (n == 1 ? "evento" : "eventos");
            snprintf(buf, sizeof(buf), "%d %s", n, what);
        } else {
            snprintf(buf, sizeof(buf), "%d de %d", sel[current] - first + 1, n);
        }
        return buf;
    }

    static std::string plural(int n, const char *one, const char *many) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%d %s", n, n == 1 ? one : many);
        return buf;
    }

    // ---------- Início: resumo do dia (spec 04) ----------
    struct HomeLine {
        Row row;
        Item item;  // ITEM_NONE: linha que o cursor pula
        HomeLine(const Row &r = Row(), Item i = Item()) : row(r), item(i) {}
    };

    // "amanhã", "sex 11/12" (2 a 6 dias) ou "N d"
    std::string soonLabel(long days, const SimpleDate &d) const {
        if (days < 2 || days > 6) return daysLabel(days);
        static const char *wd[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
        char buf[24];
        snprintf(buf, sizeof(buf), "%s %02d/%02d", wd[d.weekday()], d.day, d.month);
        return buf;
    }

    // As 15 linhas do Início, com o item de cada uma. Fonte única para a tela e para o cursor.
    std::vector<HomeLine> homeLines() const {
        std::vector<HomeLine> out;
        const RowStyle T = RowStyle::TITLE, M = RowStyle::MUTED;
        const int maxToday = 3, maxSoon = 3;

        std::vector<EventManager::DatedEvent> today, soon;
        for (const auto &de : events.sortedByProximity(now.date)) {
            if (de.first == 0) today.push_back(de);
            else if (de.first > 0 && (int)soon.size() < maxSoon) soon.push_back(de);
        }

        // Hoje
        out.push_back(HomeLine(contentRow("Hoje", today.empty() ? "" : plural((int)today.size(), "evento", "eventos"),
                                          false, T)));
        if (today.empty()) out.push_back(HomeLine(contentRow("(nada marcado para hoje)", "", false, M)));
        for (int i = 0; i < (int)today.size(); i++) {
            if (i == maxToday - 1 && (int)today.size() > maxToday) {
                out.push_back(HomeLine(contentRow("+" + plural((int)today.size() - i, "hoje", "hoje"), "", false, M)));
                break;
            }
            const Event *e = today[i].second;
            out.push_back(HomeLine(contentRow(std::string(e->annual ? "* " : "") + e->title), Item(ITEM_EVENT, e->id)));
        }
        out.push_back(HomeLine());

        // Próximos
        out.push_back(HomeLine(contentRow("Próximos", "", false, T), Item(ITEM_SECTION, EVENTS)));
        if (soon.empty()) out.push_back(HomeLine(contentRow("(nenhum)", "", false, M)));
        for (size_t i = 0; i < soon.size(); i++) {
            const Event *e = soon[i].second;
            SimpleDate d = EventManager::nextOccurrence(*e, now.date);
            out.push_back(HomeLine(contentRow(std::string(e->annual ? "* " : "") + e->title, soonLabel(soon[i].first, d)),
                                   Item(ITEM_EVENT, e->id)));
        }
        out.push_back(HomeLine());

        // Tarefas: usam o que sobra até a linha vazia antes de Notas
        std::vector<const Task *> pending;
        for (const auto &t : tasks.getTasks()) if (!t.completed) pending.push_back(&t);
        std::stable_sort(pending.begin(), pending.end(), Task::byPriority);
        out.push_back(HomeLine(contentRow("Tarefas", plural((int)pending.size(), "pendente", "pendentes"), false, T),
                               Item(ITEM_SECTION, TASKS)));
        const int avail = Screen::CONTENT_ROWS - 2 - (int)out.size();  // reserva a linha vazia e Notas
        if (pending.empty()) out.push_back(HomeLine(contentRow("(nenhuma)", "", false, M)));
        for (int i = 0; i < (int)pending.size() && i < avail; i++) {
            if (i == avail - 1 && (int)pending.size() > avail) {
                out.push_back(HomeLine(contentRow("+" + plural((int)pending.size() - i, "tarefa", "tarefas"), "", false, M)));
                break;
            }
            out.push_back(HomeLine(TaskView::rows(*pending[i], "[  ] ", measure, 1)[0], Item(ITEM_TASK, pending[i]->id)));
        }

        // Notas na última linha
        while ((int)out.size() < Screen::CONTENT_ROWS - 1) out.push_back(HomeLine());
        out.push_back(HomeLine(contentRow("Notas", plural((int)notes.getNotes().size(), "nota", "notas"), false, T),
                               Item(ITEM_SECTION, NOTES)));
        return out;
    }

    void buildHome(Screen &s) const {
        std::vector<HomeLine> lines = homeLines();
        std::vector<Item> l = items(HOME);
        Item cur = l.empty() ? Item() : l[std::min(sel[HOME], (int)l.size() - 1)];
        for (int i = 0; i < (int)lines.size() && i < Screen::CONTENT_ROWS; i++) {
            s.content(i) = lines[i].row;
            s.content(i).selected = lines[i].item.kind != ITEM_NONE && lines[i].item == cur;
        }
    }

    void buildList(Screen &s) const {
        std::vector<Item> l = items(current);
        int r = 0;
        for (int i = top[current]; i < (int)l.size(); i++) {
            const Item &it = l[i];
            if (r + itemHeight(it, current) > Screen::CONTENT_ROWS) break;
            bool isSel = (i == sel[current]);
            char buf[24];
            switch (it.kind) {
            case ITEM_FILTER:
                if (current == TASKS) {
                    s.content(r++) = contentRow("Contexto: " + (ctxFilter.empty() ? std::string("todos") : ctxFilter), "",
                                                isSel, RowStyle::MUTED);
                } else {
                    static const char *names[] = {"todos", "só eventos", "só aniversários"};
                    s.content(r++) = contentRow(std::string("Mostrar: ") + names[evFilter], "", isSel, RowStyle::MUTED);
                }
                break;
            case ITEM_TASK: {
                const Task *t = findTask(it.id);
                if (!t) break;
                std::vector<Row> lines = taskLines(*t);
                lines[0].selected = isSel;
                for (size_t k = 0; k < lines.size(); k++) s.content(r++) = lines[k];
                break;
            }
            case ITEM_EVENT: {
                const Event *e = findEvent(it.id);
                if (!e) break;
                snprintf(buf, sizeof(buf), "#%u  ", (unsigned)e->id);
                s.content(r++) = contentRow(buf + e->title, daysLabel(EventManager::daysUntil(*e, now.date)), isSel);
                SimpleDate d = EventManager::nextOccurrence(*e, now.date);
                snprintf(buf, sizeof(buf), "%02d/%02d/%04d", d.day, d.month, d.year);
                s.content(r++) = contentRow(std::string(buf) + (e->annual ? "  · aniversário" : ""), "", false,
                                            RowStyle::MUTED);
                break;
            }
            case ITEM_NOTE: {
                const Note *n = notes.getNote(it.id);
                if (!n) break;
                snprintf(buf, sizeof(buf), "#%u  ", (unsigned)n->id);
                s.content(r++) = contentRow(buf + n->title, "", isSel);
                if (current == SEARCH && !n->content.empty())
                    s.content(r++) = contentRow("      " + noteSnippet(*n), "", false, RowStyle::MUTED);
                break;
            }
            default: break;
            }
        }
        // Listas vazias
        if (current == SEARCH) {
            if (l.empty()) s.content(0) = contentRow("Nada encontrado.", "", false, RowStyle::MUTED);
            return;
        }
        int dataItems = (int)l.size() - (current == NOTES ? 0 : 1);
        if (dataItems > 0 || r >= Screen::CONTENT_ROWS - 1) return;
        if (current == TASKS && tasks.count() > 0) {
            s.content(r++) = contentRow("Nenhuma tarefa com " + ctxFilter + ".", "", false, RowStyle::MUTED);
        } else if (current == EVENTS && events.count() > 0) {
            s.content(r++) = contentRow("Nada com este filtro.", "", false, RowStyle::MUTED);
        } else {
            static const char *hints[][2] = {{"", ""}, {"Nenhuma tarefa.", "Digite add-task <título>"},
                                             {"Nenhum evento.", "Digite add-event ou add-bday"},
                                             {"Nenhuma nota.", "Digite add-note <título> | <texto>"}};
            s.content(r++) = contentRow(hints[current][0], "", false, RowStyle::MUTED);
            s.content(r++) = contentRow(hints[current][1], "", false, RowStyle::MUTED);
        }
    }

    // Linhas da ajuda: título de cada seção, depois o comando e, embaixo, o que ele faz (em cinza)
    const std::vector<Row> &helpRows() const {
        if (!helpCache.empty()) return helpCache;
        const std::vector<Help::Section> &secs = Help::sections();
        for (size_t i = 0; i < secs.size(); i++) {
            if (i > 0) helpCache.push_back(Row());
            helpCache.push_back(contentRow(secs[i].title, "", false, RowStyle::TITLE));
            const std::string indent = "   ";
            const int descW = Screen::CONTENT_TEXT_W - measure.width(indent);
            for (size_t j = 0; j < secs[i].entries.size(); j++) {
                // Quebra em vez de cortar: a ajuda tem que aparecer inteira
                std::vector<std::string> u = TextLayout::wrap(measure, secs[i].entries[j].usage, Screen::CONTENT_TEXT_W);
                for (size_t k = 0; k < u.size(); k++) helpCache.push_back(Row(u[k]));
                std::vector<std::string> d = TextLayout::wrap(measure, secs[i].entries[j].what, descW);
                for (size_t k = 0; k < d.size(); k++) helpCache.push_back(Row(indent + d[k], "", false, RowStyle::MUTED));
            }
        }
        return helpCache;
    }

    void buildReadNote(Screen &s) const {
        std::vector<NoteView::Line> lines = noteLines();
        if (lines.empty()) { s.content(0) = Row("(sem conteúdo)", "", false, RowStyle::MUTED); return; }
        const bool cursor = NoteView::interactive(lines);
        for (int r = 0; r < Screen::CONTENT_ROWS && top[READ_NOTE] + r < (int)lines.size(); r++) {
            const NoteView::Line &ln = lines[top[READ_NOTE] + r];
            s.content(r) = Row(ln.text, ln.right, cursor && top[READ_NOTE] + r == sel[READ_NOTE], ln.style);
            s.content(r).rightMuted = !ln.right.empty();
        }
    }

    void buildFooter(Screen &s) const {
        Row &f = s.rows[Screen::FOOTER];
        if (!lineBuf.empty()) f = Row(TextLayout::fitTail(measure, "> " + lineBuf + "_", Screen::HEADER_TEXT_W));
        else if (!footerMsg.empty()) f = Row(TextLayout::fit(measure, footerMsg, Screen::HEADER_TEXT_W), "", false, RowStyle::MUTED);
    }

    // Linhas de uma tarefa na lista: 1, ou 2 se o título não couber (spec 01 e 06)
    std::vector<Row> taskLines(const Task &t) const {
        char buf[24];
        snprintf(buf, sizeof(buf), "#%u %s ", (unsigned)t.id, t.completed ? "[x]" : "[  ]");
        return TaskView::rows(t, buf, measure);
    }

    // Quantas linhas um item ocupa na lista
    int itemHeight(const Item &it, State st) const {
        if (it.kind == ITEM_EVENT) return 2;
        if (it.kind == ITEM_NOTE && st == SEARCH) {
            const Note *n = notes.getNote(it.id);
            return n && !n->content.empty() ? 2 : 1;
        }
        if (it.kind == ITEM_TASK) {
            const Task *t = findTask(it.id);
            return t ? (int)taskLines(*t).size() : 1;
        }
        return 1;
    }

    const Task *findTask(uint32_t id) const {
        for (const auto &t : tasks.getTasks()) if (t.id == id) return &t;
        return nullptr;
    }
    const Event *findEvent(uint32_t id) const {
        for (const auto &e : events.getEvents()) if (e.id == id) return &e;
        return nullptr;
    }
};
