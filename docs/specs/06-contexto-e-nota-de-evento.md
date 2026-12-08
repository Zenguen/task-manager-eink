# Spec 06: Contexto das tarefas à direita e nota a partir de um evento

## 1. Contexto à direita do título

Hoje o título aparece como foi digitado, com os `@contextos` no meio (por exemplo `@casa Comprar pão`). Isso atrapalha a leitura.

Nova apresentação, em todo lugar que mostra tarefa (Tarefas, Início e `{{tasks:...}}` nas notas):

```
#3 [  ] Comprar pão                  @casa
#4 [  ] Revisar o relatório do   @trab @pc
        projeto até sexta
```

- **Título limpo** (`Task::plainTitle()`): o título sem as palavras `@...`, com os espaços normalizados. Se o título só tem contextos, mostra o título original.
- **Contextos** à direita da primeira linha, em cinza, separados por espaço, na ordem em que aparecem. Ocupam no máximo metade da largura (o excesso é cortado com "...").
- A quebra em 2 linhas (spec 01) continua valendo: a primeira linha tem a largura que sobra depois dos contextos, e a segunda tem a largura toda.
- O texto salvo não muda: o `@contexto` continua no título (o filtro `contexto`, o `{{tasks:@casa}}` e o `edit` funcionam como antes; o `edit` mostra o título original, com os contextos).
- `Row` ganha `rightMuted`: o texto da direita em cinza numa linha normal. A atualização parcial compara esse campo também.

## 2. Nota a partir de um evento: `nota [texto]`

Com o cursor num evento (em Eventos ou no Início), `nota` cria uma nota já ligada ao evento, sem precisar saber o id:

- Título da nota = título do evento.
- Texto = `{{evento:N}}`, seguido do `texto` digitado, se houver (`nota levar calculadora` → `{{evento:3}} levar calculadora`).
- A nota é aberta em Ler nota, onde o shortcode aparece como `Prova (em 5 d)`.
- Resposta: `[OK] Nota #N criada.` Sem evento no cursor: `[ERRO] Nenhum evento no cursor.`

## 3. Testes (PC)

- `plainTitle`: contexto no começo, no meio, no fim, vários contextos, só contexto.
- Lista de Tarefas e Início: título limpo à esquerda e contextos à direita (`rightMuted`); quebra em 2 linhas com contextos.
- `{{tasks:...}}` na nota com o mesmo formato.
- `nota` em Eventos e no Início cria a nota certa e abre; fora de evento, erro.
