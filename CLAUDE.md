# task-manager-eink

Assistente pessoal (tarefas, notas e eventos/aniversários) num e-paper **LilyGo T5-4.7 S3**. Firmware em C++/Arduino com PlatformIO. O desenvolvimento segue **SDD (spec-driven development)**: escreva ou atualize a especificação antes do código.

## Hardware (confirmado)

- **Placa:** LilyGo T5-4.7 **S3** (ESP32-S3, 16MB de flash, 8MB de PSRAM OPI). No Windows aparece como "Dispositivo Serial USB" (VID 303A, USB nativo).
- **Tela:** ED047TC1, 4,7", 960×540 físico, 16 tons de cinza. **Sem touch.**
- **Relógio:** RTC PCF8563 no I2C, endereço 0x51, pinos **SDA 18 / SCL 17**.
- **Botões:** RST, STR_IO0 e SENSOR_VN, nomes como estão impressos na placa.
- **Planejado:** um teclado estilo BlackBerry como entrada de texto (provavelmente I2C, tipo BBQ10, dividindo o barramento com o RTC).

## Restrições que não são óbvias (leia antes de mexer)

1. **Não use o botão STR_IO0 (GPIO0) como entrada.** Na S3 ele é a linha `CFG_STR` da tela (veja `ed047tc1.h` da biblioteca). Configurá-lo como entrada quebra a tela.
2. **O único botão de usuário é o GPIO21** (`BUTTON_1` em `utilities.h` da biblioteca). Ainda falta confirmar na placa real que ele é o botão "SENSOR_VN". O log Serial `[BTN] ...` ajuda a verificar.
3. **A biblioteca LilyGo-EPD47 não gira a imagem.** Todas as primitivas (`writeln`, `epd_draw_*`) assumem um buffer 960×540. A tela vertical (540×960) é feita em `Ui.h`:
   - desenha em duas faixas num buffer auxiliar `strip` (as primitivas recortam o que sai da área);
   - gira cada faixa pixel a pixel para `fb`.

   São dois buffers de ~260 KB **na PSRAM** (`ps_calloc`). O sentido da rotação é escolhido por `PORTRAIT_ROTATION` (90 ou 270) e ainda não foi validado na placa.
4. **O toolchain usa C++11** (xtensa gcc 8.4, padrão gnu++11). Ficam de fora: `auto` em parâmetro de lambda, *structured bindings*, `std::make_unique` e outros recursos de C++14/17.
5. **Toda atualização da tela é completa:** `epd_clear()` seguido de `epd_draw_grayscale_image(epd_full_screen())`. A tela pisca por 1 a 2 segundos, e o `loop()` fica bloqueado nesse tempo, então cliques são perdidos. Atualização parcial ainda não foi implementada.
6. **Fontes:** só a `FiraSans` (advance_y 50) e a `Roboto` grande têm acentos (Latin-1, texto em UTF-8). `Roboto12/18/32` são só ASCII. A UI usa FiraSans em tudo, então existe um único tamanho de fonte.
7. **Datas:** `SimpleDate` usa o calendário real (`toTotalDays()` = dias desde 1970-01-01). Aniversários (`annual=true`) são guardados com ano 2000 e só usam mês e dia; 29/02 cai em 28/02 nos anos não bissextos (`EventManager::nextOccurrence`).
8. **Sem rede.** O RTC é acertado com `__DATE__`/`__TIME__` da compilação se o ano lido for menor que 2025. Também dá para acertar a data com `set-now`.
9. **A LilyGo-EPD47 está fixada num commit** do branch `esp32s3` (o padrão do repositório dela, não o `master`). Para atualizar, troque o hash em `platformio.ini` e teste na placa.
10. **Lógica de negócio sem Arduino:** `*Manager.h`, `Event.h`, `IStorage.h`, `InputService.h` e `Log.h` não podem incluir `Arduino.h` direto (use `LOGF`), senão param de compilar no env `desktop`.

## Build e gravação

```sh
pio run                      # compila (env lilygo-t5-epaper)
pio run -t upload            # grava
pio device monitor           # Serial: comandos + logs (115200, echo, envia ao apertar Enter)
pio run -e desktop           # compila o simulador desktop (desktop/simulador.cpp)
pio test -e desktop          # testes da lógica no PC (test/test_core)
python tools/controle_pc.py  # modo híbrido: o PC faz o papel do teclado e da roda (feche o monitor antes)
```

Se a gravação não conectar: segure STR_IO0, aperte e solte RST, solte STR_IO0 e grave de novo. Depois aperte RST.

## Estrutura

Os headers são *header-only* e só são incluídos por `main.cpp`. As fontes da biblioteca definem arrays globais, então `Ui.h` não pode ser incluído em mais de um `.cpp`.

