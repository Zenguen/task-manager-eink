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
5. **Atualização parcial por linha:** o `Renderer` (`Ui.h`) compara a `Screen` nova com a anterior e redesenha só da primeira à última linha que mudou, **numa faixa só** (`epd_clear_area_cycles` + `epd_draw_grayscale_image`). Em retrato toda faixa cobre as 540 linhas físicas, então o tempo não depende da altura nem da largura (medido: ~1,2 s com 2 ciclos de limpeza, ~1,8 s com 4; a completa ~1,9 s; mandar só a coluna do cursor deu 1,37 s, então não vale). A vantagem da parcial é não piscar. **2 ciclos deixam fantasmas que se acumulam**: só são usados quando a única mudança foi digitação (`FAST_CLEAR_CYCLES`); o resto usa 4 (`PARTIAL_CLEAR_CYCLES`), e a primeira mudança depois de digitar é completa (`main.cpp`, `typedSinceFull`), porque nem 4 ciclos limpam o rodapé; spec 07. A completa (`epd_clear()` + tela inteira, piscando) acontece ao trocar de estado, com mais de 8 linhas mudadas, a cada 20 parciais e no `refresh`. As linhas têm coordenadas pares (`Screen::rowTop`), porque a área física precisa de largura par. Tempos de cada atualização saem no Serial como `[EPD] ...`.
6. **Fontes:** só a `FiraSans` (advance_y 50) e a `Roboto` grande têm acentos (Latin-1, texto em UTF-8). `Roboto12/18/32` são só ASCII. A UI usa FiraSans em tudo, então existe um único tamanho de fonte.
7. **Datas:** `SimpleDate` usa o calendário real (`toTotalDays()` = dias desde 1970-01-01). Aniversários (`annual=true`) são guardados com ano 2000 e só usam mês e dia; 29/02 cai em 28/02 nos anos não bissextos (`EventManager::nextOccurrence`).
8. **Sem rede.** O RTC é acertado com `__DATE__`/`__TIME__` da compilação se o ano lido for menor que 2025. Também dá para acertar a data com `set-now`.
9. **A LilyGo-EPD47 está fixada num commit** do branch `esp32s3` (o padrão do repositório dela, não o `master`). Para atualizar, troque o hash em `platformio.ini` e teste na placa.
10. **Lógica de negócio sem Arduino:** `*Manager.h`, `Event.h`, `IStorage.h`, `NoteView.h`, `TaskView.h`, `InputService.h`, `Screen.h`, `ScreenManager.h`, `CommandProcessor.h`, `DateParser.h`, `Search.h`, `HelpText.h`, `TextLayout.h` e `Log.h` não podem incluir `Arduino.h` direto (use `LOGF`), senão param de compilar no env `desktop`.

## Build e gravação

```sh
pio run                      # compila (env lilygo-t5-epaper)
pio run -t upload            # grava
pio device monitor           # Serial: comandos + logs (115200, echo, envia ao apertar Enter)
pio run -e desktop           # compila o simulador desktop (desktop/simulador.cpp)
pio test -e desktop          # testes da lógica no PC (test/test_core)
python tools/controle_pc.py  # modo híbrido: o PC faz o papel do teclado e da roda (feche o monitor antes)
python tools/controle_pc.py --log saida.txt   # idem, gravando a saída da placa ([EPD], [BAT]) num arquivo
python tools/gerar_pdf_comandos.py include/HelpText.h comandos.pdf   # PDF de consulta com os comandos (reportlab)
```

Se a gravação não conectar: segure STR_IO0, aperte e solte RST, solte STR_IO0 e grave de novo. Depois aperte RST.

## Estrutura

Os headers são *header-only* e só são incluídos por `main.cpp`. As fontes da biblioteca definem arrays globais, então `Ui.h` não pode ser incluído em mais de um `.cpp`.

