#pragma once
#include <algorithm>
#include <string>
#include <vector>

#include "Screen.h"
#include "Task.h"
#include "TextLayout.h"

// Linhas de uma tarefa na tela (C++ puro): prefixo + título sem @contextos à esquerda,
// contextos em cinza à direita da primeira linha. Spec: docs/specs/06-contexto-e-nota-de-evento.md
namespace TaskView {

inline std::string contextLabel(const Task &t, const TextMeasurer &m) {
    std::vector<std::string> c = t.contexts();
    std::string s;
    for (size_t i = 0; i < c.size(); i++) s += (i ? " " : "") + c[i];
    return s.empty() ? s : TextLayout::fit(m, s, Screen::CONTENT_TEXT_W / 2);
}

// Linhas da tarefa. maxLines = 1: uma linha só, cortada, com os contextos à direita (Início).
// Senão: o título inteiro (até MAX_LINES linhas) e os contextos à direita da última linha,
// ou numa linha só para eles se não couberem (spec 07).
static const int MAX_LINES = Screen::CONTENT_ROWS;

inline std::vector<Row> rows(const Task &t, const std::string &prefix, const TextMeasurer &m, int maxLines = MAX_LINES) {
    const std::string ctx = contextLabel(t, m);
    const std::string title = (t.priority == Priority::PRIORITY_HIGH ? "! " : "") + t.plainTitle();
    const RowStyle style = t.priority == Priority::PRIORITY_LOW ? RowStyle::MUTED : RowStyle::NORMAL;
    const int ctxW = ctx.empty() ? 0 : m.width(ctx) + Screen::GAP;
    const int prefixW = m.width(prefix);
    std::vector<Row> out;
    if (maxLines <= 1) {
        Row r(prefix + TextLayout::fit(m, title, Screen::CONTENT_TEXT_W - prefixW - ctxW), ctx, false, style);
        r.rightMuted = true;
        out.push_back(r);
        return out;
    }
    // Primeira linha depois do prefixo (só o título é quebrado: o "[  ]" tem espaços que a quebra juntaria)
    std::vector<std::string> w = TextLayout::wrap(m, title, Screen::CONTENT_TEXT_W - prefixW);
    std::vector<std::string> lines;
    lines.push_back(prefix + (w.empty() ? std::string() : w[0]));
    std::string rest;
    for (size_t i = 1; i < w.size(); i++) rest += (i > 1 ? " " : "") + w[i];
    if (!rest.empty()) {
        std::vector<std::string> more = TextLayout::wrap(m, rest, Screen::CONTENT_TEXT_W);
        lines.insert(lines.end(), more.begin(), more.end());
    }
    const int limit = std::max(1, maxLines - (ctx.empty() ? 0 : 1));
    if ((int)lines.size() > limit) {  // muito longa: corta a última linha visível
        std::string tail = lines[limit - 1];
        for (size_t i = limit; i < lines.size(); i++) tail += " " + lines[i];
        lines.resize(limit);
        lines.back() = TextLayout::fit(m, tail, Screen::CONTENT_TEXT_W);
    }
    for (size_t i = 0; i < lines.size(); i++) out.push_back(Row(lines[i], "", false, style));
    if (!ctx.empty()) {
        if (m.width(out.back().left) + ctxW <= Screen::CONTENT_TEXT_W) out.back().right = ctx;
        else out.push_back(Row("", ctx, false, style));
        out.back().rightMuted = true;
    }
    return out;
}

}  // namespace TaskView
