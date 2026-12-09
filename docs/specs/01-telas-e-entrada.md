# Spec 01: Telas, entrada única e atualização parcial

Roadmap: **Fase 1** do plano (itens 1, 2, 4, 5 e 6). Os drivers do teclado e da roda ficam para a spec 02, quando o hardware chegar; até lá, tudo é testado com `tools/controle_pc.py` (spec 00).

## Objetivo

1. Trocar as 4 páginas fixas por uma **máquina de estados** (`ScreenManager`) que só recebe `InputEvent`, roda no PC e tem testes.
2. **Cabeçalho em duas linhas**, com a data e o nome do módulo inteiros.
3. **Linha de comando na tela**: o que se digita e a resposta `[OK]`/`[ERRO]` aparecem no rodapé.
4. **Atualização parcial**: só as linhas que mudaram são redesenhadas.
5. Filtros de eventos, `@contexto` nas tarefas, relógio e bateria.

## 1. Arquitetura

```
InputEvent ──> ScreenManager ──> Screen (texto de cada linha) ──> Renderer (Ui.h) ──> e-ink
  (Serial,        (C++ puro,        (C++ puro, comparável)          (Arduino: fontes,
   botão,          testado no PC)                                    rotação, parcial)
   teclado...)
```

- `ScreenManager` (`include/ScreenManager.h`, C++ puro): guarda o estado, os cursores e os filtros. `handle(InputEvent)` muda o estado. `build(agora)` devolve uma `Screen`.
- `Screen`: 2 linhas de cabeçalho + 15 linhas de conteúdo + 1 linha de rodapé. Cada `Row` tem `left`, `right` (texto alinhado à direita), `selected` (cursor ▶) e `style` (`NORMAL`, `TITLE`, `MUTED`, `RULE`).
- Quebra de linha e "..." dependem da largura do texto na fonte. O `ScreenManager` recebe um `TextMeasurer` (interface com `width(texto)`): na placa usa a FiraSans; nos testes, uma largura fixa por caractere.
- `CommandProcessor` (`include/CommandProcessor.h`, C++ puro): a interpretação dos comandos sai do `SerialCommands` e passa a escrever a resposta numa função de saída. O `SerialCommands` vira só a ponte com o `Serial`, e o simulador do PC passa a usar o mesmo `CommandProcessor` (sem comandos duplicados).
- Os comandos de navegação (`next`, `prev`, `page`, `ok`) passam a gerar `InputEvent` para o `ScreenManager`.

## 2. Layout (retrato 540×960)

Linhas de 50 px (altura da FiraSans). Todas as coordenadas são pares, porque a área parcial na tela física precisa de largura par.

| Faixa | y (px) | Conteúdo |
|---|---|---|
| Cabeçalho, linha 1 | 0–50 | Data por extenso à esquerda; hora e bateria à direita |
| Cabeçalho, linha 2 | 50–100 | Nome do módulo à esquerda; posição/contagem à direita |
| Régua | 100–110 | Linha preta de 3 px |
| Conteúdo | 110–860 | 15 linhas (`row 0` a `row 14`) |
| Régua | 860–870 | Linha cinza |
| Rodapé | 870–920 | Linha de comando ou última resposta |
| Margem | 920–960 | Vazia |

Exemplo da tela de Tarefas:

```
Terça, 08/12/2026              18:34  87%
Tarefas                         2 de 5
──────────────────────────────────────────
  Contexto: todos
  #1 [ ] Comprar encoder @casa
▶ #2 [x] Soldar teclado @hardware
  #4 [ ] Ler datasheet @hardware
  ...
──────────────────────────────────────────
> add-task Testar refresh parcial_
```

### Cabeçalho

- **Linha 1:** dia da semana por extenso e data, `Terça, 08/12/2026`. À direita: `HH:MM` e a bateria em % (só se houver bateria; veja o item 6).
- **Linha 2:** nome do estado (`Início`, `Tarefas`, `Eventos`, `Notas` ou o título da nota aberta, com "..." se não couber). À direita: `n de N` do item selecionado, ou vazio se a lista estiver vazia.
- Nenhum dos dois textos é cortado para caber o outro. Se não couber, o texto da direita é que some.

### Rodapé

- Enquanto há texto digitado: `> texto_`. Se não couber, mostra o final da linha (`…o final do texto_`).
- Depois de Enter: a resposta do comando (`[OK] Tarefa #3 criada.`) até a próxima tecla.
- Esc apaga a linha e limpa o rodapé.

## 3. Estados e entrada

Estados: `HOME` (Início), `TASKS`, `EVENTS`, `NOTES`, `READ_NOTE` e `HELP` (item 8). O `ScreenManager` guarda um cursor e uma posição de rolagem por estado.