| Arquivo | Papel |
|---|---|
| `src/main.cpp` | Liga as partes: setup, botão (Button2), entrada do Serial, atrasos de redesenho, relógio (1 s) e bateria (5 min) |
| `include/ScreenManager.h` | Máquina de estados (Início, Tarefas, Eventos, Notas, Ler nota, Ajuda, Busca), cursores, filtros, linha de comando. Monta a `Screen`. C++ puro |
| `include/Screen.h` | `Screen` (18 linhas de texto), `diffRows`, `RefreshPolicy`, `rowSpan`. C++ puro |
| `include/NoteView.h` | Composição da nota em Ler nota: checklists voláteis, `{{evento:N}}`, `{{tasks:...}}`. C++ puro |
| `include/TaskView.h` | Linhas de uma tarefa: título sem `@contexto` à esquerda, contextos em cinza à direita. C++ puro |
| `include/TextLayout.h` | `TextMeasurer`, corte com "..." e quebra de linha respeitando UTF-8. C++ puro |
| `include/HelpText.h` | Conteúdo da ajuda (tela e Serial) num lugar só. Comando novo? Acrescente aqui |
| `include/CommandProcessor.h` | Comandos de dados (add/del/toggle/set-now/clear). Resposta vai para o rodapé e para o Serial. C++ puro |
| `include/Search.h` | Busca: palavras sem acento, `matches` exato ou com 1 erro (spec 10). C++ puro |
| `include/DateParser.h` | Atalhos de data (`hoje`, `sex`, `+3d`, `15/03`...) resolvidos a partir de hoje (spec 08). C++ puro |
| `include/Ui.h` | `Renderer`: desenha a `Screen` girada para retrato, completa ou parcial. `FontMeasurer` (FiraSans) |
| `include/Battery.h` | Bateria pelo ADC (GPIO14), como no exemplo da LilyGo. Ainda não validado |
| `include/Clock.h` | RTC PCF8563 (SensorLib). `today()`, `now()` (com hora), `setToday()`, com data de reserva em memória se o RTC não responder |
| `include/*Manager.h` | CRUD em memória (`std::vector`) e persistência em JSON (ArduinoJson 7) via `IStorage&` recebido no construtor |
| `include/IStorage.h` | Interface de arquivos + `MemoryStorage` (testes) |
| `include/StorageService.h` | `LittleFsStorage`: LittleFS na partição `spiffs` (~3,4MB, `default_16MB.csv`) |
| `include/FileStorage.h` | Arquivos no PC (`sim_*.json`), usado pelo simulador |
| `include/InputService.h` | `InputEvent` e `AnsiInputParser` (setas/Enter/Esc/texto vindos do Serial) |
| `include/Log.h` | `LOGF`: `Serial.printf` na placa, `printf` no PC |
| `include/Task.h`, `Note.h`, `Event.h` | Entidades. `Event.h` contém `SimpleDate` |
| `desktop/simulador.cpp` | Simulador de terminal com os gerenciadores reais |
| `test/test_core/` | Testes Unity (calendário, eventos, gerenciadores, parser de entrada) |
| `test/test_screens/` | Testes Unity das telas, da atualização parcial e dos comandos |
| `tools/controle_pc.py` | Modo híbrido: manda setas, Enter, Esc e texto do PC para a placa |
| `tools/gerar_pdf_comandos.py` | Gera o PDF de consulta a partir de `HelpText.h`. Comando novo? Gere de novo |
| `docs/specs/` | Specs (SDD). Escreva/atualize antes do código |
| `boards/T5-ePaper-S3.json` | Definição da placa, copiada da biblioteca |

### Persistência

Arquivos `/tasks.json`, `/notes.json` e `/events.json`, cada um com um array JSON. Cada alteração regrava o arquivo inteiro. O `nextId` é recalculado como maior id + 1 ao carregar, e `clear()` volta a numeração para 1.

- Task: `{id, title, completed, priority}`. `priority`: 0 baixa, 1 normal (padrão), 2 alta (spec 09).
- Note: `{id, title, content}`
- Event: `{id, title, year, month, day, annual}`

## Comportamento atual (base para as specs)

