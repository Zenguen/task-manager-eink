// Testes da lógica de negócio no PC:  pio test -e desktop
// Spec: docs/specs/00-fundacao.md
#include <unity.h>
#include <string>
#include <vector>

#include "IStorage.h"
#include "TaskManager.h"
#include "NoteManager.h"
#include "EventManager.h"
#include "InputService.h"
#include "DateParser.h"
#include "Search.h"

void setUp() {}
void tearDown() {}

// ---------- Edição (spec 03) ----------
void test_editar_nos_gerenciadores() {
    MemoryStorage fs;
    {
        TaskManager t(fs);
        uint32_t id = t.addTask("velho");
        t.toggleTask(id);
        TEST_ASSERT_TRUE(t.renameTask(id, "novo"));
        TEST_ASSERT_FALSE(t.renameTask(99, "x"));
        EventManager e(fs);
        uint32_t b = e.addEvent("Ana", SimpleDate(2000, 5, 3), true);
        TEST_ASSERT_TRUE(e.updateEvent(b, "Ana Maria", SimpleDate(2000, 6, 4)));
        TEST_ASSERT_FALSE(e.updateEvent(99, "x", SimpleDate(2000, 1, 1)));
    }
    TaskManager t(fs);
    t.loadFromFile();
    TEST_ASSERT_EQUAL_STRING("novo", t.getTasks()[0].title.c_str());
    TEST_ASSERT_TRUE(t.getTasks()[0].completed);
    EventManager e(fs);
    e.loadFromFile();
    TEST_ASSERT_EQUAL_STRING("Ana Maria", e.getEvents()[0].title.c_str());
    TEST_ASSERT_TRUE(e.getEvents()[0].annual);
    TEST_ASSERT_EQUAL(6, e.getEvents()[0].targetDate.month);
    TEST_ASSERT_EQUAL(4, e.getEvents()[0].targetDate.day);
}

// ---------- Calendário ----------
void test_bissextos() {
    TEST_ASSERT_TRUE(SimpleDate::isLeap(2024));
    TEST_ASSERT_TRUE(SimpleDate::isLeap(2000));
    TEST_ASSERT_FALSE(SimpleDate::isLeap(1900));
    TEST_ASSERT_FALSE(SimpleDate::isLeap(2026));
    TEST_ASSERT_EQUAL(29, SimpleDate::daysInMonth(2028, 2));
    TEST_ASSERT_EQUAL(28, SimpleDate::daysInMonth(2027, 2));
    TEST_ASSERT_EQUAL(30, SimpleDate::daysInMonth(2026, 4));
    TEST_ASSERT_EQUAL(31, SimpleDate::daysInMonth(2026, 12));
}

void test_datas_validas() {
    TEST_ASSERT_TRUE(SimpleDate(2028, 2, 29).isValid());
    TEST_ASSERT_FALSE(SimpleDate(2027, 2, 29).isValid());
    TEST_ASSERT_FALSE(SimpleDate(2026, 4, 31).isValid());
    TEST_ASSERT_FALSE(SimpleDate(2026, 13, 1).isValid());
    TEST_ASSERT_FALSE(SimpleDate(2026, 1, 0).isValid());
}

void test_dias_exatos() {
    TEST_ASSERT_EQUAL(0, SimpleDate(1970, 1, 1).toTotalDays());
    TEST_ASSERT_EQUAL(1, SimpleDate(2026, 3, 1).toTotalDays() - SimpleDate(2026, 2, 28).toTotalDays());
    TEST_ASSERT_EQUAL(2, SimpleDate(2028, 3, 1).toTotalDays() - SimpleDate(2028, 2, 28).toTotalDays());
    TEST_ASSERT_EQUAL(1, SimpleDate(2027, 1, 1).toTotalDays() - SimpleDate(2026, 12, 31).toTotalDays());
    TEST_ASSERT_EQUAL(365, SimpleDate(2027, 12, 8).toTotalDays() - SimpleDate(2026, 12, 8).toTotalDays());
    TEST_ASSERT_EQUAL(366, SimpleDate(2028, 12, 8).toTotalDays() - SimpleDate(2027, 12, 8).toTotalDays());
}

