# Spec 08: Atalhos de data

Objetivo: criar e editar eventos e aniversários sem digitar `AAAA-MM-DD`. A data é sempre resolvida a partir de **hoje** (data do RTC) no momento do comando, e o que fica salvo é a data absoluta (o arquivo JSON não muda).

## 1. Formas aceitas

Maiúsculas e acentos não importam (`Amanhã`, `amanha`, `SÁB`, `sab` valem o mesmo).

| Digitado | Resultado (hoje = qua 09/12/2026) |
|---|---|
| `hoje` | 09/12/2026 |
| `amanha` / `amanhã` | 10/12/2026 |
| `depois` (depois de amanhã) | 11/12/2026 |
| `seg` `ter` `qua` `qui` `sex` `sab` `dom` (ou o nome inteiro: `segunda`, `terça`, `sexta-feira`...) | **a próxima** depois de hoje: `sex` = 11/12; `qua` = 16/12 (hoje não conta; para hoje use `hoje`) |
| `+N` ou `+Nd` | N dias depois: `+3` = 12/12 |
| `+Ns` | N semanas: `+2s` = 23/12 |
| `+Nm` | N meses, com o dia ajustado ao fim do mês: 31/01 `+1m` = 28/02 |
| `+Na` | N anos (29/02 vira 28/02 se não for bissexto) |
| `DD/MM` | este ano; se já passou, o ano que vem: `15/03` = 15/03/2027, `25/12` = 25/12/2026 |
| `DD/MM/AAAA` ou `DD/MM/AA` | data exata (`AA` = 20AA) |
| `AAAA-MM-DD` | data exata (como antes) |
| `MM-DD` | mês e dia, com a mesma regra de `DD/MM` (mantido por causa do `add-bday`) |

- `N` vai de 0 a 999. Espaços entre as partes não são aceitos (`+ 3` é erro).
- Ano antes de 2000 é erro, como antes. Datas impossíveis (31/04, 29/02/2027) são erro.
- `DD/MM` em 29/02 escolhe o próximo ano bissexto a partir de hoje.

## 2. Onde vale

- `add-event <titulo> | <data>` e `edit-event <id> ... | <data>` de evento comum: qualquer forma da tabela.
- `add-bday <titulo> | <data>` e `edit-event` de aniversário: qualquer forma; só o **mês e o dia** do resultado são guardados (ano 2000, como antes). Então `add-bday Ana | 15/03` e `add-bday Ana | 03-15` dão o mesmo, e `add-bday Ana | hoje` usa o dia de hoje. `29/02` continua aceito em aniversário.
- `set-now` continua só com `AAAA-MM-DD`: atalho relativo ao relógio para acertar o relógio não faz sentido.

## 3. Resposta

Como o atalho pode surpreender, a resposta mostra a data resolvida, com o dia da semana para eventos:

```
[OK] Evento #7 criado: sex 11/12/2026
[OK] Evento #7 editado: sex 11/12/2026
[OK] Aniversario #8 criado: 15/03
```

O `edit` sem texto (item do cursor, spec 03) passa a pôr a data na linha como `DD/MM/AAAA` (evento) ou `DD/MM` (aniversário), em vez de `AAAA-MM-DD`/`MM-DD`.

Edição sem mudar a data mantém a resposta curta (`[OK] Evento #7 editado.`). Erro de data: `[ERRO] Data invalida. Veja help.` (o `help` lista os atalhos).

## 4. Implementação

- `include/DateParser.h`, C++ puro (sem `Arduino.h`): `DateParser::parse(texto, hoje, saida)` devolve `bool`. Normaliza o texto (minúsculas, sem acento UTF-8) antes de comparar.
- `CommandProcessor` troca `parseFullDate`/`parseMonthDay` por `DateParser::parse` nos comandos de evento e aniversário; `set-now` mantém o parser estrito.
- Ajuda (`HelpText.h`), CLAUDE.md e o PDF de consulta ganham a lista de atalhos.

## 5. Testes (PC)

- Cada forma da tabela com hoje fixo (qua 09/12/2026), incluindo virada de ano (`+1m` em 15/12, `05/01` em dezembro) e fim de mês (`+1m` em 31/01).
- Dia da semana igual a hoje vai para a semana seguinte.
- Acentos e maiúsculas (`Amanhã`, `SÁB`, `terça-feira`).
- Erros: `31/04`, `29/02/2027`, `+`, `+3x`, `abc`, `1999-01-01`.
- `29/02` sem ano em 2026 cai em 29/02/2028.
- Comandos: `add-event X | sex` grava 2026-12-11 e responde com a data; `add-bday X | 15/03` grava 2000-03-15; `edit-event` de aniversário com `DD/MM`; `set-now sex` é erro.