| Arquivo | Papel |
|---|---|
| `src/main.cpp` | Liga as partes: setup, botão (Button2), entrada do Serial (`handleInput`), redesenho com atraso, verificação da virada do dia a cada 60s |
| `include/Ui.h` | Páginas, navegação (página + cursor por página), rotação para retrato, quebra de texto e "..." respeitando UTF-8 |
| `include/SerialCommands.h` | Interpretador de comandos. `feed(char)` aceita entrada de qualquer fonte, incluindo o futuro teclado. `execute(linha)` |
| `include/Clock.h` | RTC PCF8563 (SensorLib). `today()`, `setToday()`, com data de reserva em memória se o RTC não responder |
| `include/*Manager.h` | CRUD em memória (`std::vector`) e persistência em JSON (ArduinoJson 7) via `IStorage&` recebido no construtor |
| `include/IStorage.h` | Interface de arquivos + `MemoryStorage` (testes) |
| `include/StorageService.h` | `LittleFsStorage`: LittleFS na partição `spiffs` (~3,4MB, `default_16MB.csv`) |
| `include/FileStorage.h` | Arquivos no PC (`sim_*.json`), usado pelo simulador |
| `include/InputService.h` | `InputEvent` e `AnsiInputParser` (setas/Enter/Esc/texto vindos do Serial) |
| `include/Log.h` | `LOGF`: `Serial.printf` na placa, `printf` no PC |
| `include/Task.h`, `Note.h`, `Event.h` | Entidades. `Event.h` contém `SimpleDate` |
| `desktop/simulador.cpp` | Simulador de terminal com os gerenciadores reais |
| `test/test_core/` | Testes Unity (calendário, eventos, gerenciadores, parser de entrada) |
| `tools/controle_pc.py` | Modo híbrido: manda setas, Enter, Esc e texto do PC para a placa |
| `docs/specs/` | Specs (SDD). Escreva/atualize antes do código |
| `boards/T5-ePaper-S3.json` | Definição da placa, copiada da biblioteca |

### Persistência

Arquivos `/tasks.json`, `/notes.json` e `/events.json`, cada um com um array JSON. Cada alteração regrava o arquivo inteiro. O `nextId` é recalculado como maior id + 1 ao carregar, e `clear()` volta a numeração para 1.

- Task: `{id, title, completed, priority}`. `priority` é 0, 1 ou 2 e ainda não é usado na UI.
- Note: `{id, title, content}`
- Event: `{id, title, year, month, day, annual}`

## Comportamento atual (base para as specs)

### Tela (retrato 540×960)

- **Cabeçalho**, em todas as páginas: `Qua 08/12/2026` à esquerda e `<Página>  n/4` à direita, com uma linha preta embaixo (y=80).
- **Página 1, Resumo:** tarefas, notas e eventos empilhados, até 4 itens por seção. As tarefas pendentes vêm antes das concluídas. Só aparecem eventos futuros.
- **Página 2, Tarefas:** `#id [x] título`, até 16 linhas com rolagem e cursor ▶.
- **Página 3, Notas:** até 6 títulos em cima. Embaixo, o título e o conteúdo da nota selecionada, com quebra de linha.
- **Página 4, Eventos:** duas linhas por evento. A primeira tem `#id título`, com os dias restantes à direita (`hoje`, `amanhã`, `N d`, `passou`). A segunda tem a data `dd/mm/aaaa`, mais "· aniversário" quando for o caso. Os próximos eventos vêm primeiro, depois os que já passaram.

### Botão GPIO21 (Button2)

| Gesto | Ação |
|---|---|
| Clique | Próximo item (volta ao início no fim da lista) |
| Duplo clique | Próxima página |
| Segurar ≥700ms | Na página Tarefas, marca/desmarca a tarefa selecionada |

Navegação redesenha na hora. Mudanças de dados via comando redesenham 1s depois do último comando, para juntar vários em um só refresh. A tela também redesenha quando o dia muda.

### Entrada pelo Serial (modo híbrido)

Os bytes do Serial passam pelo `AnsiInputParser`: setas ↑/↓ = item anterior/próximo, ←/→ = página anterior/próxima, Esc = apaga a linha, Enter com a linha vazia = mesma ação de segurar o botão, Enter com texto = executa o comando. Detalhes em `docs/specs/00-fundacao.md`.

### Comandos (Serial, ou `SerialCommands::feed`)

```
help | ajuda
listar | list
add-task <titulo>        toggle-task <id>        del-task <id>
add-note <titulo> | <texto>                      del-note <id>
add-event <titulo> | AAAA-MM-DD                  del-event <id>
add-bday <titulo> | MM-DD                        (repete todo ano)
set-now AAAA-MM-DD                               (troca só a data do RTC)
clear-tasks | clear-notes | clear-events | clear-all   -> pede "sim" no comando seguinte
next | prev | page [1-4] | ok | refresh          (mesma navegação do botão)
```

As respostas começam com `[OK]` ou `[ERRO]`. Hoje a saída vai sempre para o `Serial`, mesmo quando a entrada vem do `feed()`.

## Pendências e ideias conhecidas

- Validar na placa: o botão no GPIO21 e o sentido de `PORTRAIT_ROTATION`.
- Teclado BlackBerry: ler as teclas no `loop()` e passar para `commands.feed()`. Também falta um jeito de mostrar a linha sendo digitada e as respostas na tela, já que hoje elas só saem no Serial.
- Atualização parcial da tela, para piscar menos e não bloquear o botão.
- Editar itens (hoje só existe criar e apagar; `NoteManager::updateNote` existe mas não tem comando).
- Prioridade de tarefas na UI.
