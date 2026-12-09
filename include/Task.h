#pragma once
#include <string>
#include <cstdint>
#include <vector>

enum class Priority {
    PRIORITY_LOW,
    PRIORITY_MEDIUM,
    PRIORITY_HIGH
};

struct Task {
    uint32_t id;
    std::string title;
    bool completed;
    Priority priority;

    Task(uint32_t id, const std::string &title, Priority priority = Priority::PRIORITY_MEDIUM)
        : id(id), title(title), completed(false), priority(priority) {}

    // Contextos: palavras do título que começam com '@' (ex.: "Soldar @hardware").
    // Ficam no próprio título, então o /tasks.json não muda.
    std::vector<std::string> contexts() const {
        std::vector<std::string> out;
        size_t i = 0;
        while (i < title.size()) {
            size_t end = title.find(' ', i);
            if (end == std::string::npos) end = title.size();
            if (end - i > 1 && title[i] == '@') out.push_back(title.substr(i, end - i));
            i = end + 1;
        }
        return out;
    }

    // Título sem os @contextos, com os espaços normalizados (para mostrar na tela).
    // Se só houver contextos, devolve o título original.
    std::string plainTitle() const {
        std::string out;
        size_t i = 0;
        while (i < title.size()) {
            size_t end = title.find(' ', i);
            if (end == std::string::npos) end = title.size();
            std::string w = title.substr(i, end - i);
            if (!w.empty() && !(w.size() > 1 && w[0] == '@')) out += (out.empty() ? "" : " ") + w;
            i = end + 1;
        }
        return out.empty() ? title : out;
    }

    // Pendentes por prioridade (alta antes), mantendo a ordem de id dentro do mesmo nível (spec 09)
    static bool byPriority(const Task *a, const Task *b) {
        return static_cast<int>(a->priority) > static_cast<int>(b->priority);
    }

    bool hasContext(const std::string &ctx) const {
        std::vector<std::string> c = contexts();
        for (size_t i = 0; i < c.size(); i++) if (c[i] == ctx) return true;
        return false;
    }
};