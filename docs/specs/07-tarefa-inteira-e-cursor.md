# Spec 07: Tarefa com o texto inteiro, cursor por item e redesenho só do cursor

## 1. Texto inteiro da tarefa, contexto no fim

Substitui o limite de 2 linhas (spec 01) e a posição do contexto (spec 06) **nas listas** (Tarefas e `{{tasks:...}}`/checklists nas notas):

```
#4 [  ] Revisar o relatório do projeto
        até sexta e mandar para o
        orientador                @trab @pc
#5 [  ] Comprar pão                  @casa
```

- O título (sem os `@contextos`) aparece inteiro, em quantas linhas precisar. A primeira linha começa depois do prefixo (`#4 [  ] `) e as seguintes usam a largura toda.
- Os contextos ficam em cinza, alinhados à direita **na última linha** da tarefa, se couberem ao lado do texto. Se não couberem, ganham uma linha só para eles.
- Limite de segurança: uma tarefa ocupa no máximo 15 linhas (a tela inteira); se passar disso, a última termina em "...".
- No Início a tarefa continua com 1 linha (cortada com "...") e o contexto à direita, porque o espaço é contado.
- Itens de checklist nas notas também aparecem inteiros.

## 2. Cursor por item

- Em Tarefas o cursor já anda de tarefa em tarefa; com tarefas de várias linhas, a rolagem garante que a tarefa inteira fique visível quando ela cabe na tela.
- Em Ler nota (nota com itens marcáveis, spec 05), ↑/↓ passam a andar **por item**: uma tarefa ou um item de checklist de várias linhas é uma parada só, e cada linha de texto comum é uma parada. O ▶ fica na primeira linha do item. Enter marca o item.

## 3. Redesenho só do cursor

Medido na placa: a atualização parcial leva ~1,2 s (com 2 ciclos de limpeza) e não depende da altura da faixa, porque em retrato toda faixa ocupa as 540 linhas físicas. Mas a biblioteca **pula rápido** as linhas físicas fora da área (`skip_row`). A coluna do cursor ▶ tem ~24 px de largura em retrato, que são só ~24 linhas físicas.

- Quando as linhas mudadas diferem **só no cursor** (mesmo texto, mesmo estilo), a atualização é "só do cursor": redesenha essas linhas no framebuffer como sempre, mas manda para a tela só o retângulo da coluna do cursor, da primeira à última linha mudada. O texto não pisca.
- Esperado: bem mais rápido que a parcial normal (a medir; o log mostra `[EPD] Cursor: ... ms`).
- O contador `2 de 5` à direita da linha 2 do cabeçalho muda junto com o cursor. Ele também vai só no pedaço que muda: o canto direito da linha 2, da largura do maior texto entre o antigo e o novo (são duas áreas pequenas, uma depois da outra).
- Não conta para a completa periódica (a cada 20 parciais), porque mexe numa área pequena.
- Se a lista rolar, o texto muda e vale a parcial normal.

## 4. Testes (PC)

- Tarefa longa em 3+ linhas com o contexto na última; contexto que não cabe vai para uma linha própria; limite de 15 linhas.
- Rolagem mostra a tarefa inteira.
- Ler nota: ↓ pula as linhas do mesmo item.
- `RefreshPolicy`: só o cursor mudou → `cursorOnly`; texto mudou → parcial normal; `cursorOnly` não conta para a completa periódica.
