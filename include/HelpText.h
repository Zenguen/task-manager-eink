#pragma once
#include <algorithm>
#include <string>
#include <vector>

// Conteúdo da ajuda, usado na tela de ajuda (ScreenManager) e no Serial (CommandProcessor).
// Spec: docs/specs/01-telas-e-entrada.md, item 8, e docs/specs/03-edicao-de-itens.md.
namespace Help {

struct Entry {
    const char *usage;  // tecla ou comando
    const char *what;   // o que faz
};

struct Section {
    const char *title;
    std::vector<Entry> entries;
};

inline const std::vector<Section> &sections() {
    static std::vector<Section> s;
    if (!s.empty()) return s;
    Section keys = {"Teclas", {
        {"Cima / baixo", "move o cursor; na nota, rola o texto"},
        {"Esquerda / direita", "seção anterior / próxima"},
        {"Enter (linha vazia)", "seleciona o item"},
        {"Enter (com texto)", "executa o comando"},
        {"Esc", "apaga a linha; se vazia, volta"},
        {"Botão: clique", "próximo item"},
        {"Botão: duplo clique", "próxima seção"},
        {"Botão: segurar", "seleciona o item"},
    }};
    Section tasks = {"Tarefas", {
        {"add-task <título>", "nova tarefa; use @contexto no título"},
        {"add-task <título> !|!!|!!!", "prioridade baixa | normal | alta"},
        {"prio-task <id> alta|normal|baixa", "alta: ! na frente; baixa: cinza"},
        {"toggle-task <id>", "marca ou desmarca"},
        {"edit-task <id> <título>", "troca o título"},
        {"del-task <id>", "apaga a tarefa"},
        {"contexto <@tag|todos>", "filtra a lista por contexto"},
    }};
    Section events = {"Eventos e aniversários", {
        {"add-event <título> | <data>", "novo evento (datas abaixo)"},
        {"add-bday <nome> | <data>", "aniversário: usa dia e mês, todo ano"},
        {"edit-event <id> <título> | <data>", "troca título e/ou data (vazio mantém)"},
        {"del-event <id>", "apaga o evento"},
        {"filtro todos|eventos|aniversarios", "filtra a lista"},
    }};
    Section dates = {"Datas", {
        {"hoje | amanha | depois", "hoje, amanhã, depois de amanhã"},
        {"seg ter qua qui sex sab dom", "o próximo (hoje não conta)"},
        {"+3  +2s  +1m  +1a", "daqui a 3 dias, 2 semanas, 1 mês, 1 ano"},
        {"15/03", "próximo 15/03 (este ano ou o que vem)"},
        {"15/03/2027 | 2027-03-15", "data exata"},
    }};
    Section notes = {"Notas", {
        {"add-note <título> | <texto>", "nova nota"},
        {"edit-note <id> <título> | <texto>", "troca título e texto; sem | só o título"},
        {"abrir <id>", "abre a nota"},
        {"- [ ] item", "checklist; Enter marca (volta ao sair)"},
        {"{{evento:<id>}}", "evento e dias que faltam"},
        {"{{tasks:<id>|@tag}}", "tarefas reais; Enter marca"},
        {"del-note <id>", "apaga a nota"},
    }};
    Section edit = {"Editar o item do cursor", {
        {"edit", "põe o texto atual na linha para corrigir"},
        {"edit <título>", "troca o título"},
        {"edit <título> | <texto ou data>", "nota: texto; evento: data"},
        {"nota [texto]", "no evento: cria nota com ele incluído"},
        {"prio alta|normal|baixa", "prioridade da tarefa do cursor"},
    }};
    Section nav = {"Navegação", {
        {"busca <texto> | /<texto>", "acha tarefas, eventos e notas; Esc volta"},
        {"page <1-4>", "Início, Tarefas, Eventos, Notas"},
        {"next | prev", "item próximo / anterior"},
        {"ok | voltar", "seleciona / volta"},
        {"refresh", "redesenha a tela inteira"},
    }};
    Section sys = {"Sistema", {
        {"set-now AAAA-MM-DD", "acerta a data do relógio"},
        {"listar", "lista tudo no Serial"},
        {"clear-tasks | clear-notes", "apaga tudo do tipo (pede sim)"},
        {"clear-events | clear-all", "apaga tudo do tipo (pede sim)"},
        {"teste-tela", "padrões para achar riscos na tela (15 s)"},
        {"help", "abre esta ajuda"},
    }};
    s.push_back(keys);
    s.push_back(tasks);
    s.push_back(events);
    s.push_back(dates);
    s.push_back(notes);
    s.push_back(edit);
    s.push_back(nav);
    s.push_back(sys);
    return s;
}

// Número de caracteres (não bytes) de um texto UTF-8
inline size_t charCount(const std::string &s) {
    size_t n = 0;
    for (size_t i = 0; i < s.size(); i++)
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) n++;
    return n;
}

// Texto para o Serial, com as colunas alinhadas
inline std::string serialText() {
    size_t col = 0;
    for (const Section &sec : sections())
        for (const Entry &e : sec.entries) col = std::max(col, charCount(e.usage));
    std::string out = "\n================ AJUDA ================\n";
    for (const Section &sec : sections()) {
        out += "\n";
        out += sec.title;
        out += "\n";
        for (const Entry &e : sec.entries) {
            std::string u = e.usage;
            out += "  " + u + std::string(col - charCount(u) + 3, ' ') + e.what + "\n";
        }
    }
    out += "\nRespostas começam com [OK] ou [ERRO] e aparecem no rodapé da tela.\n\n";
    return out;
}

}  // namespace Help
