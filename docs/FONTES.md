# Fontes de dados: o que está no ar acompanha uma folha ou um serviço

Uma **fonte de dados** é um ficheiro ou um endereço que o Smart CG Pro lê de tempos a tempos. Num texto de um item
escreve-se `{{placar.casa}}` e o que está no ar mostra o valor, e **muda sozinho** quando a fonte muda, sem repetir
a animação.

Serve para resultados, classificações, temperaturas, notícias: o que alguém mantém numa folha de cálculo ou um
serviço publica.

## O ficheiro `fontes.json`

Fica na pasta de trabalho.

```json
{
  "sources": [
    { "id": "placar",  "kind": "file", "location": "C:\\Evento\\placar.csv", "interval": 2 },
    { "id": "meteo",   "kind": "url",  "location": "https://exemplo.pt/meteo.json", "interval": 60 },
    { "id": "classif", "kind": "url",  "location": "https://docs.google.com/spreadsheets/d/…/pub?output=csv", "interval": 30 }
  ]
}
```

| Campo | O que é |
|---|---|
| `id` | O nome da fonte nos modelos. Letras minúsculas, algarismos e `-` (até 48) |
| `kind` | `file` (um ficheiro local) ou `url` (`http` ou `https`) |
| `location` | O caminho do ficheiro (com `\\` no JSON) ou o endereço |
| `format` | `csv`, `json` ou `auto`. Se faltar, deduz-se da extensão (`.csv`, `.tsv`, `.txt`, `.json`) ou do endereço; um endereço sem pista usa o tipo do conteúdo |
| `interval` | Segundos entre leituras, de 1 a 3600 (2 por omissão) |

Limites: 50 fontes; 2 MB por leitura; 10 000 valores por fonte; 5 segundos de tempo limite nos endereços (e até 3
redirecionamentos, sem passar de `https` para `http`). Um ficheiro só se volta a ler quando muda.

Depois de mudar o ficheiro, carrega em **Reler fontes** no Studio (Sistema), ou faz `POST /api/data` com
`{"command":"reload"}`. Para ler já uma fonte (sem esperar pelo intervalo): `{"command":"refresh","source":"placar"}`.

## Como se escolhe um valor

Cada fonte reduz-se a uma lista de **caminho → texto**.

**CSV** (separado por vírgulas, ponto e vírgula ou tabulações, com aspas à RFC 4180; o Excel português serve):

| Caminho | Valor |
|---|---|
| `placar.casa` | A coluna `casa` da primeira linha de dados |
| `placar[3].casa` | A coluna `casa` da terceira linha (conta-se a partir de 1) |
| `placar.#` | O número de linhas de dados |

A primeira linha são os nomes das colunas. Ficheiros que não sejam UTF-8 leem-se como Windows-1252.

**JSON** (objetos e listas, até 32 níveis):

| Caminho | Valor |
|---|---|
| `meteo.main.temp` | O campo `temp` do objeto `main` |
| `noticias[2].titulo` | O campo `titulo` do segundo elemento de `noticias` |
| `noticias.#` | Quantos elementos tem a lista |

Números e booleanos viram texto tal como a fonte os escreve. Não há expressões nem formatação: o que a fonte diz é o
que sai.

## Num item do alinhamento

No Studio, num campo de texto de um item (ou em `POST /api/rundown`, `add` e `edit`), escreve-se no meio do texto:

```
{{placar.casa}} {{placar.golos_casa}} - {{placar.golos_fora}} {{placar.fora}}
```

- O item **guarda o modelo**; o motor troca-o pelos valores ao pôr no ar, na antevisão, em **Atualizar** e sempre
  que a fonte muda.
- Quando uma fonte muda, o que está no ar só recebe um `update` **se o texto resultante mudou**.
- Uma referência que não existe (fonte em falta, coluna errada) dá texto vazio.
- Só os itens do alinhamento expandem modelos. Um grafismo posto diretamente por `POST /api/playout` leva o texto
  tal e qual.

## Quando uma fonte falha

Um ficheiro apagado, um servidor em baixo, uma folha trancada pelo Excel: **mantém-se o último valor bom**. O que
está no ar não fica em branco nem pisca. O problema aparece no Studio (Sistema → Fontes de dados), em
`GET /api/data` (`state: "error"` e o motivo), e no registo do motor, uma vez por mudança.

## Uma folha do Google Sheets

1. No Google Sheets: **Ficheiro → Partilhar → Publicar na Web**.
2. Escolhe a folha e o formato **CSV**, e publica.
3. Copia o endereço (acaba em `output=csv`) para `location`, com `"kind": "url"`.

O Google demora alguns minutos a refletir as alterações numa folha publicada, por isso um `interval` de 15 a 30
segundos chega. A folha fica **pública** para quem tiver o endereço: não ponhas lá o que não deve ser visto.

## Ver os valores

`GET /api/data?values=1` devolve os valores de cada fonte (até 500 por fonte), para perceberes que caminhos existem.
