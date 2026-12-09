# Spec 09: Prioridade de tarefas

Objetivo: separar o que é urgente do resto, sem mudar o formato do arquivo. O campo `priority` já existe no `/tasks.json` (0, 1 ou 2; o padrão sempre foi 1) e passa a ser usado na tela.

## 1. Níveis

| Valor | Nome | Na tela |
|---|---|---|
| 2 | `alta` | `!` antes do título: `#4 [  ] ! Pagar luz` |
| 1 | `normal` (padrão) | como hoje |
| 0 | `baixa` | a tarefa inteira em cinza |

As tarefas que já existem continuam `normal`, porque o valor guardado é 1.

A marca vale em todo lugar onde a tarefa aparece: na lista de Tarefas, no Início e em `{{tasks:...}}` dentro das notas. A tarefa concluída mantém a marca.

## 2. Ordem

- **Tarefas** e **Início**: as pendentes vêm primeiro, em ordem de prioridade (alta, normal, baixa) e depois por id. As concluídas vêm no fim, por id, como antes.
- `{{tasks:@contexto}}` segue a mesma ordem. `{{tasks:3,5}}` mantém a ordem que foi escrita.
- Quando a prioridade muda, a tarefa muda de lugar e o cursor vai junto com ela (o cursor já segue o item pelo id).

## 3. Comandos

| Comando | Efeito |
|---|---|
| `add-task <título> !` / `!!` / `!!!` | Uma palavra feita só de exclamações, em qualquer posição do título, define a prioridade: `!` baixa, `!!` normal, `!!!` ou mais alta. Ela não fica no título. Sem exclamação, normal. `!` colado numa palavra (`urgente!`) é texto. (Pedido do usuário em 2026-12-09.) |
| `prio-task <id> <nível>` | Troca a prioridade. O nível pode ser `alta`/`normal`/`baixa`, `a`/`n`/`b` ou `2`/`1`/`0`. |
| `prio <nível>` | Troca a prioridade da tarefa do cursor: na lista de Tarefas, no Início ou numa linha de `{{tasks:...}}` em Ler nota. |

- Resposta: `[OK] Tarefa #4: prioridade alta.`
- Erros: `[ERRO] Use: prio-task <id> alta|normal|baixa`, `[ERRO] Tarefa nao encontrada.`, `[ERRO] Nenhuma tarefa no cursor.`
- `edit-task`/`edit` não mudam a prioridade. Um `!` digitado no `edit-task` fica no título como texto.
- `listar` (Serial) mostra `!` nas altas e `(baixa)` nas baixas.

## 4. Implementação

- `Task::priority` continua sendo o enum `Priority` (0 baixa, 1 média/normal, 2 alta). `TaskManager` ganha `setPriority(id, p)` e `addTask(título, p)`.
- `TaskView::rows` põe o `!` e o estilo cinza, então todos os lugares herdam a marca. `NoteView` passa a copiar o estilo da linha.
- A ordenação é estável (`std::stable_sort`) em `ScreenManager::visibleTasks`, nas pendentes do Início e em `NoteView::taskRefs` com `@contexto`.

## 5. Testes (PC)

- `add-task Pagar luz !!! @casa` grava "Pagar luz @casa" com prioridade alta; `!` dá baixa, `!!` normal, `!!!!` alta; `urgente!` fica no título.
- `prio-task` com os três jeitos de escrever o nível, e erros (id inexistente, nível inválido).
- `prio` no cursor em Tarefas, no Início e em Ler nota; fora de tarefa dá erro.
- Ordem: alta antes de normal antes de baixa, concluídas no fim; o cursor acompanha a tarefa que mudou de lugar.
- Linha com `!` e linha cinza para baixa.
- Persistência: a prioridade sobrevive a salvar e carregar.