void test_dia_da_semana() {
    TEST_ASSERT_EQUAL(4, SimpleDate(1970, 1, 1).weekday());   // quinta
    TEST_ASSERT_EQUAL(2, SimpleDate(2026, 12, 8).weekday());  // terça
    TEST_ASSERT_EQUAL(2, SimpleDate(2028, 2, 29).weekday());  // terça
}

// ---------- Eventos ----------
void test_evento_unico() {
    Event e(1, "Prova", SimpleDate(2026, 12, 25));
    TEST_ASSERT_EQUAL(17, EventManager::daysUntil(e, SimpleDate(2026, 12, 8)));
    TEST_ASSERT_EQUAL(-1, EventManager::daysUntil(e, SimpleDate(2026, 12, 26)));
}

void test_aniversario_vira_o_ano() {
    Event e(1, "Ana", SimpleDate(2000, 1, 5), true);
    SimpleDate hoje(2026, 12, 8);
    TEST_ASSERT_TRUE(EventManager::nextOccurrence(e, hoje) == SimpleDate(2027, 1, 5));
    TEST_ASSERT_EQUAL(28, EventManager::daysUntil(e, hoje));
    TEST_ASSERT_EQUAL(0, EventManager::daysUntil(e, SimpleDate(2027, 1, 5)));
}

void test_aniversario_29_de_fevereiro() {
    Event e(1, "Leo", SimpleDate(2000, 2, 29), true);
    TEST_ASSERT_TRUE(EventManager::nextOccurrence(e, SimpleDate(2027, 1, 1)) == SimpleDate(2027, 2, 28));
    TEST_ASSERT_TRUE(EventManager::nextOccurrence(e, SimpleDate(2028, 1, 1)) == SimpleDate(2028, 2, 29));
    TEST_ASSERT_TRUE(EventManager::nextOccurrence(e, SimpleDate(2027, 3, 1)) == SimpleDate(2028, 2, 29));
}

void test_ordem_por_proximidade() {
    MemoryStorage fs;
    EventManager mgr(fs);
    mgr.addEvent("passou ontem", SimpleDate(2026, 12, 7));
    mgr.addEvent("daqui a 10", SimpleDate(2026, 12, 18));
    mgr.addEvent("passou faz tempo", SimpleDate(2026, 1, 1));
    mgr.addEvent("hoje", SimpleDate(2026, 12, 8));
    mgr.addEvent("aniv amanha", SimpleDate(2000, 12, 9), true);

    std::vector<EventManager::DatedEvent> l = mgr.sortedByProximity(SimpleDate(2026, 12, 8));
    TEST_ASSERT_EQUAL(5, l.size());
    TEST_ASSERT_EQUAL_STRING("hoje", l[0].second->title.c_str());
    TEST_ASSERT_EQUAL_STRING("aniv amanha", l[1].second->title.c_str());
    TEST_ASSERT_EQUAL_STRING("daqui a 10", l[2].second->title.c_str());
    TEST_ASSERT_EQUAL_STRING("passou ontem", l[3].second->title.c_str());
    TEST_ASSERT_EQUAL_STRING("passou faz tempo", l[4].second->title.c_str());
}

// ---------- Gerenciadores + persistência ----------
void test_tarefas_crud_e_persistencia() {
    MemoryStorage fs;
    {
        TaskManager mgr(fs);
        TEST_ASSERT_EQUAL(1, mgr.addTask("Comprar pão"));
        TEST_ASSERT_EQUAL(2, mgr.addTask("Soldar teclado"));
        TEST_ASSERT_TRUE(mgr.toggleTask(2));
        TEST_ASSERT_FALSE(mgr.toggleTask(99));
        TEST_ASSERT_TRUE(mgr.deleteTask(1));
        TEST_ASSERT_FALSE(mgr.deleteTask(1));
    }
    TaskManager reloaded(fs);
    TEST_ASSERT_TRUE(reloaded.loadFromFile());
    TEST_ASSERT_EQUAL(1, reloaded.count());
    TEST_ASSERT_EQUAL_STRING("Soldar teclado", reloaded.getTasks()[0].title.c_str());
    TEST_ASSERT_TRUE(reloaded.getTasks()[0].completed);
    TEST_ASSERT_EQUAL(3, reloaded.addTask("nova"));  // nextId = maior id + 1
    TEST_ASSERT_TRUE(reloaded.clear());
    TEST_ASSERT_EQUAL(1, reloaded.addTask("depois do clear"));
}