| Evento | HOME | TASKS | EVENTS | NOTES | READ_NOTE |
|---|---|---|---|---|---|
| `UP` / `DOWN` | Move entre as 3 seções | Move o cursor | Move o cursor | Move o cursor | Rola 1 linha |
| `SELECT` | Abre a seção | Linha de filtro: troca o contexto. Tarefa: marca/desmarca | Linha de filtro: troca o filtro | Abre a nota | — |
| `BACK` (linha vazia) | — | Volta ao Início | Volta ao Início | Volta ao Início | Volta para Notas |
| `LEFT` / `RIGHT` | Seção anterior/próxima: Início → Tarefas → Eventos → Notas → Início | idem | idem | idem | Nota anterior/próxima |
| `CHAR` | Vai para a linha de comando, em qualquer estado | | | | |

- Enter com a linha vazia continua sendo `SELECT` (spec 00). `BACK` com texto na linha só apaga a linha.
- O cursor não dá a volta no fim da lista (com a roda, dar a volta confunde). O botão GPIO21 mantém: clique = `DOWN`, duplo clique = `RIGHT`, segurar = `SELECT`. Como o clique não dá mais a volta, no último item ele volta ao primeiro **só** no botão (é o único jeito de subir com um botão).
- Mudanças de dados (comando, marcar tarefa) mantêm o cursor no mesmo item pelo `id`; se o item sumiu, o cursor fica na mesma posição, limitado ao tamanho da lista.

### HOME (Início)

> Substituída pela spec 04 (`docs/specs/04-inicio-resumo-do-dia.md`): o Início virou o resumo do dia. O texto abaixo fica como histórico.

Três seções, cada uma com um título selecionável e até 3 itens:

- **Tarefas (N pendentes):** as 3 primeiras pendentes.
- **Eventos (N próximos):** os 3 próximos, com `hoje`, `amanhã` ou `N d` à direita. Aniversário com "*" antes do título.
- **Notas (N):** os 3 primeiros títulos.

### TASKS

- `row 0` é o filtro: `Contexto: todos`, `Contexto: @casa`, ... `SELECT` passa para o próximo contexto, em ordem alfabética, e volta para `todos`.
- **Contexto** é qualquer palavra do título que começa com `@` (ex.: `Comprar encoder @casa`). Não muda o formato do `/tasks.json`. `Task::contexts()` extrai a lista.
- Na tela, o título aparece sem os `@contextos` e os contextos ficam em cinza à direita da primeira linha (spec 06).
- Tarefas: `#id [ ] título` ou `#id [x] título`, pendentes antes das concluídas, depois por id.
- Se `#id [ ] título` não couber numa linha, a tarefa ocupa **2 linhas**: a quebra é entre palavras e a segunda linha continua o texto. Se nem 2 linhas bastarem, a segunda termina em "...". O cursor ▶ fica na primeira linha, e a rolagem conta a altura real de cada tarefa. No Início, as tarefas continuam com 1 linha (o espaço é de 3 itens por seção).

### EVENTS

- `row 0` é o filtro: `Mostrar: todos`, `Mostrar: só eventos`, `Mostrar: só aniversários` (`ALL`, `EVENTS_ONLY`, `BIRTHDAYS_ONLY` da especificação).
- Cada evento ocupa 2 linhas, como hoje: `#id título` com os dias à direita, e `dd/mm/aaaa` (+ `· aniversário`). Ordem de `EventManager::sortedByProximity`.

### NOTES e READ_NOTE

- NOTES: uma linha por nota, `#id título`.
- READ_NOTE: o conteúdo inteiro, com quebra de linha, nas 15 linhas. `UP`/`DOWN` rolam. A posição (`linha 3 de 20`) vai à direita da linha 2 do cabeçalho.

## 4. Atualização da tela

O `Renderer` guarda a última `Screen` desenhada. A cada redesenho:

1. Compara a `Screen` nova com a anterior linha por linha (`diffRows`, C++ puro, testado no PC).
2. Decide entre completa e parcial (`RefreshPolicy`, C++ puro, testado no PC):
   - **Completa** se: é o primeiro desenho; mudou o estado; mais de 8 linhas mudaram; ou já houve 20 parciais desde a última completa (limpa os fantasmas).
   - **Parcial** nos outros casos.
3. Parcial: as linhas que mudaram viram **uma faixa só**, da primeira à última linha mudada (`rowSpan`). Nessa faixa:
   - desenha só essas linhas no buffer retrato (as do meio que não mudaram são redesenhadas iguais);
   - gira a faixa para o buffer físico;
   - copia o retângulo para um buffer e chama `epd_clear_area_cycles(área, PARTIAL_CLEAR_CYCLES, 50)` + `epd_draw_grayscale_image(área, buffer)`.
   - Em retrato, uma faixa horizontal de altura `h` vira, na tela física, uma faixa vertical de largura `h` e altura 540. Com `PORTRAIT_ROTATION` = 90 ou 270 muda só de que lado ela fica.
   - **Por que uma faixa só (medido na placa, `saida.txt`, 2026-12-08):** a tela é varrida linha física por linha física, e toda faixa retrato ocupa as 540 linhas físicas. Por isso o tempo não depende da altura da faixa: 1 linha leva ~1,80 s, 6 linhas ~1,85 s, e a completa ~1,93 s. Já 2 faixas levaram 3,6 s. Juntar tudo numa faixa só sempre custa o tempo de uma.
   - **Limpeza mais curta na parcial:** a limpeza da biblioteca (`epd_clear_area`) faz 4 ciclos e é a maior parte do tempo. A parcial usa `PARTIAL_CLEAR_CYCLES` = 2 (macro, dá para trocar no `platformio.ini`). Se aparecerem fantasmas, volte para 4. A completa continua com 4.
