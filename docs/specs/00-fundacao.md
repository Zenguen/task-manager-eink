# Spec 00: Fundação e testes híbridos

Roadmap: **Fase 0** do plano de implementação. Não exige hardware novo.

## Objetivo

1. A lógica de negócio (gerenciadores e datas) compila e é testada no PC, sem Arduino nem LittleFS.
2. As datas usam o calendário real.
3. O build da placa não quebra sozinho quando a biblioteca da tela muda.
4. Dá para testar a tela real usando o PC no lugar do teclado e da roda que ainda não existem (**modo híbrido**).

## 1. Armazenamento desacoplado

- `include/IStorage.h` define a interface `IStorage`:
  - `bool write(const std::string &path, const std::string &data)`
  - `bool read(const std::string &path, std::string &out)`: retorna `false` se o arquivo não existe.
- Implementações:
  - `LittleFsStorage` (`StorageService.h`): placa, partição `spiffs`.
  - `FileStorage` (`FileStorage.h`): PC, arquivos dentro de uma pasta base.
  - `MemoryStorage` (`IStorage.h`): testes, um `std::map` em memória.
- `TaskManager`, `NoteManager` e `EventManager` recebem um `IStorage&` no construtor e usam só `std::string`, sem `String` do Arduino.
- Logs passam por `LOGF(...)` (`Log.h`): `Serial.printf` na placa, `printf` no PC.
- O formato dos arquivos JSON não muda.

## 2. Calendário real (`SimpleDate`)

- `SimpleDate::isLeap(ano)`, `daysInMonth(ano, mês)` e `isValid()`.
- `toTotalDays()` passa a contar dias reais desde 1970-01-01, então diferenças entre datas são exatas.
- `EventManager::nextOccurrence(evento, hoje)`:
  - evento único: a própria data;
  - aniversário: mesmo dia e mês no ano de `hoje`, ou no ano seguinte se já passou;
  - aniversário em 29/02 cai em 28/02 nos anos que não são bissextos.
- `daysUntil` = `nextOccurrence - hoje`.
- `EventManager::sortedByProximity(hoje)`: próximos primeiro (mais perto antes), depois os que já passaram (mais recente antes). Saiu de `Ui.h` para ser testável.
- Os comandos `add-event`, `set-now` e `add-bday` rejeitam datas inexistentes (31/04, 29/02/2027). `add-bday 02-29` é aceito.

## 3. Biblioteca da tela com versão fixa

- `lib_deps` aponta para um commit específico da LilyGo-EPD47. O branch padrão dela é `esp32s3` (não `master`); o commit fixado é o topo desse branch em 2026-09-07, cujo código é o mesmo desde 2026-08-07 (só mudou o README).

## 4. Modo híbrido (PC no lugar do teclado e da roda)

### Firmware

- `include/InputService.h`: `AnsiInputParser` transforma bytes do Serial em eventos `InputEvent`. É C++ puro e tem testes.

| Bytes recebidos | Evento |
|---|---|
| `ESC [ A` / `ESC [ B` | `UP` / `DOWN` (girar a roda) |
| `ESC [ C` / `ESC [ D` | `RIGHT` / `LEFT` (próxima / página anterior) |
| `ESC` sozinho (nada em 50 ms) | `BACK` |
| `\r`, `\n` ou `\r\n` | `CHAR '\n'` (Enter, uma vez só) |
| `0x08` ou `0x7F` | `CHAR '\b'` (Backspace) |
| outros bytes (inclui UTF-8) | `CHAR` |
| sequências `ESC [ ...` desconhecidas | ignoradas |

- `main.cpp` despacha os eventos:
  - `UP`/`DOWN`: item anterior/próximo; `LEFT`/`RIGHT`: página anterior/próxima. Redesenha na hora.
  - `CHAR '\n'` com a linha de comando **vazia**: `SELECT` (mesma ação de segurar o botão). Com texto: executa o comando.
  - `BACK`: apaga a linha que está sendo digitada.
  - Outros `CHAR`: vão para `SerialCommands::feed`.
- O botão GPIO21 continua funcionando igual.
- Continua compatível com `pio device monitor` (linha inteira + Enter). Diferença: Enter numa linha vazia agora é `SELECT`.

### PC

- `tools/controle_pc.py` (Python 3 + `pyserial`, Windows/Linux/macOS):
  - acha a porta da placa pelo VID `303A` ou usa `--porta COMx`;
  - lê teclas sem precisar de Enter e envia: setas, Enter, Esc, Backspace e texto;
  - mostra o que a placa responde;
  - mostra localmente a linha que está sendo digitada;
  - `Ctrl+C` sai.
  - `--log arquivo.txt` grava também num arquivo tudo o que a placa manda (para enviar os tempos `[EPD]` e a leitura `[BAT]`).
- Backspace apaga um caractere UTF-8 inteiro (antes apagava um byte, quebrando acentos).

## Critérios de pronto

- [ ] `pio test -e desktop` passa: CRUD e persistência dos três gerenciadores, calendário, aniversários, ordenação de eventos e o parser de entrada.
- [ ] `pio run -e desktop` compila o simulador (`desktop/simulador.cpp`) usando os gerenciadores reais (sem cópias).
- [ ] `pio run` compila para a placa.
- [ ] Na placa, com `tools/controle_pc.py`: setas navegam, Enter numa tarefa marca/desmarca, comandos digitados funcionam. (Validação manual.)

## Fora do escopo

- Mostrar na tela a linha digitada (Fase 1, junto com o refresh parcial).
- `ScreenManager` (Fase 1). Por enquanto os eventos mexem direto na `Ui` de 4 páginas.
- C++17.
