# Spec 10: Busca em tarefas, eventos e notas

Objetivo: achar um item sem lembrar o id nem rolar as listas.

## 1. Comando

| Comando | Efeito |
|---|---|
| `busca <texto>` ou `/<texto>` | Abre a tela **Busca** com os resultados. `/luz` é o mesmo que `busca luz`. |
| `busca` sozinho | `[ERRO] Use: busca <texto>` |

## 2. Como compara

- Maiúsculas e acentos não importam (`agua` acha "Água").
- O texto é dividido em palavras, e o item precisa conter **todas** elas, em qualquer ordem e em qualquer parte (`luz casa` acha "Pagar luz @casa"; `pag` acha "Pagar").
- Onde procura:
  - **tarefa:** o título, com os `@contextos`;
  - **evento e aniversário:** o título;
  - **nota:** o título e o texto. Os shortcodes contam como texto escrito.
- **Parecidos:** se nada contém as palavras exatas, a busca tenta de novo aceitando **1 letra errada, faltando ou sobrando** em cada palavra de 4 letras ou mais (`relatoro` acha "relatório"). Nesse caso o cabeçalho diz `parecidos`.

## 3. Tela Busca

```
Busca: luz                    3 resultados
▶ #4 [  ] ! Pagar luz              @casa
  #7  Conta de luz vence          amanhã
      10/12/2026
  #2  Contas
      ... luz, água e internet ...
```

- **Cabeçalho:** `Busca: <texto>` à esquerda. À direita, `N resultados` (ou `N parecidos`), e `2 de 3` depois que o cursor anda.
- **Ordem:**
  - tarefas, com as pendentes por prioridade e as concluídas no fim (como em Tarefas, sem o filtro de contexto);
  - eventos, do mais próximo ao mais distante (como em Eventos);
  - notas, por id.
- **Cada resultado:**
  - tarefa: como na lista de Tarefas (texto inteiro, contexto à direita, `!` e cinza da prioridade);
  - evento: duas linhas, como na lista de Eventos;
  - nota: o título e, embaixo em cinza, a primeira linha do texto que contém uma das palavras (ou a primeira linha do texto, se a palavra estava só no título). Nota sem texto ocupa uma linha.
- **Sem resultado:** `Nada encontrado.` em cinza.
- Os resultados acompanham as mudanças nos dados: marcar, editar ou apagar um item pela linha de comando atualiza a lista na hora.

## 4. Teclas na Busca

| Entrada | Ação |
|---|---|
| ↑ / ↓ | Resultado anterior / próximo |
| Enter | **Tarefa:** marca ou desmarca, como em Tarefas. **Evento:** abre Eventos com o cursor nele, como no Início. **Nota:** abre a nota, e o Esc dentro dela volta para a Busca. |
| Esc | Volta para a tela de onde a busca foi feita |
| ← / → | Nada (use Esc) |
| `edit`, `prio`, `nota` | Valem para o item do cursor, como nas listas |
| `busca <outro>` | Troca a busca, e a tela de volta continua a mesma |

## 5. Implementação

- `include/Search.h` (C++ puro): `normalize` (reusa `DateParser::normalize`), `words`, `contains` (exato) e `containsFuzzy`, uma distância de edição em substring (Sellers) com no máximo 1 erro.
- `ScreenManager`: novo estado `SEARCH`, que entra depois de `HELP` para não mudar os índices existentes. `items(SEARCH)` calcula os resultados a cada chamada, então o `resync` já mantém o cursor no item. `searchBack` guarda a tela de volta, e `noteBack` guarda para onde a nota volta (Notas ou Busca).

## 6. Testes (PC)

- Palavras em qualquer ordem, acentos e maiúsculas, `@contexto`, conteúdo de nota.
- Parecidos só quando não há resultado exato; 1 erro sim, 2 erros não; palavra curta (menos de 4 letras) não usa parecidos.
- Ordem dos resultados, cabeçalho, linha de trecho da nota, `Nada encontrado.`
- Enter em tarefa (marca), evento (vai para Eventos) e nota (abre; Esc volta para a Busca; outro Esc volta para a tela de origem).
- `/texto` igual a `busca texto`; `busca` sem texto dá erro; `prio` e `edit` no cursor da Busca.