4. Redesenho com atraso, para juntar mudanças:
   - navegação (`UP`, `DOWN`, ...): na hora;
   - digitação no rodapé: 300 ms depois da última tecla;
   - mudança de dados por comando: 1 s depois (como hoje).
5. Relógio: uma atualização parcial da linha 1 do cabeçalho quando o minuto muda. Virada do dia: completa.

Memória: o buffer da faixa parcial tem 960 × 540 px / 2 = ~260 KB (cabe qualquer faixa), alocado na PSRAM uma vez, além dos dois buffers de ~260 KB que já existem.

A vantagem da parcial na S3 em retrato é não piscar a tela inteira, e não a velocidade.

## 5. Comandos novos

- `filtro todos|eventos|aniversarios` e `contexto <@tag|todos>`: o mesmo que `SELECT` na linha de filtro.
- `abrir <id>`: abre a nota em READ_NOTE.
- `voltar`: o mesmo que `BACK`.
- `page <1-4>` passa a usar a ordem Início, Tarefas, Eventos, Notas.
- `teste-tela`: diagnóstico de riscos. Mostra 5 s cada: (1) preto e (2) cinza médio direto no framebuffer físico, sem a rotação; (3) preto passando pela rotação do retrato. Risco em 1 e 2 = tela/placa (ou biblioteca); só em 3 = nosso código. Depois, atualização completa normal. Mensagens `[TESTE] ...` no Serial.

## 6. Relógio e bateria

- Hora do RTC (`Clock::now()` passa a devolver hora e minuto).
- Bateria: `analogRead(BATT_PIN)` (GPIO14) com `epd_poweron()` ligado, tensão = leitura / 4095 × 2 × 3,3 × vref. Mostra `%` entre 3,3 V (0%) e 4,2 V (100%), de forma linear. Fora de 3,0–4,3 V (sem bateria, só USB) não mostra nada. Lido a cada 5 minutos.
- Valores a confirmar na placa: o divisor de tensão e se a leitura sem bateria fica mesmo fora da faixa.

## 7. Testes no PC (`pio test -e desktop`)

- `ScreenManager`: navegação em cada estado, cursores que não dão a volta, `BACK`, filtros de contexto e de eventos, cursor preso pelo `id` depois de apagar/marcar.
- `Screen`: o cabeçalho tem data e módulo inteiros; o rodapé mostra a linha digitada e depois a resposta.
- `diffRows` e `RefreshPolicy`: quais linhas mudam ao mover o cursor (2 linhas), ao digitar (só o rodapé), ao trocar de estado (completa), e a completa depois de 20 parciais.
- `CommandProcessor`: todos os comandos de hoje + os novos, com as mesmas respostas.
- `Task::contexts()`.
- Ajuda: abre, rola até o fim, volta para o estado anterior, nada cortado, colunas do Serial alinhadas.

## 8. Ajuda

- `help` (ou `ajuda`) abre o estado `HELP` na tela e também imprime a ajuda no Serial.
- O conteúdo fica num lugar só, `include/HelpText.h`: seções (Teclas, Tarefas, Eventos e aniversários, Notas, Navegação, Sistema), cada uma com pares *comando → o que faz*.
- **Na tela:** título de cada seção como `TITLE`; o comando numa linha e, embaixo, o que ele faz em cinza e recuado. Nada é cortado com "...": textos longos quebram em mais linhas. `UP`/`DOWN` rolam uma linha, a linha 2 do cabeçalho mostra `Ajuda` e `linha N de M`, e o rodapé mostra `Esc fecha a ajuda.`. `BACK` volta para o estado de onde a ajuda foi aberta. `LEFT`/`RIGHT` não fazem nada.
- **No Serial:** a descrição começa na mesma coluna em todas as linhas (alinhamento por caractere, não por byte, por causa dos acentos).
- Ao ligar, o Serial mostra só `Digite help para ver as teclas e os comandos.`, em vez da ajuda inteira.

## Critérios de pronto

- [ ] `pio test -e desktop` passa com os testes acima.
- [ ] O simulador usa o `CommandProcessor` e o `ScreenManager` e mostra a `Screen` como texto no terminal.
- [ ] Na placa, com o controle pelo PC: mover o cursor pisca só 2 linhas; digitar atualiza só o rodapé; trocar de seção faz uma atualização completa. (Validação manual.)
- [ ] Na placa: medir quanto tempo leva uma atualização parcial de 1 linha e ajustar os números do item 4 se preciso.

## Fora do escopo

- Drivers do teclado e da roda (spec 02).
- Editor de notas (`EDIT_NOTE`, Fase 2).
- Atualização parcial em tons de cinza sem piscar (modos de waveform). Aqui a área parcial ainda pisca, só que pequena.