void test_notas_persistem_utf8() {
    MemoryStorage fs;
    {
        NoteManager mgr(fs);
        mgr.addNote("Receita", "Pão de queijo: polvilho, ovos");
        TEST_ASSERT_TRUE(mgr.updateNote(1, "Receita", "Atualizada"));
    }
    NoteManager reloaded(fs);
    TEST_ASSERT_TRUE(reloaded.loadFromFile());
    TEST_ASSERT_EQUAL_STRING("Atualizada", reloaded.getNote(1)->content.c_str());
}

void test_eventos_persistem() {
    MemoryStorage fs;
    {
        EventManager mgr(fs);
        mgr.addEvent("Viagem", SimpleDate(2027, 3, 10));
        mgr.addEvent("Mãe", SimpleDate(2000, 5, 20), true);
    }
    EventManager reloaded(fs);
    TEST_ASSERT_TRUE(reloaded.loadFromFile());
    TEST_ASSERT_EQUAL(2, reloaded.count());
    TEST_ASSERT_TRUE(reloaded.getEvents()[1].annual);
    TEST_ASSERT_EQUAL(20, reloaded.getEvents()[1].targetDate.day);
}

void test_arquivo_ausente_ou_invalido() {
    MemoryStorage fs;
    TaskManager mgr(fs);
    TEST_ASSERT_FALSE(mgr.loadFromFile());
    fs.files["/tasks.json"] = "{isso nao e json";
    TEST_ASSERT_FALSE(mgr.loadFromFile());
}

// ---------- Entrada (modo híbrido) ----------
static std::vector<InputEvent> feedAll(AnsiInputParser &p, const char *bytes, uint32_t now = 0) {
    std::vector<InputEvent> out;
    for (const char *c = bytes; *c; c++) p.feed(static_cast<uint8_t>(*c), now, out);
    return out;
}

void test_entrada_setas() {
    AnsiInputParser p;
    std::vector<InputEvent> ev = feedAll(p, "\x1b[A\x1b[B\x1b[C\x1b[D");
    TEST_ASSERT_EQUAL(4, ev.size());
    TEST_ASSERT_TRUE(ev[0].type == InputType::UP);
    TEST_ASSERT_TRUE(ev[1].type == InputType::DOWN);
    TEST_ASSERT_TRUE(ev[2].type == InputType::RIGHT);
    TEST_ASSERT_TRUE(ev[3].type == InputType::LEFT);
}

void test_entrada_texto_e_enter() {
    AnsiInputParser p;
    std::vector<InputEvent> ev = feedAll(p, "ok\r\nx\n\x7f");
    TEST_ASSERT_EQUAL(6, ev.size());
    TEST_ASSERT_EQUAL('o', ev[0].ch);
    TEST_ASSERT_EQUAL('k', ev[1].ch);
    TEST_ASSERT_EQUAL('\n', ev[2].ch);  // \r\n = um Enter só
    TEST_ASSERT_EQUAL('x', ev[3].ch);
    TEST_ASSERT_EQUAL('\n', ev[4].ch);
    TEST_ASSERT_EQUAL('\b', ev[5].ch);
}

