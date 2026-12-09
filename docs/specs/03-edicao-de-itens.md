# Spec 03: Edição de itens

> A spec 02 fica reservada para os drivers do teclado e da roda, que serão escritos quando as peças chegarem.

## Objetivo

Hoje só dá para criar e apagar tarefas, notas e eventos. Esta spec define como alterar um item que já existe, sem perder o id, o estado (feita/não feita) nem a posição na lista.

## 1. Comandos por id

| Comando | O que faz |
|---|---|
| `edit-task <id> <novo título>` | Troca o título. A marcação (feita/não feita) e a prioridade ficam como estão. |
| `edit-note <id> <título>` | Troca só o título. |
| `edit-note <id> <título> \| <texto>` | Troca título e texto. Título vazio mantém o título; texto vazio **apaga** o texto (por exemplo, `edit-note 3 \| texto novo` troca só o texto). |
| `edit-event <id> <título>` | Troca só o título. |
| `edit-event <id> <título> \| <data>` | Troca título e data. Título vazio mantém o título; data vazia mantém a data. A data aceita os atalhos da spec 08 (`sex`, `+3d`, `15/03`...); aniversário guarda só mês e dia. Um evento não vira aniversário (nem o contrário): para isso, apague e crie de novo. |

Respostas:

- `[OK] Tarefa #3 editada.`, `[OK] Nota #3 editada.`, `[OK] Evento #3 editado.`
- `[ERRO] Use: edit-task <id> <titulo>` (e equivalentes) quando faltar algo ou a data for inválida;
- `[ERRO] Data invalida. Veja help.` quando a data não é reconhecida (spec 08; antes, aniversário recusava data com ano);
- `[ERRO] Tarefa nao encontrada.` (e equivalentes) quando o id não existe;
- `[ERRO] Nada para mudar.` quando título e data/texto vêm vazios no mesmo comando (`edit-event 3 |`).

Os ids aparecem na tela (`#3`) e no `listar`.

## 2. Edição do item do cursor: `edit`

Com o teclado na mão, digitar o id é chato. Então:

- **`edit` sozinho** (Enter): põe na linha de comando o texto atual do item, já com o prefixo, para corrigir com o Backspace e confirmar com Enter:
  - tarefa: `edit <título>`
  - nota: `edit <título> | <texto>`
  - evento: `edit <título> | DD/MM/AAAA`; aniversário: `edit <título> | DD/MM` (spec 08; antes era `AAAA-MM-DD`/`MM-DD`)
- **`edit <texto>`**: aplica ao item sob o cursor, com as mesmas regras de `edit-task`, `edit-note` e `edit-event`. Por baixo, vira `edit-task <id> <texto>` (ou `edit-note`/`edit-event`) e passa pelo `CommandProcessor`.

O item é o que está sob o cursor em Tarefas, Eventos ou Notas, ou a nota aberta em Ler nota. Em outra tela, ou com o cursor numa linha de filtro, responde `[ERRO] Nenhum item no cursor.`

O texto pré-preenchido pode passar do limite da linha (300 bytes); nesse caso dá para apagar, mas não para digitar mais até ficar abaixo do limite. O rodapé mostra o fim da linha, como na digitação normal.

Depois de editar, o cursor fica no mesmo item (pelo id), mesmo que a lista mude de ordem (eventos são ordenados pela data).

## 3. Gerenciadores

- `TaskManager::renameTask(id, title)` → `bool`
- `NoteManager::updateNote(id, title, content)` (já existe)
- `EventManager::updateEvent(id, title, date)` → `bool`; mantém `annual`

Todos regravam o arquivo JSON, como as outras alterações.

## 4. Ajuda

Novas entradas em `HelpText.h`: `edit-task`, `edit-note`, `edit-event` nas seções delas, e `edit` / `edit <texto>` numa seção "Editar".

## 5. Testes (PC)

- Gerenciadores: renomear tarefa mantém `completed`; `updateEvent` mantém `annual`; id inexistente devolve `false`; os dados sobrevivem a um recarregamento.
- `CommandProcessor`: cada forma da tabela da seção 1, incluindo título vazio, texto vazio, data inválida e id inexistente.
- `ScreenManager`: `edit` sozinho pré-preenche a linha de cada tipo; `edit <texto>` edita o item do cursor e da nota aberta; erro na tela Início.

## Fora do escopo

- Editar a prioridade da tarefa (a prioridade ainda não aparece na UI).
- Editor de texto com cursor no meio da linha (fica para a Fase 2, com o teclado físico).
