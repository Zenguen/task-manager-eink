// Testes das telas (spec 01):  pio test -e desktop
#include <unity.h>
#include <string>
#include <vector>

#include "IStorage.h"
#include "ScreenManager.h"
#include <set>

struct Fixture {
    MemoryStorage fs;
    TaskManager tasks;
    NoteManager notes;
    EventManager events;
    SimpleDate today;
    std::string printed;
    CommandProcessor cmd;
    MonoMeasurer mono;
    ScreenManager sm;

    Fixture()
        : tasks(fs), notes(fs), events(fs), today(2026, 12, 8),
          cmd(tasks, notes, events, [this](const std::string &s) { printed += s; },
              [this]() { return today; }, [this](const SimpleDate &d) { today = d; }),
          mono(12), sm(tasks, notes, events, cmd, mono) {
        sm.setNow(DateTime(today, 18, 34));
    }

    ScreenManager::Change key(InputType t) { return sm.handle(InputEvent(t)); }
    ScreenManager::Change type(const std::string &s) {
        ScreenManager::Change c = ScreenManager::NO_CHANGE;
        for (size_t i = 0; i < s.size(); i++) c = sm.handle(InputEvent(InputType::CHAR, s[i]));
        return c;
    }
    std::string row(int i) { return sm.build().content(i).left; }
};

void setUp() {}
void tearDown() {}

// ---------- Cabeçalho e rodapé ----------
void test_cabecalho_duas_linhas() {
    Fixture f;
    Screen s = f.sm.build(87);
    TEST_ASSERT_EQUAL_STRING("Terça, 08/12/2026", s.rows[Screen::HEADER_1].left.c_str());
    TEST_ASSERT_EQUAL_STRING("18:34  87%", s.rows[Screen::HEADER_1].right.c_str());
    TEST_ASSERT_EQUAL_STRING("Início", s.rows[Screen::HEADER_2].left.c_str());
    TEST_ASSERT_EQUAL_STRING("18:34", f.sm.build(-1).rows[Screen::HEADER_1].right.c_str());
}

void test_cabecalho_posicao_na_lista() {
    Fixture f;
    f.tasks.addTask("a");
    f.tasks.addTask("b");
    f.key(InputType::RIGHT);  // Tarefas
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("Tarefas", s.rows[Screen::HEADER_2].left.c_str());
    TEST_ASSERT_EQUAL_STRING("2 tarefas", s.rows[Screen::HEADER_2].right.c_str());  // cursor no filtro
    f.key(InputType::DOWN);
    f.key(InputType::DOWN);
    TEST_ASSERT_EQUAL_STRING("2 de 2", f.sm.build().rows[Screen::HEADER_2].right.c_str());
}

void test_rodape_linha_e_resposta() {
    Fixture f;
    TEST_ASSERT_EQUAL(ScreenManager::TYPING, f.type("add-task Pã"));
    TEST_ASSERT_EQUAL_STRING("> add-task Pã_", f.sm.build().rows[Screen::FOOTER].left.c_str());
    f.sm.handle(InputEvent(InputType::CHAR, '\b'));  // apaga o "ã" inteiro (2 bytes)
    TEST_ASSERT_EQUAL_STRING("> add-task P_", f.sm.build().rows[Screen::FOOTER].left.c_str());
    f.type("ão\n");
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #1 criada.", f.sm.build().rows[Screen::FOOTER].left.c_str());
    f.key(InputType::DOWN);  // próxima tecla limpa a resposta
    TEST_ASSERT_EQUAL_STRING("", f.sm.build().rows[Screen::FOOTER].left.c_str());
}

void test_rodape_mostra_o_final_da_linha_longa() {
    Fixture f;
    f.type("add-task uma tarefa com um titulo bem mas bem comprido");
    std::string footer = f.sm.build().rows[Screen::FOOTER].left;
    TEST_ASSERT_EQUAL_STRING("...", footer.substr(0, 3).c_str());
    TEST_ASSERT_EQUAL_STRING("comprido_", footer.substr(footer.size() - 9).c_str());
    TEST_ASSERT_TRUE(f.mono.width(footer) <= Screen::HEADER_TEXT_W);
}

void test_esc_apaga_a_linha_antes_de_voltar() {
    Fixture f;
    f.key(InputType::RIGHT);
    f.type("abc");
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::TASKS, f.sm.state());
    TEST_ASSERT_EQUAL_STRING("", f.sm.line().c_str());
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::HOME, f.sm.state());
}

// ---------- Navegação ----------
void test_inicio_abre_secoes() {
    Fixture f;  // sem dados: Próximos, Tarefas, Notas
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL(ScreenManager::EVENTS, f.sm.state());
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::HOME, f.sm.state());
    f.key(InputType::DOWN);
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL(ScreenManager::TASKS, f.sm.state());
    f.key(InputType::BACK);
    f.key(InputType::DOWN);
    f.type("\n");  // Enter com a linha vazia = SELECT
    TEST_ASSERT_EQUAL(ScreenManager::NOTES, f.sm.state());
}

void test_esquerda_direita_circulam_secoes() {
    Fixture f;
    f.key(InputType::RIGHT); TEST_ASSERT_EQUAL(ScreenManager::TASKS, f.sm.state());
    f.key(InputType::RIGHT); TEST_ASSERT_EQUAL(ScreenManager::EVENTS, f.sm.state());
    f.key(InputType::RIGHT); TEST_ASSERT_EQUAL(ScreenManager::NOTES, f.sm.state());
    f.key(InputType::RIGHT); TEST_ASSERT_EQUAL(ScreenManager::HOME, f.sm.state());
    f.key(InputType::LEFT);  TEST_ASSERT_EQUAL(ScreenManager::NOTES, f.sm.state());
}

void test_cursor_nao_da_a_volta_mas_o_botao_da() {
    Fixture f;
    f.tasks.addTask("a");
    f.key(InputType::RIGHT);
    f.key(InputType::DOWN);
    TEST_ASSERT_EQUAL(1, f.sm.cursor());
    TEST_ASSERT_EQUAL(ScreenManager::NO_CHANGE, f.key(InputType::DOWN));
    TEST_ASSERT_EQUAL(1, f.sm.cursor());
    TEST_ASSERT_EQUAL(ScreenManager::NAV, f.sm.buttonClick());
    TEST_ASSERT_EQUAL(0, f.sm.cursor());
    TEST_ASSERT_EQUAL(ScreenManager::NO_CHANGE, f.key(InputType::UP));
}

void test_rolagem_mantem_cursor_visivel() {
    Fixture f;
    for (int i = 0; i < 30; i++) f.tasks.addTask("t" + std::to_string(i + 1));
    f.key(InputType::RIGHT);
    for (int i = 0; i < 20; i++) f.key(InputType::DOWN);  // tarefa #20
    Screen s = f.sm.build();
    bool found = false;
    for (int r = 0; r < Screen::CONTENT_ROWS; r++)
        if (s.content(r).selected) { found = true; TEST_ASSERT_EQUAL_STRING("#20 [  ] t20", s.content(r).left.c_str()); }
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_TRUE(s.content(Screen::CONTENT_ROWS - 1).selected);  // rolou só o necessário
}

// ---------- Tarefas ----------
void test_marcar_tarefa_mantem_cursor_no_item() {
    Fixture f;
    f.tasks.addTask("a");
    f.tasks.addTask("b");
    f.key(InputType::RIGHT);
    f.key(InputType::DOWN);  // #1
    f.key(InputType::SELECT);  // concluída: vai para o fim da lista
    TEST_ASSERT_TRUE(f.tasks.getTasks()[0].completed);
    TEST_ASSERT_EQUAL(2, f.sm.cursor());
    TEST_ASSERT_EQUAL_STRING("#1 [x] a", f.row(2).c_str());
    TEST_ASSERT_TRUE(f.sm.build().content(2).selected);
}

void test_apagar_item_selecionado_fica_na_posicao() {
    Fixture f;
    f.tasks.addTask("a");
    f.tasks.addTask("b");
    f.tasks.addTask("c");
    f.key(InputType::RIGHT);
    f.key(InputType::DOWN);
    f.key(InputType::DOWN);  // #2
    TEST_ASSERT_EQUAL(ScreenManager::DATA, f.type("del-task 2\n"));
    TEST_ASSERT_EQUAL(2, f.sm.cursor());  // agora em #3
    TEST_ASSERT_TRUE(f.sm.build().content(2).selected);
    TEST_ASSERT_EQUAL_STRING("#3 [  ] c", f.row(2).c_str());
}

