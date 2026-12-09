# Spec 07: Tarefa com o texto inteiro, cursor por item e limpeza da parcial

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

## 3. Redesenho só do cursor (testado e retirado) e limpeza da parcial

**Resultado na placa (`saida.txt`, 2026-12-09):** mandar só a coluna do cursor levou **~1,37 s**, mais que a parcial normal (~1,22 s). Pular as linhas físicas fora da área não é rápido o bastante nessa biblioteca, e o contador do cabeçalho precisava de uma segunda área. Além disso, as áreas pequenas com limpeza curta deixaram pontos (fantasmas) no cabeçalho e no meio da tela. O redesenho só do cursor foi **retirado**; a parcial volta a ser uma faixa só, da primeira à última linha mudada.

**Fantasmas no rodapé:** com 2 ciclos de limpeza, a linha do rodapé, redesenhada a cada tecla, acumula restos do texto digitado (o `_` do cursor e letras), que ficam visíveis em volta da resposta `[OK] ...`. Nova regra:

- **2 ciclos** (`FAST_CLEAR_CYCLES`, ~1,2 s) só quando **a única mudança desde o último desenho foi digitação** (`Change::TYPING`).
- **4 ciclos** (`PARTIAL_CLEAR_CYCLES`, ~1,8 s) em qualquer outra parcial: comando executado, navegação, relógio. Isso limpa o rodapé quando a resposta aparece.
- **Depois de digitar, a próxima atualização que não é digitação é completa** (resposta do comando, ou Esc seguido de navegação). Na placa, mesmo 4 ciclos não apagaram os restos da digitação no rodapé (foto de 2026-12-09), e a completa custa quase o mesmo (~1,9 s contra ~1,8 s), só que pisca. Digitar continua com a parcial curta, então durante a digitação ainda pode aparecer sujeira, que some quando o comando roda.
- A completa continua igual. O log mostra os ciclos: `[EPD] Parcial: ..., N ciclos, ... ms`.

## 4. Testes (PC)

- Tarefa longa em 3+ linhas com o contexto na última; contexto que não cabe vai para uma linha própria; limite de 15 linhas.
- Rolagem mostra a tarefa inteira.
- Ler nota: ↓ pula as linhas do mesmo item.