void test_entrada_esc_sozinho() {
    AnsiInputParser p;
    std::vector<InputEvent> ev = feedAll(p, "\x1b", 1000);
    TEST_ASSERT_EQUAL(0, ev.size());
    p.tick(1010, ev);
    TEST_ASSERT_EQUAL(0, ev.size());  // ainda pode ser o começo de uma seta
    p.tick(1050, ev);
    TEST_ASSERT_EQUAL(1, ev.size());
    TEST_ASSERT_TRUE(ev[0].type == InputType::BACK);

    ev = feedAll(p, "\x1bq");  // Esc seguido de letra: BACK + 'q'
    TEST_ASSERT_EQUAL(2, ev.size());
    TEST_ASSERT_TRUE(ev[0].type == InputType::BACK);
    TEST_ASSERT_EQUAL('q', ev[1].ch);
}

void test_entrada_sequencia_desconhecida_ignorada() {
    AnsiInputParser p;
    std::vector<InputEvent> ev = feedAll(p, "\x1b[3~a");  // Delete
    TEST_ASSERT_EQUAL(1, ev.size());
    TEST_ASSERT_EQUAL('a', ev[0].ch);
}

// ---------- Spec 08: atalhos de data (hoje = qua 09/12/2026) ----------
static SimpleDate pd(const char *txt, SimpleDate today = SimpleDate(2026, 12, 9)) {
    SimpleDate out(0, 0, 0);
    if (!DateParser::parse(txt, today, out)) return SimpleDate(0, 0, 0);
    return out;
}
#define DATE_EQ(y, m, d, txt) TEST_ASSERT_TRUE_MESSAGE(pd(txt) == SimpleDate(y, m, d), txt)
#define DATE_ERR(txt) TEST_ASSERT_TRUE_MESSAGE(pd(txt) == SimpleDate(0, 0, 0), txt)

void test_atalhos_relativos() {
    DATE_EQ(2026, 12, 9, "hoje");
    DATE_EQ(2026, 12, 10, "amanha");
    DATE_EQ(2026, 12, 10, "Amanhã");
    DATE_EQ(2026, 12, 10, "  AMANHÃ ");
    DATE_EQ(2026, 12, 11, "depois");
    DATE_EQ(2026, 12, 12, "+3");
    DATE_EQ(2026, 12, 12, "+3d");
    DATE_EQ(2026, 12, 9, "+0");
    DATE_EQ(2026, 12, 23, "+2s");
    DATE_EQ(2027, 1, 9, "+1m");
    DATE_EQ(2027, 12, 9, "+1a");
    DATE_EQ(2027, 1, 8, "+30d");  // vira o ano
    TEST_ASSERT_TRUE(pd("+1m", SimpleDate(2027, 1, 31)) == SimpleDate(2027, 2, 28));
    TEST_ASSERT_TRUE(pd("+1m", SimpleDate(2028, 1, 31)) == SimpleDate(2028, 2, 29));
    TEST_ASSERT_TRUE(pd("+1a", SimpleDate(2028, 2, 29)) == SimpleDate(2029, 2, 28));
    TEST_ASSERT_TRUE(pd("+1m", SimpleDate(2026, 12, 15)) == SimpleDate(2027, 1, 15));
}

void test_atalhos_dia_da_semana() {
    DATE_EQ(2026, 12, 11, "sex");
    DATE_EQ(2026, 12, 16, "qua");  // hoje é quarta: vai para a próxima
    DATE_EQ(2026, 12, 10, "qui");
    DATE_EQ(2026, 12, 12, "sab");
    DATE_EQ(2026, 12, 12, "SÁB");
    DATE_EQ(2026, 12, 12, "sábado");
    DATE_EQ(2026, 12, 13, "dom");
    DATE_EQ(2026, 12, 14, "segunda-feira");
    DATE_EQ(2026, 12, 15, "terça");
    DATE_EQ(2026, 12, 15, "Terca-Feira");
    DATE_EQ(2026, 12, 11, "sexta");
}