void test_contextos_das_tarefas() {
    Task t(1, "Soldar teclado @hardware @casa");
    std::vector<std::string> c = t.contexts();
    TEST_ASSERT_EQUAL(2, c.size());
    TEST_ASSERT_EQUAL_STRING("@hardware", c[0].c_str());
    TEST_ASSERT_EQUAL_STRING("@casa", c[1].c_str());
    TEST_ASSERT_EQUAL(0, Task(2, "sem contexto @").contexts().size());
}

void test_filtro_de_contexto() {
    Fixture f;
    f.tasks.addTask("Comprar encoder @casa");
    f.tasks.addTask("Soldar @hardware");
    f.tasks.addTask("Sem contexto");
    f.key(InputType::RIGHT);
    TEST_ASSERT_EQUAL_STRING("Contexto: todos", f.row(0).c_str());
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL_STRING("Contexto: @casa", f.row(0).c_str());
    TEST_ASSERT_EQUAL_STRING("#1 [  ] Comprar encoder", f.row(1).c_str());
    TEST_ASSERT_EQUAL_STRING("@casa", f.sm.build().content(1).right.c_str());
    TEST_ASSERT_TRUE(f.sm.build().content(1).rightMuted);
    TEST_ASSERT_EQUAL_STRING("", f.row(2).c_str());
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL_STRING("Contexto: @hardware", f.row(0).c_str());
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL_STRING("Contexto: todos", f.row(0).c_str());
    f.type("contexto @hardware\n");
    TEST_ASSERT_EQUAL_STRING("#2 [  ] Soldar", f.row(1).c_str());
}

// ---------- Eventos ----------
void test_filtro_de_eventos() {
    Fixture f;
    f.events.addEvent("Viagem", SimpleDate(2027, 1, 10));
    f.events.addEvent("Ana", SimpleDate(2000, 12, 9), true);
    f.key(InputType::RIGHT);
    f.key(InputType::RIGHT);
    TEST_ASSERT_EQUAL_STRING("Mostrar: todos", f.row(0).c_str());
    TEST_ASSERT_EQUAL_STRING("#2  Ana", f.row(1).c_str());
    TEST_ASSERT_EQUAL_STRING("amanhã", f.sm.build().content(1).right.c_str());
    TEST_ASSERT_EQUAL_STRING("09/12/2026  · aniversário", f.row(2).c_str());
    TEST_ASSERT_EQUAL_STRING("#1  Viagem", f.row(3).c_str());
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL_STRING("Mostrar: só eventos", f.row(0).c_str());
    TEST_ASSERT_EQUAL_STRING("#1  Viagem", f.row(1).c_str());
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL_STRING("#2  Ana", f.row(1).c_str());
    TEST_ASSERT_EQUAL_STRING("", f.row(3).c_str());
}

// ---------- Notas ----------
void test_abrir_e_rolar_nota() {
    Fixture f;
    std::string longo;
    for (int i = 1; i <= 20; i++) longo += "linha" + std::to_string(i) + "\n";
    f.notes.addNote("Curta", "oi");
    f.notes.addNote("Longa", longo);
    f.type("abrir 2\n");
    TEST_ASSERT_EQUAL(ScreenManager::READ_NOTE, f.sm.state());
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("Longa", s.rows[Screen::HEADER_2].left.c_str());
    TEST_ASSERT_EQUAL_STRING("linha 1 de 20", s.rows[Screen::HEADER_2].right.c_str());
    TEST_ASSERT_EQUAL_STRING("linha1", f.row(0).c_str());
    f.key(InputType::DOWN);
    TEST_ASSERT_EQUAL_STRING("linha2", f.row(0).c_str());
    for (int i = 0; i < 10; i++) f.key(InputType::DOWN);
    TEST_ASSERT_EQUAL_STRING("linha6", f.row(0).c_str());  // 20 linhas - 15 visíveis
    f.key(InputType::LEFT);  // nota anterior
    TEST_ASSERT_EQUAL_STRING("Curta", f.sm.build().rows[Screen::HEADER_2].left.c_str());
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::NOTES, f.sm.state());
    TEST_ASSERT_EQUAL(0, f.sm.cursor());  // cursor na nota que estava aberta
}

// ---------- Atualização da tela ----------
void test_mover_cursor_muda_duas_linhas() {
    Fixture f;
    f.tasks.addTask("a");
    f.tasks.addTask("b");
    f.key(InputType::RIGHT);
    f.key(InputType::DOWN);
    Screen before = f.sm.build();
    f.key(InputType::DOWN);
    std::vector<int> d = diffRows(before, f.sm.build());
    TEST_ASSERT_EQUAL(3, d.size());  // 2 linhas do cursor + "1 de 2" -> "2 de 2" no cabeçalho
    TEST_ASSERT_EQUAL(Screen::HEADER_2, d[0]);
    TEST_ASSERT_EQUAL(Screen::CONTENT_FIRST + 1, d[1]);
    TEST_ASSERT_EQUAL(Screen::CONTENT_FIRST + 2, d[2]);
}

void test_digitar_muda_so_o_rodape() {
    Fixture f;
    Screen before = f.sm.build();
    f.type("a");
    std::vector<int> d = diffRows(before, f.sm.build());
    TEST_ASSERT_EQUAL(1, d.size());
    TEST_ASSERT_EQUAL(Screen::FOOTER, d[0]);
}

void test_politica_de_atualizacao() {
    Fixture f;
    RefreshPolicy p;
    TEST_ASSERT_TRUE(p.decide(f.sm.build()).full);  // primeiro desenho
    f.type("a");
    RefreshPolicy::Decision d = p.decide(f.sm.build());
    TEST_ASSERT_FALSE(d.full);
    TEST_ASSERT_EQUAL(1, d.rows.size());
    TEST_ASSERT_FALSE(p.decide(f.sm.build()).full);  // nada mudou
    TEST_ASSERT_EQUAL(0, p.decide(f.sm.build()).rows.size());
    f.key(InputType::BACK);
    f.key(InputType::RIGHT);  // trocou de estado
    TEST_ASSERT_TRUE(p.decide(f.sm.build()).full);
    // completa depois de 20 parciais
    for (int i = 0; i < RefreshPolicy::FULL_EVERY_N_PARTIALS; i++) {
        f.type("x");
        TEST_ASSERT_FALSE(p.decide(f.sm.build()).full);
    }
    f.type("x");
    TEST_ASSERT_TRUE(p.decide(f.sm.build()).full);
    TEST_ASSERT_TRUE(p.decide(f.sm.build(), true).full);  // "refresh"
}

void test_faixas_de_linhas() {
    std::vector<int> rows;
    rows.push_back(3); rows.push_back(4); rows.push_back(7); rows.push_back(17);
    std::pair<int, int> b = rowSpan(rows);
    TEST_ASSERT_EQUAL(3, b.first);
    TEST_ASSERT_EQUAL(17, b.second);
    TEST_ASSERT_EQUAL(0, Screen::rowTop(0));
    TEST_ASSERT_EQUAL(110, Screen::rowTop(Screen::CONTENT_FIRST));
    TEST_ASSERT_EQUAL(810, Screen::rowTop(Screen::FOOTER - 1));
    TEST_ASSERT_EQUAL(870, Screen::rowTop(Screen::FOOTER));
}

// ---------- Comandos ----------
void test_comandos_de_dados_e_confirmacao() {
    Fixture f;
    f.type("add-event Prova | 2026-12-25\n");
    TEST_ASSERT_EQUAL_STRING("[OK] Evento #1 criado: sex 25/12/2026", f.sm.build().rows[Screen::FOOTER].left.c_str());
    f.type("add-event X | 2027-02-29\n");
    TEST_ASSERT_EQUAL_STRING("[ERRO] Data invalida. Veja help.", f.sm.build().rows[Screen::FOOTER].left.c_str());
    f.type("clear-all\n");
    f.type("next\n");  // não é "sim": cancela (e não navega)
    TEST_ASSERT_EQUAL(1, f.events.count());
    f.type("clear-all\nsim\n");
    TEST_ASSERT_EQUAL(0, f.events.count());
    f.type("set-now 2027-01-01\n");
    TEST_ASSERT_TRUE(f.today == SimpleDate(2027, 1, 1));
    f.type("comando-que-nao-existe\n");
    TEST_ASSERT_EQUAL_STRING("[ERRO] Comando nao reconhecido.", f.sm.build().rows[Screen::FOOTER].left.substr(0, 31).c_str());
}

