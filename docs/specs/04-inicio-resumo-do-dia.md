# Spec 04: Início como resumo do dia

## Objetivo

Ao ligar a placa (ou voltar ao Início), ver o dia sem navegar: o que está marcado para hoje, o que vem pela frente e as tarefas abertas. Também dá para agir direto dali: marcar uma tarefa, abrir um evento, editar com `edit`.

Substitui a seção "HOME (Início)" da spec 01. O resto da spec 01 continua valendo.

## 1. Layout (15 linhas de conteúdo)

```
Hoje                           2 eventos     <- título, não selecionável
  * Ana                                      <- aniversário hoje (com "*")
  Reunião do condomínio
                                             <- linha vazia
Próximos                                     <- título, abre Eventos
  Prova de cálculo                 amanhã
  Dentista                      sex 11/12
  * Bruno                            23 d
                                             <- linha vazia
Tarefas                       5 pendentes    <- título, abre Tarefas
  [  ] Comprar encoder @casa
  [  ] Pagar luz
  +3 tarefas                                 <- cinza, não selecionável
                                             <- linha vazia
Notas                             4 notas    <- última linha, abre Notas
```

- **Hoje:** eventos e aniversários de hoje (`daysUntil == 0`). À direita do título, `1 evento` / `N eventos` (nada quando não há). Sem eventos: `(nada marcado para hoje)` em cinza. Até 3 linhas; com mais de 3, a terceira vira `+N hoje` em cinza.
- **Próximos:** os 3 próximos a partir de amanhã (`daysUntil >= 1`), na ordem de `sortedByProximity`. À direita: `amanhã` (1 dia), dia da semana abreviado e data (`sex 11/12`, de 2 a 6 dias), `N d` (7 dias ou mais). Sem nenhum: `(nenhum)` em cinza.
- **Tarefas:** pendentes, por id, uma linha cada (`[  ] título`, cortado com "..."). Usam as linhas que sobram até a linha vazia antes de Notas. Se não couberem todas, a última linha disponível vira `+N tarefas` em cinza. Sem pendentes: `(nenhuma)` em cinza. No pior caso (3 hoje e 3 próximos) sobram 2 linhas.
- **Notas:** sempre na última linha (linha 15), com a contagem à direita.
- Títulos de seção usam o estilo `TITLE` (sublinhado), como hoje. O cabeçalho continua o mesmo ("Início" na linha 2).

## 2. Cursor e ações

Itens selecionáveis, de cima para baixo: eventos de hoje, título Próximos, eventos próximos, título Tarefas, tarefas, Notas. As linhas cinzas e o título "Hoje" são pulados.

| Item | `SELECT` (Enter / segurar o botão) | `edit` |
|---|---|---|
| Título (Próximos, Tarefas, Notas) | Abre a seção | `[ERRO] Nenhum item no cursor.` |
| Evento | Abre Eventos com o cursor nele (filtro volta para "todos") | Edita o evento (spec 03) |
| Tarefa | Marca como feita. Ela sai do Início e o rodapé mostra `[OK] Tarefa #N concluída.` | Edita a tarefa (spec 03) |

O cursor começa no primeiro item selecionável. Depois de uma mudança (marcar tarefa, comando), ele fica no mesmo item pelo id; se o item saiu do Início, fica na mesma posição.

O botão GPIO21 segue igual: clique = próximo item (dá a volta), duplo = próxima seção, segurar = selecionar. Então, só com o botão, dá para marcar as tarefas do dia.

## 3. Atualização da tela

Nada muda na política: mover o cursor no Início é atualização parcial (mesmo estado). A virada do dia já faz a completa, e o Início recalcula "Hoje" e "Próximos" com a data nova.

## 4. Testes (PC)

- Layout com hoje, próximos e tarefas; rótulos `amanhã`, `sex 11/12` e `N d`.
- Mais de 3 eventos hoje vira `+N hoje`; tarefas demais viram `+N tarefas`; Notas fica sempre na linha 15.
- Cursor pula título Hoje e linhas cinzas; `SELECT` em tarefa marca e mostra a resposta; em evento abre Eventos no item; `edit` funciona no Início.

## Fora do escopo

- Tarefas com data (para "tarefas de hoje"): hoje tarefas não têm data. Fica para depois, com os atalhos de data da Fase 2.
- Prioridade na ordem das tarefas (a prioridade ainda não aparece na UI).