void test_atalhos_datas_fixas() {
    DATE_EQ(2026, 12, 25, "25/12");
    DATE_EQ(2026, 12, 9, "09/12");  // hoje ainda vale
    DATE_EQ(2027, 3, 15, "15/03");  // já passou este ano
    DATE_EQ(2027, 1, 5, "5/1");
    DATE_EQ(2028, 2, 29, "29/02");  // próximo bissexto
    DATE_EQ(2027, 3, 15, "15/03/2027");
    DATE_EQ(2027, 3, 15, "15/3/27");
    DATE_EQ(2026, 1, 1, "01/01/2026");  // data exata pode estar no passado
    DATE_EQ(2027, 1, 15, "2027-01-15");
    DATE_EQ(2027, 3, 15, "03-15");
}

void test_atalhos_erros() {
    DATE_ERR("");
    DATE_ERR("abc");
    DATE_ERR("+");
    DATE_ERR("+3x");
    DATE_ERR("+ 3");
    DATE_ERR("+1000");
    DATE_ERR("31/04");
    DATE_ERR("29/02/2027");
    DATE_ERR("15/13");
    DATE_ERR("1999-01-01");
    DATE_ERR("15/03/1999");
    DATE_ERR("15/03/202");
    DATE_ERR("2027-02-30");
    DATE_ERR("2027-01");
    DATE_ERR("12345-01-01");
    DATE_ERR("15/03 x");
    DATE_ERR("sexta feira");
}

// ---------- Spec 10: busca ----------
void test_busca_compara() {
    std::vector<std::string> w = Search::words("  Luz  CASA ");
    TEST_ASSERT_EQUAL(2, w.size());
    TEST_ASSERT_TRUE(Search::matches(w, Search::normalize("Pagar luz @casa"), false));
    TEST_ASSERT_FALSE(Search::matches(Search::words("luz trab"), Search::normalize("Pagar luz @casa"), false));
    TEST_ASSERT_TRUE(Search::matches(Search::words("agua"), Search::normalize("Conta de Água"), false));
    TEST_ASSERT_TRUE(Search::matches(Search::words("pag"), Search::normalize("Pagar"), false));
    TEST_ASSERT_FALSE(Search::matches(Search::words(""), "x", false));
    // parecidos: 1 erro em palavra de 4+ letras
    TEST_ASSERT_FALSE(Search::matches(Search::words("relatoro"), "relatorio final", false));
    TEST_ASSERT_TRUE(Search::matches(Search::words("relatoro"), "relatorio final", true));   // falta 1
    TEST_ASSERT_TRUE(Search::matches(Search::words("relatorxo"), "relatorio final", true));  // troca 1
    TEST_ASSERT_TRUE(Search::matches(Search::words("relattorio"), "relatorio final", true)); // sobra 1
    TEST_ASSERT_FALSE(Search::matches(Search::words("rlatoro"), "relatorio final", true));   // 2 erros
    TEST_ASSERT_FALSE(Search::matches(Search::words("lux"), "luz", true));                    // curta: só exato
    TEST_ASSERT_EQUAL(0, Search::substringDistance("luz", "pagar luz"));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_editar_nos_gerenciadores);
    RUN_TEST(test_bissextos);
    RUN_TEST(test_datas_validas);
    RUN_TEST(test_dias_exatos);
    RUN_TEST(test_dia_da_semana);
    RUN_TEST(test_evento_unico);
    RUN_TEST(test_aniversario_vira_o_ano);
    RUN_TEST(test_aniversario_29_de_fevereiro);
    RUN_TEST(test_ordem_por_proximidade);
    RUN_TEST(test_tarefas_crud_e_persistencia);
    RUN_TEST(test_notas_persistem_utf8);
    RUN_TEST(test_eventos_persistem);
    RUN_TEST(test_arquivo_ausente_ou_invalido);
    RUN_TEST(test_entrada_setas);
    RUN_TEST(test_entrada_texto_e_enter);
    RUN_TEST(test_entrada_esc_sozinho);
    RUN_TEST(test_entrada_sequencia_desconhecida_ignorada);
    RUN_TEST(test_atalhos_relativos);
    RUN_TEST(test_atalhos_dia_da_semana);
    RUN_TEST(test_atalhos_datas_fixas);
    RUN_TEST(test_atalhos_erros);
    RUN_TEST(test_busca_compara);
    return UNITY_END();
}