void test_comandos_de_navegacao() {
    Fixture f;
    f.type("page 3\n");
    TEST_ASSERT_EQUAL(ScreenManager::EVENTS, f.sm.state());
    f.type("voltar\n");
    TEST_ASSERT_EQUAL(ScreenManager::HOME, f.sm.state());
    f.type("filtro aniversarios\n");
    TEST_ASSERT_EQUAL(ScreenManager::EVENTS, f.sm.state());
    TEST_ASSERT_EQUAL(ScreenManager::FILTER_BIRTHDAYS_ONLY, f.sm.eventFilter());
    TEST_ASSERT_EQUAL(ScreenManager::FULL_REFRESH, f.type("refresh\n"));
    TEST_ASSERT_EQUAL(ScreenManager::SCREEN_TEST, f.type("teste-tela\n"));
    f.type("abrir 9\n");
    TEST_ASSERT_EQUAL_STRING("[ERRO] Nota nao encontrada.", f.sm.build().rows[Screen::FOOTER].left.c_str());
}

// ---------- Início: resumo do dia (spec 04) ----------
void test_inicio_resume_o_dia() {
    Fixture f;  // hoje: terça 08/12/2026
    f.tasks.addTask("pendente");
    f.tasks.addTask("feita");
    f.tasks.toggleTask(2);
    f.events.addEvent("Natal", SimpleDate(2026, 12, 25));
    f.events.addEvent("Passou", SimpleDate(2026, 1, 1));
    f.events.addEvent("Ana", SimpleDate(2000, 12, 8), true);  // hoje
    f.events.addEvent("Prova", SimpleDate(2026, 12, 9));
    f.events.addEvent("Dentista", SimpleDate(2026, 12, 11));
    f.notes.addNote("n");
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("Hoje", s.content(0).left.c_str());
    TEST_ASSERT_EQUAL_STRING("1 evento", s.content(0).right.c_str());
    TEST_ASSERT_FALSE(s.content(0).selected);
    TEST_ASSERT_EQUAL_STRING("* Ana", s.content(1).left.c_str());
    TEST_ASSERT_TRUE(s.content(1).selected);  // primeiro item selecionável
    TEST_ASSERT_EQUAL_STRING("Próximos", s.content(3).left.c_str());
    TEST_ASSERT_EQUAL_STRING("Prova", s.content(4).left.c_str());
    TEST_ASSERT_EQUAL_STRING("amanhã", s.content(4).right.c_str());
    TEST_ASSERT_EQUAL_STRING("Dentista", s.content(5).left.c_str());
    TEST_ASSERT_EQUAL_STRING("sex 11/12", s.content(5).right.c_str());
    TEST_ASSERT_EQUAL_STRING("Natal", s.content(6).left.c_str());
    TEST_ASSERT_EQUAL_STRING("17 d", s.content(6).right.c_str());
    TEST_ASSERT_EQUAL_STRING("Tarefas", s.content(8).left.c_str());
    TEST_ASSERT_EQUAL_STRING("1 pendente", s.content(8).right.c_str());
    TEST_ASSERT_EQUAL_STRING("[  ] pendente", s.content(9).left.c_str());
    TEST_ASSERT_EQUAL_STRING("Notas", s.content(14).left.c_str());
    TEST_ASSERT_EQUAL_STRING("1 nota", s.content(14).right.c_str());
}

void test_inicio_vazio() {
    Fixture f;
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("(nada marcado para hoje)", s.content(1).left.c_str());
    TEST_ASSERT_EQUAL_STRING("Próximos", s.content(3).left.c_str());
    TEST_ASSERT_TRUE(s.content(3).selected);
    TEST_ASSERT_EQUAL_STRING("(nenhum)", s.content(4).left.c_str());
    TEST_ASSERT_EQUAL_STRING("(nenhuma)", s.content(7).left.c_str());
    TEST_ASSERT_EQUAL_STRING("Notas", s.content(14).left.c_str());
}

void test_inicio_limita_hoje_e_tarefas() {
    Fixture f;
    for (int i = 0; i < 5; i++) f.events.addEvent("hoje", SimpleDate(2026, 12, 8));
    for (int i = 0; i < 3; i++) f.events.addEvent("depois", SimpleDate(2026, 12, 20));
    for (int i = 0; i < 6; i++) f.tasks.addTask("t");
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("5 eventos", s.content(0).right.c_str());
    TEST_ASSERT_EQUAL_STRING("hoje", s.content(2).left.c_str());
    TEST_ASSERT_EQUAL_STRING("+3 hoje", s.content(3).left.c_str());
    TEST_ASSERT_EQUAL_STRING("Tarefas", s.content(10).left.c_str());
    TEST_ASSERT_EQUAL_STRING("[  ] t", s.content(11).left.c_str());  // pior caso: 2 linhas
    TEST_ASSERT_EQUAL_STRING("+5 tarefas", s.content(12).left.c_str());
    TEST_ASSERT_EQUAL_STRING("", s.content(13).left.c_str());
    TEST_ASSERT_EQUAL_STRING("Notas", s.content(14).left.c_str());
}

void test_inicio_acoes() {
    Fixture f;
    f.tasks.addTask("a");
    f.tasks.addTask("b");
    f.events.addEvent("Prova", SimpleDate(2026, 12, 20));
    f.events.addEvent("Natal", SimpleDate(2026, 12, 25));
    // itens: Próximos, Prova, Natal, Tarefas, a, b, Notas
    f.key(InputType::DOWN);
    f.key(InputType::DOWN);  // Natal
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL(ScreenManager::EVENTS, f.sm.state());
    TEST_ASSERT_EQUAL_STRING("Natal", f.sm.build().content(3).left.substr(4).c_str());  // "#2  Natal"
    TEST_ASSERT_TRUE(f.sm.build().content(3).selected);
    f.key(InputType::BACK);
    f.key(InputType::DOWN);
    f.key(InputType::DOWN);  // tarefa a
    TEST_ASSERT_EQUAL(ScreenManager::NAV, f.key(InputType::SELECT));
    TEST_ASSERT_TRUE(f.tasks.getTasks()[0].completed);
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #1 concluída.", s.rows[Screen::FOOTER].left.c_str());
    TEST_ASSERT_EQUAL_STRING("[  ] b", s.content(8).left.c_str());
    TEST_ASSERT_TRUE(s.content(8).selected);  // cursor fica na mesma posição
    f.type("edit\n");
    TEST_ASSERT_EQUAL_STRING("edit b", f.sm.line().c_str());
}

void test_textos_cabem_na_largura() {
    Fixture f;
    f.tasks.addTask("um titulo de tarefa enorme que nao cabe de jeito nenhum na linha nem em duas linhas inteiras da tela");
    f.key(InputType::RIGHT);
    f.key(InputType::DOWN);
    Screen s = f.sm.build();
    TEST_ASSERT_TRUE(f.mono.width(s.content(1).left) <= Screen::CONTENT_TEXT_W);
    // texto inteiro (spec 07): todas as linhas cabem e a última termina com a última palavra
    int r = 1;
    while (s.content(r + 1).left != "") {
        TEST_ASSERT_TRUE(f.mono.width(s.content(r).left) <= Screen::CONTENT_TEXT_W);
        r++;
    }
    TEST_ASSERT_TRUE(r >= 3);
    TEST_ASSERT_EQUAL_STRING("tela", s.content(r).left.substr(s.content(r).left.size() - 4).c_str());
}