Telas, navegação, layout e atualização da tela: `docs/specs/01-telas-e-entrada.md`. Entrada pelo Serial (modo híbrido): `docs/specs/00-fundacao.md`. Edição de itens: `docs/specs/03-edicao-de-itens.md` (a 02 fica para os drivers do teclado e da roda). Início como resumo do dia (Hoje, Próximos, Tarefas, Notas; marcar tarefa e abrir evento direto dali): `docs/specs/04-inicio-resumo-do-dia.md`. Contexto `@tag` mostrado à direita do título e `nota` a partir de evento: `docs/specs/06-contexto-e-nota-de-evento.md`. Tarefa com o texto inteiro (contexto na última linha), cursor por item nas notas e ciclos de limpeza da parcial: `docs/specs/07-tarefa-inteira-e-cursor.md`. Shortcodes e checklists nas notas (`- [ ] item` numa linha só, `{{evento:N}}`, `{{tasks:3,5}}` / `{{tasks:@casa}}`; o texto salvo nunca muda): `docs/specs/05-shortcodes-e-checklists.md`. Atalhos de data em eventos e aniversários: `docs/specs/08-atalhos-de-data.md`. Prioridade de tarefas (`!` alta, cinza baixa, pendentes ordenadas por prioridade): `docs/specs/09-prioridade-de-tarefas.md`. Busca (`busca <texto>` ou `/<texto>`, sem acento, todas as palavras, parecidos com 1 erro): `docs/specs/10-busca.md`.

Resumo da entrada:

| Entrada | Ação |
|---|---|
| ↑ / ↓ (ou `prev` / `next`) | Item anterior / próximo (não dá a volta) |
| ← / → | Seção anterior / próxima: Início → Tarefas → Eventos → Notas |
| Enter com a linha vazia (ou `ok`) | Selecionar: abre a seção, marca a tarefa, troca o filtro, abre a nota; no Início, abre o evento em Eventos |
| Esc (ou `voltar`) | Apaga a linha digitada; se vazia, volta |
| Texto + Enter | Executa o comando; a resposta aparece no rodapé |
| Botão GPIO21: clique / duplo / segurar | Próximo item (dá a volta) / próxima seção / selecionar |

Redesenho: navegação na hora, digitação 300 ms depois da última tecla, mudança de dados por comando 1 s depois. O relógio atualiza a linha 1 do cabeçalho a cada minuto.

### Comandos

```
help | ajuda | listar | list
add-task <titulo> [!|!!|!!!]  toggle-task <id>        del-task <id>
prio-task <id> alta|normal|baixa                 prio <nivel>  (tarefa do cursor)
add-note <titulo> | <texto>                      del-note <id>
add-event <titulo> | <data>                      del-event <id>
add-bday <titulo> | <data>                       (repete todo ano; guarda dia e mes)
edit-task <id> <titulo>                          edit-note <id> <titulo> | <texto>
edit-event <id> <titulo> | <data>                (vazio mantém)
<data>: hoje | amanha | depois | seg..dom | +3 +2s +1m +1a | 15/03 | 15/03/2027 | 2027-03-15 | 03-15
edit [texto]                                     item do cursor; sem texto, põe o atual na linha
nota [texto]                                     evento do cursor: cria nota com {{evento:N}} e abre
set-now AAAA-MM-DD                               (troca só a data do RTC)
clear-tasks | clear-notes | clear-events | clear-all   -> pede "sim" no comando seguinte
busca <texto> | /<texto>                         tela Busca: Enter marca/abre, Esc volta
next | prev | ok | voltar | page [1-4] | abrir <id> | refresh | teste-tela
filtro todos|eventos|aniversarios                contexto <@tag|todos>
```

Contexto de tarefa = palavra do título começando com `@`. As respostas começam com `[OK]` ou `[ERRO]`, aparecem no rodapé e saem no Serial; `help` abre a tela de ajuda e também imprime no Serial; `listar` só sai no Serial.

## Pendências e ideias conhecidas

- Validar na placa: o botão no GPIO21 e o sentido de `PORTRAIT_ROTATION`.
- Teclado BlackBerry e roda (spec 02): gerar `InputEvent` e passar para `ScreenManager::handle`.
- Validar na placa: fantasmas com a regra 2 ciclos só na digitação / 4 no resto; leitura da bateria (o log mostrou 4,25 V).
