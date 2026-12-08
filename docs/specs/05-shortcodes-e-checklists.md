# Spec 05: Shortcodes e checklists nas notas

Fase 2 da especificação original (seção 3.3): a nota guarda texto puro, e a tela de leitura **compõe** o que mostra, consultando os outros gerenciadores. O texto salvo nunca muda por causa da composição.

## 1. Blocos da nota

O conteúdo é dividido em blocos, nesta ordem:

1. Em cada `\n` (quebra de linha real, que virá do editor e da sincronização).
2. Antes de cada marcador de checklist `- [ ] ` ou `- [x] ` que não esteja no começo. Assim dá para escrever uma checklist numa linha só, pelo comando: `add-note Compras | - [ ] leite - [ ] pão - [x] café`.
3. Antes e depois de cada `{{tasks:...}}`, que sempre ocupa linhas próprias.

| Bloco | Mostra | Enter (SELECT) |
|---|---|---|
| Texto | Texto com quebra de linha. `{{evento:N}}` no meio do texto vira `Título (hoje)`, `(amanhã)`, `(em N d)` ou `(passou)`. | — |
| `- [ ] item` / `- [x] item` | `[  ] item` / `[x] item`, até 2 linhas | Marca/desmarca **só na memória** (checklist volátil) |
| `{{tasks:3}}`, `{{tasks:3,5,8}}`, `{{tasks:@casa}}` | Uma tarefa real por bloco: `[  ] #3 título`, até 2 linhas. `@casa` traz todas as tarefas desse contexto, pendentes primeiro | Marca/desmarca a tarefa **de verdade** (grava no `/tasks.json`). Rodapé: `[OK] Tarefa #3 concluída.` ou `reaberta.` |

Aliases aceitos: `{{event:N}}`, `{{task:...}}`, `{{tarefas:...}}`. Shortcode com id que não existe: `(evento #9 não existe)` / `(tarefa #9 não existe)` em cinza. Contexto sem tarefas: `(nenhuma tarefa @casa)` em cinza. Shortcode mal escrito fica como texto.

## 2. Checklist volátil

- O estado inicial vem do texto (`- [x]` começa marcado).
- Marcar/desmarcar muda só a memória. Ao sair da nota e abrir de novo, volta ao que está no texto (bom para receitas e rotinas).
- Se o texto da nota mudar (por `edit`), o estado volátil é descartado.

## 3. Cursor em Ler nota

- Nota **sem** checklist nem `{{tasks}}`: como antes, sem cursor; ↑/↓ rolam uma linha.
- Nota **com** itens marcáveis: cursor ▶ por linha. ↑/↓ movem o cursor uma linha e a rolagem acompanha. Enter numa linha de item (inclusive na segunda linha dele) marca/desmarca. Em linha de texto, Enter não faz nada. O clique do botão vai para a próxima linha e volta ao topo no fim.
- O cabeçalho continua mostrando `linha N de M` (N = linha do cursor quando há cursor).
- ←/→ continuam indo para a nota vizinha; Esc volta para Notas.

## 4. Código

- `include/NoteView.h` (C++ puro): `NoteView::layout(content, measurer, tasks, events, hoje, estadoDaChecklist)` → linhas com o texto, o estilo e o que o Enter faz (`NONE`, `CHECK` com o índice do item, `TASK` com o id).
- `ScreenManager` guarda o estado volátil (índices invertidos em relação ao texto) e a cópia do texto da nota aberta, para descartar o estado quando o texto muda.

## 5. Testes (PC)

- Divisão em blocos (numa linha só e com `\n`), estado inicial `- [x]`.
- `{{evento:N}}` com hoje/amanhã/N d/passou e id inexistente.
- `{{tasks:N}}`, lista, `@contexto`, id inexistente; marcar grava a tarefa.
- Checklist volátil: marca, sai, volta e está desmarcada; muda o texto e o estado some.
- Nota sem itens continua rolando sem cursor.

## Fora do escopo

- Editor de nota com cursor (`STATE_EDIT_NOTE`): depende do teclado.
- Notas em imagem `.bin`.