void test_tarefa_com_texto_inteiro() {
    Fixture f;
    f.tasks.addTask("Comprar o encoder I2C e o cabo STEMMA QT @casa");  // 46 + "#1 [  ] " > 38 caracteres
    f.tasks.addTask("curta");
    f.key(InputType::RIGHT);
    f.key(InputType::DOWN);
    Screen s = f.sm.build();
    // contexto no fim da tarefa, à direita da última linha
    TEST_ASSERT_EQUAL_STRING("#1 [  ] Comprar o encoder I2C e o cabo", s.content(1).left.c_str());
    TEST_ASSERT_EQUAL_STRING("", s.content(1).right.c_str());
    TEST_ASSERT_EQUAL_STRING("STEMMA QT", s.content(2).left.c_str());
    TEST_ASSERT_EQUAL_STRING("@casa", s.content(2).right.c_str());
    TEST_ASSERT_TRUE(s.content(2).rightMuted);
    TEST_ASSERT_TRUE(s.content(1).selected);
    TEST_ASSERT_FALSE(s.content(2).selected);
    TEST_ASSERT_EQUAL_STRING("#2 [  ] curta", s.content(3).left.c_str());
    f.key(InputType::DOWN);
    TEST_ASSERT_TRUE(f.sm.build().content(3).selected);
}

void test_rolagem_com_tarefas_de_duas_linhas() {
    Fixture f;
    for (int i = 0; i < 12; i++) f.tasks.addTask("tarefa com um titulo comprido o bastante para quebrar " + std::to_string(i + 1));
    f.key(InputType::RIGHT);
    for (int i = 0; i < 12; i++) f.key(InputType::DOWN);  // última tarefa
    Screen s = f.sm.build();
    int sel = -1;
    for (int r = 0; r < Screen::CONTENT_ROWS; r++) if (s.content(r).selected) sel = r;
    TEST_ASSERT_TRUE(sel >= 0);
    TEST_ASSERT_TRUE(sel + 1 < Screen::CONTENT_ROWS);  // as 2 linhas da tarefa aparecem
    TEST_ASSERT_TRUE(s.content(sel + 1).left.find("12") != std::string::npos);
}

// ---------- Ajuda ----------
void test_ajuda_abre_rola_e_volta() {
    Fixture f;
    f.key(InputType::RIGHT);  // Tarefas
    f.type("help\n");
    TEST_ASSERT_EQUAL(ScreenManager::HELP, f.sm.state());
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("Ajuda", s.rows[Screen::HEADER_2].left.c_str());
    TEST_ASSERT_EQUAL_STRING("linha 1 de", s.rows[Screen::HEADER_2].right.substr(0, 10).c_str());
    TEST_ASSERT_EQUAL_STRING("Teclas", s.content(0).left.c_str());
    TEST_ASSERT_TRUE(s.content(0).style == RowStyle::TITLE);
    TEST_ASSERT_EQUAL_STRING("Cima / baixo", s.content(1).left.c_str());
    TEST_ASSERT_TRUE(s.content(2).style == RowStyle::MUTED);
    TEST_ASSERT_EQUAL_STRING("Esc fecha a ajuda.", s.rows[Screen::FOOTER].left.c_str());
    TEST_ASSERT_TRUE(f.printed.find("AJUDA") != std::string::npos);  // também no Serial
    f.key(InputType::DOWN);
    TEST_ASSERT_EQUAL_STRING("Cima / baixo", f.row(0).c_str());
    for (int i = 0; i < 200; i++) f.key(InputType::DOWN);
    TEST_ASSERT_EQUAL_STRING("   abre esta ajuda", f.row(Screen::CONTENT_ROWS - 1).c_str());  // última linha
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::TASKS, f.sm.state());  // volta para onde estava
}

void test_ajuda_cabe_na_tela() {
    Fixture f;
    f.type("help\n");
    for (int i = 0; i < 80; i++) {
        Screen s = f.sm.build();
        for (int r = 0; r < Screen::CONTENT_ROWS; r++) {
            std::string l = s.content(r).left;
            TEST_ASSERT_TRUE(l.size() < 3 || l.substr(l.size() - 3) != "...");  // nada cortado
        }
        f.key(InputType::DOWN);
    }
}

void test_ajuda_no_serial_alinhada() {
    std::string t = Help::serialText();
    size_t a = t.find("add-task <título>");
    size_t b = t.find("del-task <id>");
    TEST_ASSERT_TRUE(a != std::string::npos && b != std::string::npos);
    // a descrição começa na mesma coluna (em caracteres) nas duas linhas
    size_t la = t.rfind('\n', a) + 1, lb = t.rfind('\n', b) + 1;
    std::string lineA = t.substr(la, t.find('\n', la) - la), lineB = t.substr(lb, t.find('\n', lb) - lb);
    size_t da = Help::charCount(lineA.substr(0, lineA.find("nova tarefa")));
    size_t db = Help::charCount(lineB.substr(0, lineB.find("apaga a tarefa")));
    TEST_ASSERT_EQUAL(da, db);
}

// ---------- Edição (spec 03) ----------
std::string run(Fixture &f, const char *cmd) { return f.cmd.execute(cmd).response; }

void test_edit_task_por_id() {
    Fixture f;
    f.tasks.addTask("velho");
    f.tasks.toggleTask(1);
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #1 editada.", run(f, "edit-task 1 Pão @casa").c_str());
    TEST_ASSERT_EQUAL_STRING("Pão @casa", f.tasks.getTasks()[0].title.c_str());
    TEST_ASSERT_TRUE(f.tasks.getTasks()[0].completed);
    TEST_ASSERT_EQUAL_STRING("[ERRO] Use: edit-task <id> <titulo>", run(f, "edit-task 1").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Use: edit-task <id> <titulo>", run(f, "edit-task x y").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Tarefa nao encontrada.", run(f, "edit-task 9 y").c_str());
}

