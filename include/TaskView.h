#pragma once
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

// 1 ou até maxLines linhas; a última termina em "..." se o título não couber
inline std::vector<Row> rows(const Task &t, const std::string &prefix, const TextMeasurer &m, int maxLines = 2) {
    const std::string ctx = contextLabel(t, m);
    const std::string title = t.plainTitle();
    const int ctxW = ctx.empty() ? 0 : m.width(ctx) + Screen::GAP;
    const int firstW = Screen::CONTENT_TEXT_W - m.width(prefix) - ctxW;
    std::vector<Row> out;
    // Quebra só o título (o prefixo "[  ]" tem espaços que a quebra de linha juntaria)
    std::vector<std::string> w = TextLayout::wrap(m, title, firstW);
    std::string first = w.empty() ? std::string() : w[0];
    std::string rest;
    for (size_t i = 1; i < w.size(); i++) rest += (i > 1 ? " " : "") + w[i];
    if (maxLines < 2 && !rest.empty()) first = TextLayout::fit(m, title, firstW);
    Row r(prefix + first, ctx);
    r.rightMuted = true;
    out.push_back(r);
    if (maxLines >= 2 && !rest.empty()) out.push_back(Row(TextLayout::fit(m, rest, Screen::CONTENT_TEXT_W)));
    return out;
}

}  // namespace TaskView