void test_edit_note_por_id() {
    Fixture f;
    f.notes.addNote("T", "texto");
    run(f, "edit-note 1 Novo");  // sem "|": só o título
    TEST_ASSERT_EQUAL_STRING("Novo", f.notes.getNote(1)->title.c_str());
    TEST_ASSERT_EQUAL_STRING("texto", f.notes.getNote(1)->content.c_str());
    run(f, "edit-note 1 | outro texto");  // título vazio mantém
    TEST_ASSERT_EQUAL_STRING("Novo", f.notes.getNote(1)->title.c_str());
    TEST_ASSERT_EQUAL_STRING("outro texto", f.notes.getNote(1)->content.c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Nota #1 editada.", run(f, "edit-note 1 Final |").c_str());  // texto vazio apaga
    TEST_ASSERT_EQUAL_STRING("Final", f.notes.getNote(1)->title.c_str());
    TEST_ASSERT_EQUAL_STRING("", f.notes.getNote(1)->content.c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Nota nao encontrada.", run(f, "edit-note 5 x").c_str());
}

void test_edit_event_por_id() {
    Fixture f;
    f.events.addEvent("Prova", SimpleDate(2026, 12, 20));
    f.events.addEvent("Ana", SimpleDate(2000, 5, 3), true);
    TEST_ASSERT_EQUAL_STRING("[OK] Evento #1 editado: sex 15/01/2027", run(f, "edit-event 1 | 2027-01-15").c_str());
    const Event &e = f.events.getEvents()[0];
    TEST_ASSERT_EQUAL_STRING("Prova", e.title.c_str());
    TEST_ASSERT_TRUE(e.targetDate == SimpleDate(2027, 1, 15));
    run(f, "edit-event 1 Prova final");
    TEST_ASSERT_TRUE(f.events.getEvents()[0].targetDate == SimpleDate(2027, 1, 15));
    TEST_ASSERT_EQUAL_STRING("[OK] Aniversario #2 editado: 29/02", run(f, "edit-event 2 Ana Maria | 02-29").c_str());
    TEST_ASSERT_TRUE(f.events.getEvents()[1].annual);
    TEST_ASSERT_TRUE(f.events.getEvents()[1].targetDate == SimpleDate(2000, 2, 29));
    TEST_ASSERT_EQUAL_STRING("[OK] Aniversario #2 editado: 01/01", run(f, "edit-event 2 | 2027-01-01").c_str());
    TEST_ASSERT_TRUE(f.events.getEvents()[1].targetDate == SimpleDate(2000, 1, 1));  // só mês e dia
    TEST_ASSERT_EQUAL_STRING("[OK] Aniversario #2 editado: 15/03", run(f, "edit-event 2 | 15/03").c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Evento #1 editado: sex 11/12/2026", run(f, "edit-event 1 | sex").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Data invalida. Veja help.", run(f, "edit-event 1 | 2027-02-30").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Nada para mudar.", run(f, "edit-event 1 |").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Evento nao encontrado.", run(f, "edit-event 7 x").c_str());
}

// Spec 08: atalhos de data nos comandos (hoje no Fixture = ter 08/12/2026)
void test_atalhos_de_data_nos_comandos() {
    Fixture f;
    TEST_ASSERT_EQUAL_STRING("[OK] Evento #1 criado: sex 11/12/2026", run(f, "add-event Prova | sex").c_str());
    TEST_ASSERT_TRUE(f.events.getEvents()[0].targetDate == SimpleDate(2026, 12, 11));
    TEST_ASSERT_EQUAL_STRING("[OK] Evento #2 criado: qua 09/12/2026", run(f, "add-event Y | Amanhã").c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Aniversario #3 criado: 15/03", run(f, "add-bday Ana | 15/03").c_str());
    TEST_ASSERT_TRUE(f.events.getEvents()[2].annual);
    TEST_ASSERT_TRUE(f.events.getEvents()[2].targetDate == SimpleDate(2000, 3, 15));
    TEST_ASSERT_EQUAL_STRING("[OK] Aniversario #4 criado: 29/02", run(f, "add-bday Leo | 29/02").c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Aniversario #5 criado: 15/03", run(f, "add-bday Bia | 03-15").c_str());
    TEST_ASSERT_TRUE(f.events.getEvents()[4].targetDate == SimpleDate(2000, 3, 15));
    TEST_ASSERT_EQUAL_STRING("[ERRO] Data invalida. Veja help.", run(f, "add-event Z | 31/04").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Use: add-event <titulo> | <data>", run(f, "add-event Z").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Use: set-now AAAA-MM-DD", run(f, "set-now sex").c_str());
    TEST_ASSERT_TRUE(f.today == SimpleDate(2026, 12, 8));
}

std::string footer(Fixture &f) { return f.sm.build().rows[Screen::FOOTER].left; }

void test_edit_do_cursor_tarefa() {
    Fixture f;
    f.tasks.addTask("Comprar pao");
    f.key(InputType::RIGHT);  // Tarefas, cursor no filtro
    f.type("edit\n");
    TEST_ASSERT_EQUAL_STRING("[ERRO] Nenhum item no cursor.", footer(f).c_str());
    f.key(InputType::DOWN);
    TEST_ASSERT_EQUAL(ScreenManager::TYPING, f.type("edit\n"));
    TEST_ASSERT_EQUAL_STRING("edit Comprar pao", f.sm.line().c_str());
    f.sm.handle(InputEvent(InputType::CHAR, '\b'));
    f.sm.handle(InputEvent(InputType::CHAR, '\b'));
    TEST_ASSERT_EQUAL(ScreenManager::DATA, f.type("ão\n"));
    TEST_ASSERT_EQUAL_STRING("Comprar pão", f.tasks.getTasks()[0].title.c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #1 editada.", footer(f).c_str());
}

void test_edit_do_cursor_evento_e_nota() {
    Fixture f;
    f.events.addEvent("Ana", SimpleDate(2000, 5, 3), true);
    f.events.addEvent("Prova", SimpleDate(2026, 12, 20));
    f.notes.addNote("Ideias", "abc");
    f.key(InputType::RIGHT);
    f.key(InputType::RIGHT);  // Eventos: Prova (12 dias) vem antes de Ana (maio)
    f.key(InputType::DOWN);
    f.type("edit\n");
    TEST_ASSERT_EQUAL_STRING("edit Prova | 20/12/2026", f.sm.line().c_str());
    f.key(InputType::BACK);
    f.key(InputType::DOWN);
    f.type("edit\n");
    TEST_ASSERT_EQUAL_STRING("edit Ana | 03/05", f.sm.line().c_str());
    f.key(InputType::BACK);
    f.type("edit | 2026-12-09\n");  // aniversário guarda só mês e dia
    TEST_ASSERT_EQUAL_STRING("[OK] Aniversario #1 editado: 09/12", footer(f).c_str());
    f.type("abrir 1\n");  // nota aberta
    f.type("edit\n");
    TEST_ASSERT_EQUAL_STRING("edit Ideias | abc", f.sm.line().c_str());
    f.key(InputType::BACK);
    f.type("edit Ideias | abc def\n");
    TEST_ASSERT_EQUAL_STRING("abc def", f.notes.getNote(1)->content.c_str());
    f.type("page 1\n");  // Início, cursor no título Próximos
    f.type("edit x\n");
    TEST_ASSERT_EQUAL_STRING("[ERRO] Nenhum item no cursor.", footer(f).c_str());
}

// ---------- Shortcodes e checklists (spec 05) ----------
std::vector<NoteView::Line> lay(Fixture &f, const std::string &c, const std::set<int> &flip = std::set<int>()) {
    return NoteView::layout(c, f.mono, f.tasks, f.events, f.today, flip);
}

void test_nota_divide_checklist_numa_linha() {
    Fixture f;
    std::vector<NoteView::Line> l = lay(f, "Feira - [ ] leite - [x] pão\nfim");
    TEST_ASSERT_EQUAL(4, l.size());
    TEST_ASSERT_EQUAL_STRING("Feira", l[0].text.c_str());
    TEST_ASSERT_EQUAL_STRING("[  ] leite", l[1].text.c_str());
    TEST_ASSERT_EQUAL(NoteView::CHECK, l[1].action);
    TEST_ASSERT_EQUAL_STRING("[x] pão", l[2].text.c_str());
    TEST_ASSERT_EQUAL(1, l[2].ref);
    TEST_ASSERT_EQUAL_STRING("fim", l[3].text.c_str());
    std::set<int> flip;
    flip.insert(0);
    flip.insert(1);
    l = lay(f, "- [ ] leite - [x] pão", flip);
    TEST_ASSERT_EQUAL_STRING("[x] leite", l[0].text.c_str());
    TEST_ASSERT_EQUAL_STRING("[  ] pão", l[1].text.c_str());
    TEST_ASSERT_FALSE(NoteView::interactive(lay(f, "texto - sem [ ] item")));
}

void test_nota_shortcode_evento() {
    Fixture f;  // hoje 2026-12-08
    f.events.addEvent("Prova", SimpleDate(2026, 12, 9));
    f.events.addEvent("Natal", SimpleDate(2026, 12, 25));
    f.events.addEvent("Ana", SimpleDate(2000, 12, 8), true);
    f.events.addEvent("Velho", SimpleDate(2026, 1, 1));
    std::vector<NoteView::Line> l = lay(f, "{{evento:1}}\n{{event:2}}\n{{evento:3}}\n{{evento:4}}\n{{evento:9}}\n{{evento:x");
    TEST_ASSERT_EQUAL_STRING("Prova (amanhã)", l[0].text.c_str());
    TEST_ASSERT_EQUAL_STRING("Natal (em 17 d)", l[1].text.c_str());
    TEST_ASSERT_EQUAL_STRING("Ana (hoje)", l[2].text.c_str());
    TEST_ASSERT_EQUAL_STRING("Velho (passou)", l[3].text.c_str());
    TEST_ASSERT_EQUAL_STRING("(evento #9 não existe)", l[4].text.c_str());
    TEST_ASSERT_EQUAL_STRING("{{evento:x", l[5].text.c_str());  // mal escrito fica como texto
}

void test_nota_shortcode_tarefas() {
    Fixture f;
    f.tasks.addTask("luz @casa");
    f.tasks.addTask("relatorio @trab");
    f.tasks.addTask("lixo @casa");
    f.tasks.toggleTask(1);
    std::vector<NoteView::Line> l = lay(f, "Hoje: {{tasks:2, 9}} e {{tarefas:@casa}}");
    TEST_ASSERT_EQUAL(6, l.size());
    TEST_ASSERT_EQUAL_STRING("Hoje:", l[0].text.c_str());
    TEST_ASSERT_EQUAL_STRING("[  ] #2 relatorio", l[1].text.c_str());
    TEST_ASSERT_EQUAL_STRING("@trab", l[1].right.c_str());
    TEST_ASSERT_EQUAL(NoteView::TASK, l[1].action);
    TEST_ASSERT_EQUAL(2, l[1].ref);
    TEST_ASSERT_EQUAL_STRING("(tarefa #9 não existe)", l[2].text.c_str());
    TEST_ASSERT_EQUAL_STRING("e", l[3].text.c_str());
    TEST_ASSERT_EQUAL_STRING("[  ] #3 lixo", l[4].text.c_str());  // pendentes primeiro
    TEST_ASSERT_EQUAL_STRING("[x] #1 luz", l[5].text.c_str());
    TEST_ASSERT_EQUAL_STRING("(nenhuma tarefa @x)", lay(f, "{{tasks:@x}}")[0].text.c_str());
}

void test_nota_marca_tarefa_e_checklist_volatil() {
    Fixture f;
    f.tasks.addTask("luz");
    f.notes.addNote("Rotina", "- [ ] cafe - [ ] agua {{tasks:1}}");
    f.notes.addNote("Outra", "x");
    f.type("abrir 1\n");
    Screen s = f.sm.build();
    TEST_ASSERT_TRUE(s.content(0).selected);
    TEST_ASSERT_EQUAL_STRING("linha 1 de 3", s.rows[Screen::HEADER_2].right.c_str());
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL_STRING("[x] cafe", f.sm.build().content(0).left.c_str());
    TEST_ASSERT_EQUAL_STRING("- [ ] cafe - [ ] agua {{tasks:1}}", f.notes.getNote(1)->content.c_str());  // texto intacto
    f.key(InputType::DOWN);
    f.key(InputType::DOWN);
    f.key(InputType::SELECT);
    TEST_ASSERT_TRUE(f.tasks.getTasks()[0].completed);  // tarefa de verdade
    s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #1 concluída.", s.rows[Screen::FOOTER].left.c_str());
    TEST_ASSERT_EQUAL_STRING("[x] #1 luz", s.content(2).left.c_str());
    TEST_ASSERT_TRUE(s.content(2).selected);
    TEST_ASSERT_EQUAL(ScreenManager::NO_CHANGE, f.key(InputType::DOWN));  // não passa do fim
    // sai e volta: checklist volta ao texto
    f.key(InputType::BACK);
    f.type("abrir 1\n");
    TEST_ASSERT_EQUAL_STRING("[  ] cafe", f.sm.build().content(0).left.c_str());
    // muda o texto: estado volátil some
    f.key(InputType::SELECT);
    f.type("edit-note 1 | - [ ] cafe - [ ] pao\n");
    TEST_ASSERT_EQUAL_STRING("[  ] cafe", f.sm.build().content(0).left.c_str());
}

void test_nota_sem_itens_rola_sem_cursor() {
    Fixture f;
    f.notes.addNote("Texto", "linha");
    f.type("abrir 1\n");
    Screen s = f.sm.build();
    TEST_ASSERT_FALSE(s.content(0).selected);
    TEST_ASSERT_EQUAL_STRING("", s.rows[Screen::HEADER_2].right.c_str());
    TEST_ASSERT_EQUAL(ScreenManager::NO_CHANGE, f.key(InputType::SELECT));
}

// ---------- Contexto à direita e nota de evento (spec 06) ----------
void test_titulo_sem_contexto() {
    Task a(1, "@casa Comprar pão");
    TEST_ASSERT_EQUAL_STRING("Comprar pão", a.plainTitle().c_str());
    Task b(2, "Revisar  @trab relatório @pc");
    TEST_ASSERT_EQUAL_STRING("Revisar relatório", b.plainTitle().c_str());
    Task c(3, "@so");
    TEST_ASSERT_EQUAL_STRING("@so", c.plainTitle().c_str());
    Task d(4, "e-mail @ fim");  // "@" sozinho não é contexto
    TEST_ASSERT_EQUAL_STRING("e-mail @ fim", d.plainTitle().c_str());
}

void test_contexto_a_direita_no_inicio() {
    Fixture f;
    f.tasks.addTask("@casa Comprar pão @mercado");
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("[  ] Comprar pão", s.content(7).left.c_str());
    TEST_ASSERT_EQUAL_STRING("@casa @mercado", s.content(7).right.c_str());
    TEST_ASSERT_TRUE(s.content(7).rightMuted);
    f.key(InputType::DOWN);
    f.key(InputType::DOWN);  // Próximos, Tarefas, a tarefa
    f.type("edit\n");
    TEST_ASSERT_EQUAL_STRING("edit @casa Comprar pão @mercado", f.sm.line().c_str());  // edit usa o título original
}

void test_nota_a_partir_do_evento() {
    Fixture f;
    f.events.addEvent("Prova", SimpleDate(2026, 12, 13));
    f.type("nota\n");  // Início, cursor no título Próximos
    TEST_ASSERT_EQUAL_STRING("[ERRO] Nenhum evento no cursor.", f.sm.build().rows[Screen::FOOTER].left.c_str());
    f.key(InputType::DOWN);  // Prova
    TEST_ASSERT_EQUAL(ScreenManager::DATA, f.type("nota levar calculadora\n"));
    TEST_ASSERT_EQUAL(ScreenManager::READ_NOTE, f.sm.state());
    const Note *n = f.notes.getNote(1);
    TEST_ASSERT_EQUAL_STRING("Prova", n->title.c_str());
    TEST_ASSERT_EQUAL_STRING("{{evento:1}} levar calculadora", n->content.c_str());
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("Prova (em 5 d) levar calculadora", s.content(0).left.c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Nota #1 criada.", s.rows[Screen::FOOTER].left.c_str());
    // em Eventos, sem texto
    f.type("page 3\n");
    f.key(InputType::DOWN);
    f.type("nota\n");
    TEST_ASSERT_EQUAL_STRING("{{evento:1}}", f.notes.getNote(2)->content.c_str());
}

void test_contexto_em_linha_propria_e_limite() {
    MonoMeasurer m(12);  // 38 caracteres por linha
    Task a(1, "abcde fghij klmno pqrst uvwxyz @trabalho");
    std::vector<Row> r = TaskView::rows(a, "#1 [  ] ", m);
    TEST_ASSERT_EQUAL(2, r.size());  // a primeira linha ficou cheia (38): o contexto vai para outra
    TEST_ASSERT_EQUAL_STRING("", r[1].left.c_str());
    TEST_ASSERT_EQUAL_STRING("@trabalho", r[1].right.c_str());
    std::string longo;
    for (int i = 0; i < 200; i++) longo += "palavra ";
    Task b(2, longo + "@x");
    r = TaskView::rows(b, "#2 [  ] ", m);
    TEST_ASSERT_EQUAL(Screen::CONTENT_ROWS, r.size());
    TEST_ASSERT_EQUAL_STRING("...", r[r.size() - 2].left.substr(r[r.size() - 2].left.size() - 3).c_str());
    TEST_ASSERT_EQUAL_STRING("@x", r.back().right.c_str());
    TEST_ASSERT_EQUAL(1, TaskView::rows(b, "[  ] ", m, 1).size());
}

void test_nota_cursor_por_item() {
    Fixture f;
    f.notes.addNote("N", "- [ ] um item de checklist bem comprido que ocupa duas linhas - [ ] b\nfim");
    f.type("abrir 1\n");
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("[  ] b", s.content(2).left.c_str());
    f.key(InputType::DOWN);  // pula a segunda linha do primeiro item
    s = f.sm.build();
    TEST_ASSERT_TRUE(s.content(2).selected);
    TEST_ASSERT_FALSE(s.content(1).selected);
    f.key(InputType::DOWN);
    TEST_ASSERT_TRUE(f.sm.build().content(3).selected);  // "fim": linha de texto é uma parada
    f.key(InputType::UP);
    f.key(InputType::UP);
    TEST_ASSERT_TRUE(f.sm.build().content(0).selected);  // volta ao começo do primeiro item
    TEST_ASSERT_EQUAL(ScreenManager::NAV, f.sm.buttonClick());
    f.sm.buttonClick();
    f.sm.buttonClick();  // depois do último, o botão volta ao topo
    TEST_ASSERT_TRUE(f.sm.build().content(0).selected);
}

// ---------- Spec 09: prioridade ----------
int findRow(const Screen &s, const std::string &text) {
    for (int i = 0; i < Screen::CONTENT_ROWS; i++)
        if (s.content(i).left.find(text) != std::string::npos) return i;
    return -1;
}

void test_prioridade_comandos() {
    Fixture f;
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #1 criada.", run(f, "add-task Pagar luz !!! @casa").c_str());
    TEST_ASSERT_EQUAL_STRING("Pagar luz @casa", f.tasks.getTasks()[0].title.c_str());
    TEST_ASSERT_TRUE(f.tasks.getTasks()[0].priority == Priority::PRIORITY_HIGH);
    run(f, "add-task Ler livro");
    TEST_ASSERT_TRUE(f.tasks.getTasks()[1].priority == Priority::PRIORITY_MEDIUM);
    // na criação: ! baixa, !! normal, !!! ou mais alta; "!" colado na palavra é texto
    Fixture g;
    run(g, "add-task a !");
    run(g, "add-task !! b");
    run(g, "add-task c !!!!");
    run(g, "add-task urgente!");
    TEST_ASSERT_TRUE(g.tasks.getTasks()[0].priority == Priority::PRIORITY_LOW);
    TEST_ASSERT_EQUAL_STRING("a", g.tasks.getTasks()[0].title.c_str());
    TEST_ASSERT_TRUE(g.tasks.getTasks()[1].priority == Priority::PRIORITY_MEDIUM);
    TEST_ASSERT_EQUAL_STRING("b", g.tasks.getTasks()[1].title.c_str());
    TEST_ASSERT_TRUE(g.tasks.getTasks()[2].priority == Priority::PRIORITY_HIGH);
    TEST_ASSERT_TRUE(g.tasks.getTasks()[3].priority == Priority::PRIORITY_MEDIUM);
    TEST_ASSERT_EQUAL_STRING("urgente!", g.tasks.getTasks()[3].title.c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #2: prioridade baixa.", run(f, "prio-task 2 baixa").c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #2: prioridade alta.", run(f, "prio-task 2 A").c_str());
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #2: prioridade normal.", run(f, "prio-task 2 1").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Use: prio-task <id> alta|normal|baixa", run(f, "prio-task 2 muito").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Use: prio-task <id> alta|normal|baixa", run(f, "prio-task 2").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Tarefa nao encontrada.", run(f, "prio-task 9 alta").c_str());
    TEST_ASSERT_EQUAL_STRING("[ERRO] Use: add-task <titulo>", run(f, "add-task !").c_str());
    run(f, "edit-task 1 Pagar agua ! @casa");    // edit não muda a prioridade; o ! fica no texto
    TEST_ASSERT_EQUAL_STRING("Pagar agua ! @casa", f.tasks.getTasks()[0].title.c_str());
    TEST_ASSERT_TRUE(f.tasks.getTasks()[0].priority == Priority::PRIORITY_HIGH);
    // persistência
    TaskManager again(f.fs);
    again.loadFromFile();
    TEST_ASSERT_TRUE(again.getTasks()[0].priority == Priority::PRIORITY_HIGH);
    TEST_ASSERT_TRUE(again.getTasks()[1].priority == Priority::PRIORITY_MEDIUM);
    f.printed.clear();
    run(f, "prio-task 2 baixa");
    run(f, "listar");
    TEST_ASSERT_TRUE(f.printed.find("#1 [ ] ! Pagar agua ! @casa") != std::string::npos);
    TEST_ASSERT_TRUE(f.printed.find("#2 [ ] Ler livro (baixa)") != std::string::npos);
}

void test_prioridade_ordem_e_marca() {
    Fixture f;
    f.tasks.addTask("normal um");
    f.tasks.addTask("baixa", Priority::PRIORITY_LOW);
    f.tasks.addTask("urgente", Priority::PRIORITY_HIGH);
    f.tasks.addTask("normal dois");
    f.tasks.addTask("feita", Priority::PRIORITY_HIGH);
    f.tasks.toggleTask(5);
    f.key(InputType::RIGHT);  // Tarefas
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("#3 [  ] ! urgente", s.content(1).left.c_str());
    TEST_ASSERT_EQUAL_STRING("#1 [  ] normal um", s.content(2).left.c_str());
    TEST_ASSERT_EQUAL_STRING("#4 [  ] normal dois", s.content(3).left.c_str());
    TEST_ASSERT_EQUAL_STRING("#2 [  ] baixa", s.content(4).left.c_str());
    TEST_ASSERT_TRUE(s.content(4).style == RowStyle::MUTED);
    TEST_ASSERT_TRUE(s.content(2).style == RowStyle::NORMAL);
    TEST_ASSERT_EQUAL_STRING("#5 [x] ! feita", s.content(5).left.c_str());  // concluídas no fim
    // Início: mesma ordem
    f.key(InputType::LEFT);
    s = f.sm.build();
    int u = findRow(s, "urgente"), n = findRow(s, "normal um"), b = findRow(s, "[  ] baixa");
    TEST_ASSERT_TRUE(u >= 0 && u < n && n < b);
    TEST_ASSERT_EQUAL_STRING("[  ] ! urgente", s.content(u).left.c_str());
    TEST_ASSERT_TRUE(s.content(b).style == RowStyle::MUTED);
}

void test_prioridade_no_cursor() {
    Fixture f;
    f.tasks.addTask("a");
    f.tasks.addTask("b");
    f.key(InputType::RIGHT);
    f.type("prio alta\n");
    TEST_ASSERT_EQUAL_STRING("[ERRO] Nenhuma tarefa no cursor.", f.sm.build().rows[Screen::FOOTER].left.c_str());
    f.key(InputType::DOWN);
    f.key(InputType::DOWN);  // cursor em #2
    f.type("prio alta\n");
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("[OK] Tarefa #2: prioridade alta.", s.rows[Screen::FOOTER].left.c_str());
    TEST_ASSERT_EQUAL_STRING("#2 [  ] ! b", s.content(1).left.c_str());  // subiu
    TEST_ASSERT_TRUE(s.content(1).selected);                          // e o cursor foi junto
    // Ler nota: linha de {{tasks}}
    f.notes.addNote("N", "texto {{tasks:1}}");
    f.type("abrir 1\n");
    f.type("prio b\n");  // cursor em "texto"
    TEST_ASSERT_EQUAL_STRING("[ERRO] Nenhuma tarefa no cursor.", f.sm.build().rows[Screen::FOOTER].left.c_str());
    f.key(InputType::DOWN);
    f.type("prio b\n");
    TEST_ASSERT_TRUE(f.tasks.getTasks()[0].priority == Priority::PRIORITY_LOW);
    TEST_ASSERT_TRUE(f.sm.build().content(1).style == RowStyle::MUTED);
}

void test_prioridade_em_tasks_contexto() {
    Fixture f;
    f.tasks.addTask("x @c");
    f.tasks.addTask("y @c", Priority::PRIORITY_HIGH);
    std::vector<NoteView::Line> l = lay(f, "{{tasks:@c}}");
    TEST_ASSERT_EQUAL_STRING("[  ] #2 ! y", l[0].text.c_str());
    TEST_ASSERT_EQUAL_STRING("[  ] #1 x", l[1].text.c_str());
    l = lay(f, "{{tasks:1,2}}");  // lista explícita mantém a ordem escrita
    TEST_ASSERT_EQUAL_STRING("[  ] #1 x", l[0].text.c_str());
}

// ---------- Spec 10: busca ----------
void test_busca_tela() {
    Fixture f;
    f.tasks.addTask("Pagar luz @casa");
    f.tasks.addTask("Ler livro");
    f.tasks.addTask("Trocar lâmpada da luz", Priority::PRIORITY_HIGH);
    f.events.addEvent("Conta de luz vence", SimpleDate(2026, 12, 9));
    f.notes.addNote("Contas", "mensais\nluz, agua e internet");
    f.notes.addNote("Luz da sala", "");
    f.key(InputType::RIGHT);  // Tarefas
    TEST_ASSERT_EQUAL(ScreenManager::NAV, f.type("busca LUZ\n"));
    TEST_ASSERT_EQUAL(ScreenManager::SEARCH, f.sm.state());
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("Busca: LUZ", s.rows[Screen::HEADER_2].left.c_str());
    TEST_ASSERT_EQUAL_STRING("5 resultados", s.rows[Screen::HEADER_2].right.c_str());
    TEST_ASSERT_EQUAL_STRING("#3 [  ] ! Trocar lâmpada da luz", s.content(0).left.c_str());  // alta primeiro
    TEST_ASSERT_TRUE(s.content(0).selected);
    TEST_ASSERT_EQUAL_STRING("#1 [  ] Pagar luz", s.content(1).left.c_str());
    TEST_ASSERT_EQUAL_STRING("#1  Conta de luz vence", s.content(2).left.c_str());
    TEST_ASSERT_EQUAL_STRING("amanhã", s.content(2).right.c_str());
    TEST_ASSERT_EQUAL_STRING("#1  Contas", s.content(4).left.c_str());
    TEST_ASSERT_EQUAL_STRING("      luz, agua e internet", s.content(5).left.c_str());  // linha com a palavra
    TEST_ASSERT_TRUE(s.content(5).style == RowStyle::MUTED);
    TEST_ASSERT_EQUAL_STRING("#2  Luz da sala", s.content(6).left.c_str());  // sem texto: 1 linha
    TEST_ASSERT_EQUAL_STRING("", s.content(7).left.c_str());
    f.key(InputType::DOWN);
    TEST_ASSERT_EQUAL_STRING("2 de 5", f.sm.build().rows[Screen::HEADER_2].right.c_str());
    TEST_ASSERT_EQUAL(ScreenManager::NO_CHANGE, f.key(InputType::RIGHT));  // setas laterais não saem
    // Enter na tarefa: marca e continua na busca
    f.key(InputType::SELECT);
    TEST_ASSERT_TRUE(f.tasks.getTasks()[0].completed);
    TEST_ASSERT_EQUAL(ScreenManager::SEARCH, f.sm.state());
    TEST_ASSERT_EQUAL_STRING("#1 [x] Pagar luz", f.sm.build().content(1).left.c_str());  // concluídas no fim das tarefas
    TEST_ASSERT_TRUE(f.sm.build().content(1).selected);
    // Esc volta para Tarefas
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::TASKS, f.sm.state());
}

void test_busca_abre_nota_e_evento() {
    Fixture f;
    f.events.addEvent("Prova", SimpleDate(2026, 12, 20));
    f.notes.addNote("Ideias", "comprar encoder");
    f.type("/encoder\n");
    TEST_ASSERT_EQUAL(ScreenManager::SEARCH, f.sm.state());
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL(ScreenManager::READ_NOTE, f.sm.state());
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::SEARCH, f.sm.state());  // nota volta para a busca
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::HOME, f.sm.state());
    f.type("busca prova\n");
    f.key(InputType::SELECT);
    TEST_ASSERT_EQUAL(ScreenManager::EVENTS, f.sm.state());
    TEST_ASSERT_EQUAL_STRING("#1  Prova", f.sm.build().content(1).left.c_str());
    TEST_ASSERT_TRUE(f.sm.build().content(1).selected);
}

void test_busca_parecidos_e_vazia() {
    Fixture f;
    f.tasks.addTask("Revisar relatório");
    f.type("busca relatoro\n");
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("1 parecido", s.rows[Screen::HEADER_2].right.c_str());
    TEST_ASSERT_EQUAL_STRING("#1 [  ] Revisar relatório", s.content(0).left.c_str());
    f.type("busca xyz\n");
    s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("Nada encontrado.", s.content(0).left.c_str());
    TEST_ASSERT_EQUAL_STRING("", s.rows[Screen::HEADER_2].right.c_str());
    f.key(InputType::BACK);
    TEST_ASSERT_EQUAL(ScreenManager::HOME, f.sm.state());  // trocar a busca mantém a volta
    f.type("busca\n");
    TEST_ASSERT_EQUAL_STRING("[ERRO] Use: busca <texto>", f.sm.build().rows[Screen::FOOTER].left.c_str());
    TEST_ASSERT_EQUAL(ScreenManager::HOME, f.sm.state());
}

void test_busca_comandos_no_cursor() {
    Fixture f;
    f.tasks.addTask("a luz");
    f.tasks.addTask("b luz");
    f.type("/luz\n");
    f.key(InputType::DOWN);
    f.type("prio alta\n");
    TEST_ASSERT_TRUE(f.tasks.getTasks()[1].priority == Priority::PRIORITY_HIGH);
    Screen s = f.sm.build();
    TEST_ASSERT_EQUAL_STRING("#2 [  ] ! b luz", s.content(0).left.c_str());  // subiu, cursor junto
    TEST_ASSERT_TRUE(s.content(0).selected);
    f.type("edit b lampada\n");
    TEST_ASSERT_EQUAL_STRING("b lampada", f.tasks.getTasks()[1].title.c_str());
    s = f.sm.build();  // saiu da busca: cursor vai para o que sobrou
    TEST_ASSERT_EQUAL_STRING("#1 [  ] a luz", s.content(0).left.c_str());
    TEST_ASSERT_TRUE(s.content(0).selected);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_cabecalho_duas_linhas);
    RUN_TEST(test_cabecalho_posicao_na_lista);
    RUN_TEST(test_rodape_linha_e_resposta);
    RUN_TEST(test_rodape_mostra_o_final_da_linha_longa);
    RUN_TEST(test_esc_apaga_a_linha_antes_de_voltar);
    RUN_TEST(test_inicio_abre_secoes);
    RUN_TEST(test_esquerda_direita_circulam_secoes);
    RUN_TEST(test_cursor_nao_da_a_volta_mas_o_botao_da);
    RUN_TEST(test_rolagem_mantem_cursor_visivel);
    RUN_TEST(test_marcar_tarefa_mantem_cursor_no_item);
    RUN_TEST(test_apagar_item_selecionado_fica_na_posicao);
    RUN_TEST(test_contextos_das_tarefas);
    RUN_TEST(test_filtro_de_contexto);
    RUN_TEST(test_filtro_de_eventos);
    RUN_TEST(test_abrir_e_rolar_nota);
    RUN_TEST(test_mover_cursor_muda_duas_linhas);
    RUN_TEST(test_digitar_muda_so_o_rodape);
    RUN_TEST(test_politica_de_atualizacao);
    RUN_TEST(test_faixas_de_linhas);
    RUN_TEST(test_titulo_sem_contexto);
    RUN_TEST(test_contexto_a_direita_no_inicio);
    RUN_TEST(test_nota_a_partir_do_evento);
    RUN_TEST(test_nota_divide_checklist_numa_linha);
    RUN_TEST(test_nota_shortcode_evento);
    RUN_TEST(test_nota_shortcode_tarefas);
    RUN_TEST(test_nota_marca_tarefa_e_checklist_volatil);
    RUN_TEST(test_nota_sem_itens_rola_sem_cursor);
    RUN_TEST(test_edit_task_por_id);
    RUN_TEST(test_edit_note_por_id);
    RUN_TEST(test_edit_event_por_id);
    RUN_TEST(test_edit_do_cursor_tarefa);
    RUN_TEST(test_edit_do_cursor_evento_e_nota);
    RUN_TEST(test_comandos_de_dados_e_confirmacao);
    RUN_TEST(test_comandos_de_navegacao);
    RUN_TEST(test_inicio_resume_o_dia);
    RUN_TEST(test_inicio_vazio);
    RUN_TEST(test_inicio_limita_hoje_e_tarefas);
    RUN_TEST(test_inicio_acoes);
    RUN_TEST(test_textos_cabem_na_largura);
    RUN_TEST(test_tarefa_com_texto_inteiro);
    RUN_TEST(test_nota_cursor_por_item);
    RUN_TEST(test_contexto_em_linha_propria_e_limite);
    RUN_TEST(test_rolagem_com_tarefas_de_duas_linhas);
    RUN_TEST(test_ajuda_abre_rola_e_volta);
    RUN_TEST(test_ajuda_cabe_na_tela);
    RUN_TEST(test_ajuda_no_serial_alinhada);
    RUN_TEST(test_atalhos_de_data_nos_comandos);
    RUN_TEST(test_prioridade_comandos);
    RUN_TEST(test_prioridade_ordem_e_marca);
    RUN_TEST(test_prioridade_no_cursor);
    RUN_TEST(test_prioridade_em_tasks_contexto);
    RUN_TEST(test_busca_tela);
    RUN_TEST(test_busca_abre_nota_e_evento);
    RUN_TEST(test_busca_parecidos_e_vazia);
    RUN_TEST(test_busca_comandos_no_cursor);
    return UNITY_END();
}
