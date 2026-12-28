# API do motor

O motor (`smartcg-engine.exe`) é comandado por HTTP e publica o estado por WebSocket. O Studio usa esta API; um módulo do Companion ou outro programa pode usá-la também.

- Só escuta em `127.0.0.1`.
- REST na porta `5700` (muda-se com `--port`). WebSocket na porta seguinte (`5701`).
- Pedidos e respostas em JSON, UTF-8. Um erro vem como `{"error":"mensagem"}` com o código HTTP adequado.
- Um pedido com corpo leva `Content-Type: application/json` (senão a resposta é 415).
- Cada ligação serve um pedido e fecha.
- Páginas web abertas num navegador não podem comandar o motor: um pedido com o cabeçalho `Origin` de outro sítio é recusado com 403. Os programas (Studio, Companion, scripts) não enviam esse cabeçalho.

## Resumo

| Método | Caminho | Faz |
|---|---|---|
| GET | `/api/state` | Estado do motor |
| GET | `/api/scenes` | Cenas disponíveis e os seus campos |
| POST | `/api/scenes` | Criar, gravar, mudar o nome, duplicar e apagar cenas |
| GET | `/api/scene` | Uma cena tal como está gravada |
| GET | `/api/presets` | Os presets para criar uma cena |
| POST | `/api/editor` | Mostrar uma cena em rascunho no palco do editor |
| GET | `/api/editor.png` | Imagem do palco do editor |
| POST | `/api/playout` | Pôr no ar, tirar do ar ou atualizar campos |
| POST | `/api/clear` | Limpar todas as camadas de imediato |
| GET | `/api/displays` | Ecrãs ligados à máquina |
| GET | `/api/sdi` | Placas SDI que se podem usar |
| GET | `/api/outputs` | As saídas pedidas |
| POST | `/api/outputs` | Escolher as saídas |
| GET | `/api/program.png` | Imagem do programa |
| GET | `/api/preview.png` | Imagem da antevisão |
| GET | `/api/rundown` | O alinhamento aberto |
| POST | `/api/rundown` | Preparar e operar o alinhamento |
| GET | `/api/projects` | Projetos e alinhamentos |
| POST | `/api/projects` | Criar, abrir, mudar o nome e apagar |
| GET | `/api/links` | O estado dos leitores OSC, RossTalk e tally |
| POST | `/api/links` | Reler `ligacoes.json` |
| GET | `/api/data` | O estado das fontes de dados |
| POST | `/api/data` | Reler `fontes.json` ou ler já uma fonte |
| POST | `/api/shutdown` | Fechar o motor |

## Camadas

Há 20 camadas. A 1 fica atrás e a 20 à frente. Cada camada tem um grafismo de cada vez e passa por três estados: `in` (a entrar), `hold` (em permanência) e `out` (a sair).

## GET /api/state

```json
{
  "name": "Smart CG Pro",
  "version": "0.10.0",
  "resolution": { "width": 1920, "height": 1080 },
  "maxLayers": 20,
  "fps": 50.0,
  "renderMs": 0.8,
  "frames": { "delivered": 15230, "dropped": 0 },
  "adapter": "AMD Radeon PRO W6800",
  "layers": [
    { "layer": 10, "scene": "oraculo-de-exemplo", "state": "hold", "fields": { "f0": "João Ferreira" } }
  ],
  "outputs": [
    { "name": "Ecrã 2 (1920×1080)", "content": "fill", "status": "ok", "display": 2,
      "kind": "display", "format": "", "reference": "", "device": 0, "late": 0, "dropped": 0,
      "color": "rec709", "range": "full" },
    { "name": "DeckLink Duo 2 (1) · 1080i50 · key externo", "content": "fill+key", "status": "ok", "display": 0,
      "kind": "sdi", "format": "1080i50", "reference": "locked", "device": 1, "late": 0, "dropped": 0,
      "color": "rec709", "range": "full" }
  ],
  "outputProblems": [],
  "monitors": { "name": "Local\\SmartCGPro.monitores.4321.0", "width": 960, "height": 540 }
}
```

`renderMs` é o tempo de render do último frame. `frames.dropped` conta os frames que não chegaram a tempo à saída que marca o ritmo. Uma saída que se perdeu (monitor desligado, por exemplo) fica com `status` igual a `perdida`. `display` é o número do ecrã da saída, ou 0 se não for um ecrã.

Cada saída diz ainda:

| Campo | Significado |
|---|---|
| `kind` | `display` (ecrã), `sdi` (placa SDI) ou `clock` (só o relógio interno) |
| `format` | O formato de vídeo de uma saída SDI, por exemplo `1080i50`; vazio nas outras |
| `reference` | `locked` se a referência da placa está presa, `unlocked` se não está; vazio se a saída não tem referência |
| `device` | O número da placa SDI; 0 se não for SDI |
| `late`, `dropped` | Frames que saíram fora do instante marcado e frames que não saíram |
| `color`, `range` | A norma de cor e a gama do sinal da saída (ver [`COR.md`](COR.md)) |

`outputProblems` (ao lado de `outputs`) é a lista das saídas pedidas que não abriram, com o motivo de cada uma: por exemplo, uma placa SDI gravada que estava ocupada quando o motor arrancou. Fica vazia quando um pedido de saídas é aplicado com sucesso.

Os contadores e a referência atualizam-se várias vezes por segundo. Com uma placa SDI ativa, `fps` é a cadência dos passos do motor: em entrelaçado (`1080i50`) são 50, um por campo.

## GET /api/scenes

```json
{
  "scenes": [
    {
      "id": "oraculo-de-exemplo",
      "name": "Oráculo de exemplo",
      "defaultLayer": 10,
      "width": 1920,
      "height": 1080,
      "fields": [
        { "id": "f0", "title": "Nome", "type": "text", "default": "Maria Antónia Lopes" },
        { "id": "f1", "title": "Cargo", "type": "text", "default": "Diretora de Produção" }
      ]
    }
  ]
}
```

As cenas são as pastas de `cenas\` na pasta de trabalho. Cada uma tem um `scene.json`: o formato está em [`CENAS.md`](CENAS.md).

## POST /api/playout

Pôr no ar:

```json
{ "command": "play", "scene": "oraculo-de-exemplo", "layer": 10, "fields": { "f0": "João Ferreira", "f1": "Realizador" } }
```

- `layer` é opcional: sem ele usa-se a camada por omissão da cena.
- `fields` é opcional: um campo em falta fica com o texto da cena. Aceita também a forma `[{"field":"f0","value":"João Ferreira"}]`.
- Se a camada já tiver um grafismo, o novo substitui-o e entra do princípio.

Tirar do ar (com a animação de saída):

```json
{ "command": "stop", "layer": 10 }
```

Mudar campos de um grafismo que está no ar, sem o reanimar. Os campos que não vierem no pedido ficam como estavam:

```json
{ "command": "update", "layer": 10, "fields": { "f0": "Ana Sousa" } }
```

Resposta: `{"ok":true,"layer":10}`.

| Código | Quando |
|---|---|
| 400 | O pedido não é JSON válido, falta o comando, a camada não existe, ou um campo passa de 2000 bytes (ou há mais de 64 campos) |
| 404 | A cena não existe |
| 422 | A cena tem erros ou falta-lhe uma imagem. O que está no ar não muda |
| 503 | Chegaram pedidos demais ao mesmo tempo. Repetir |

## POST /api/clear

Sem corpo. Tira tudo do ar de imediato, sem animação. Resposta: `{"ok":true}`.

## GET /api/displays

```json
{
  "displays": [
    { "index": 1, "name": "\\\\.\\DISPLAY1", "width": 2560, "height": 1440, "refreshHz": 60.0, "primary": true },
    { "index": 2, "name": "\\\\.\\DISPLAY2", "width": 1920, "height": 1080, "refreshHz": 50.0, "primary": false }
  ]
}
```

Os ecrãs contam-se a partir de 1.

## GET /api/sdi

As placas Blackmagic DeckLink com saída e keyer que o motor pode usar.

```json
{
  "available": true,
  "reason": "",
  "devices": [
    { "index": 1, "name": "DeckLink Duo 2 (1)", "model": "DeckLink Duo 2", "id": 1234567,
      "keyer": { "external": true, "internal": true }, "reference": true,
      "formats": ["1080p50", "1080p5994", "1080p60", "1080p25", "1080p2997", "1080p30", "1080i50", "1080i5994", "720p50", "720p5994", "720p60"] }
  ]
}
```

Quando não há suporte, `available` é `false` e `reason` diz porquê: `driver-missing` (falta instalar o Desktop Video da Blackmagic) ou `not-built` (o programa foi compilado sem o SDK DeckLink).

`index` conta a partir de 1, pela ordem do controlador. `id` é o identificador persistente da placa, que não muda se a ordem mudar. `formats` são os formatos que a placa faz com keyer. Os formatos UHD (`2160p25`, `2160p2997`, `2160p30`, `2160p50`, `2160p5994`, `2160p60`) só aparecem nas placas que os fazem com keyer; a Duo 2 e a Quad 2 não.

## GET /api/outputs

As saídas tal como foram pedidas, na forma em que `POST /api/outputs` as recebe e em que ficam gravadas em `definicoes.json`. Serve para saber o keyer e a fila de uma saída SDI, que o estado não traz.

```json
{ "outputs": [ { "display": 2, "content": "fill", "color": "rec2020", "range": "legal" },
               { "sdi": 1, "id": 1234567, "format": "1080i50", "keyer": "external", "alpha": "premultiplied", "queue": 3 } ] }
```

## POST /api/outputs

```json
{ "outputs": [ { "display": 2, "content": "fill" }, { "display": 3, "content": "key" } ] }
```

Cada saída é um ecrã (`display`) ou uma placa SDI (`sdi`). Podem misturar-se no mesmo pedido.

### Ecrãs

`content` é um de:

| Valor | Sinal |
|---|---|
| `fill` | A cor, premultiplied, sobre preto |
| `fill-straight` | A cor sem premultiplicar (para misturadores que o pedem) |
| `key` | O alfa em tons de cinzento |
| `preview` | O programa sobre xadrez, para conferir |

Num ecrã que não é o principal a saída ocupa o ecrã inteiro. No ecrã principal abre numa janela, para não tapar o trabalho do operador.

### Cor e gama

Qualquer saída, de ecrã ou SDI, aceita dois campos; sem eles, o sinal sai como sempre saiu (Rec. 709, gama completa). Só o que sai do normal fica gravado.

| Campo | Valores | Por omissão |
|---|---|---|
| `color` | `rec709`, `rec2020`, `hlg` ou `pq` | `rec709` |
| `range` | `full` (0 a 255) ou `legal` (16 a 235) | `full` |

O conteúdo das cenas é sempre Rec. 709; `color` converte-o à saída. O `key` só leva `range`, nunca `color`. Os detalhes, e o que a conversão aproxima, estão em [`COR.md`](COR.md). Um valor desconhecido dá 422, com os valores aceites, e nada muda.

### Placas SDI

```json
{ "outputs": [ { "sdi": 1, "format": "1080i50", "keyer": "external", "alpha": "premultiplied", "queue": 3 } ] }
```

| Campo | Valores | Por omissão |
|---|---|---|
| `sdi` | O número da placa, como em `/api/sdi` | Obrigatório |
| `format` | Um dos `formats` da placa | Obrigatório |
| `id` | O identificador persistente da placa. Se vier, é ele que escolhe a placa; se essa placa já não estiver ligada, o pedido é recusado em vez de ir para outra com o mesmo número | |
| `keyer` | `external`: fill num conector e key noutro, para um misturador. `internal`: a placa sobrepõe o grafismo ao sinal que lhe entra | `external` |
| `alpha` | `premultiplied` ou `straight` (a cor por multiplicar pelo alfa). Com keyer interno é sempre `premultiplied` | `premultiplied` |
| `queue` | Frames agendados à frente na placa, de 2 a 6. Menos é resposta mais rápida, mais é folga | `3` |

O fill e o key saem do mesmo frame, separados pela placa, por isso estão sempre alinhados. Na DeckLink Duo 2 e na Quad 2, com keyer externo, o **key sai no primeiro conector do par e o fill no segundo** (SDI 1 e SDI 2). Se a placa estiver configurada com os conectores independentes, o motor muda-a para pares ao abrir a saída; isso interrompe outros programas que a estejam a usar.

Em entrelaçado (`1080i50`, `1080i5994`) o motor desenha um passo por campo: o movimento tem a fluidez de 50 ou 59,94 imagens por segundo.

### Quem marca o ritmo

Uma placa SDI marca sempre o ritmo dos frames. Sem placa SDI, marca-o o primeiro ecrã da lista; sem saídas, o relógio interno a 50.

### Resposta

Uma saída cujo pedido não muda fica como está: não fecha nem perde frames. Mudar o sinal de um ecrã não mexe na placa SDI. As outras trocam-se entre dois frames; só uma placa SDI que mude de formato, keyer, alfa ou fila tem de fechar e voltar a abrir, e durante esse instante não dá sinal.

O pedido fica gravado em `definicoes.json`, para voltar no arranque seguinte. Uma lista vazia deixa o motor só com o relógio interno.

`{"ok":true}` se correu bem. Código 422, com o motivo, se um ecrã ou uma placa não existir, se o formato não existir ou a placa não o fizer com keyer, ou se faltar o controlador da placa; nesse caso as saídas atuais não mudam. Código 500, com o motivo, se uma saída não abrir (por exemplo, a placa em uso por outro programa); nesse caso as saídas ficam como estavam. Abrir uma placa pode demorar alguns segundos: quem faz o pedido deve esperar pelo menos 20.

Uma saída SDI que se perca (a placa deixa de responder, ou a reprodução pára) fica com `status` igual a `perdida` e larga a placa: o keyer e a saída de vídeo desligam-se, para o último frame não ficar no ar. Volta-se a abrir aplicando as saídas outra vez.

## GET /api/program.png

O programa sobre xadrez, em PNG. `?width=480` escolhe a largura (entre 64 e a largura da composição); a altura acompanha.

## GET /api/scope.png

Um osciloscópio do programa, em PNG, para ver os níveis e a cor. `?mode=` escolhe o instrumento e `?width=` a largura (entre 120 e 1920; por omissão 640).

| `mode` | O que mostra | Tamanho |
|---|---|---|
| `waveform` | Forma de onda da luma: o brilho de cada coluna do frame, de 0 a 100 % | largura × 16:9 |
| `parade` | Parada RGB: a forma de onda de cada canal, lado a lado | largura × 16:9 |
| `vector` | Vectorscópio: a cor (Cb e Cr) de cada pixel, com as marcas das cores primárias | quadrado |

Mede o programa tal como está a compor, sem a norma de cor nem a gama das saídas, sobre preto (onde não há grafismo o sinal é 0 %). Código 400 se o `mode` não existir; 503 se o motor ainda não tem imagem.

## O alinhamento

O alinhamento vive no motor: é uma lista de itens preparados (uma cena com os textos já escritos), com um deles na **antevisão**. O Studio é só um cliente destas rotas; o Companion ou outro programa pode usá-las da mesma forma, com ou sem o Studio aberto.

Cada item tem:

| Campo | O que é |
|---|---|
| `id` | Dado pelo motor (`i1`, `i2`…). Nunca muda |
| `scene` | A cena |
| `name` | Nome opcional. Sem ele, o título é o primeiro campo preenchido |
| `layer` | A camada, de 1 a 20 |
| `fields` | Os textos dos campos |
| `key` | `""` ou uma tecla de `F1` a `F12`. Cada tecla serve um só item: dá-la a outro tira-a do primeiro |
| `duration` | Segundos no ar; ao fim desse tempo o item sai sozinho. `0`: fica até ser tirado |

### GET /api/rundown

```json
{
  "revision": 42,
  "project": { "id": "evento", "name": "Evento" },
  "rundown": { "id": "sabado", "name": "Sábado" },
  "items": [
    { "id": "i1", "scene": "oraculo-de-exemplo", "sceneName": "Oráculo de exemplo", "title": "Maria Antónia Lopes",
      "name": "", "layer": 10, "fields": { "f0": "Maria Antónia Lopes", "f1": "Diretora de Produção" },
      "key": "", "duration": 0, "status": "onair", "dirty": false, "problem": "" }
  ],
  "cursor": "i2",
  "lastTaken": "i1",
  "canUndo": false,
  "onAir": [ { "layer": 10, "item": "i1", "state": "onair", "remainingMs": null } ],
  "previewError": ""
}
```

- `cursor` é o item da antevisão; vazio depois do último ("fim do alinhamento").
- `status` de um item: vazio, `onair` ou `leaving` (a sair). `dirty` diz que o texto do item já não é o que está no ar.
- `problem` diz porque um item não pode ir para o ar (`cena em falta`, ou os erros da cena); vazio se pode.
- `onAir` diz que item está em cada camada. `remainingMs` é o tempo que falta a um item com `duration`; `null` nos outros.
- Um item deixa de estar no ar quando a sua camada fica vazia, quando outro grafismo lá entra (pelo alinhamento ou por `/api/playout`) e quando se limpa tudo.
- `revision` sobe a cada alteração. Serve para deitar fora uma resposta que chegue depois de outra mais recente.

### POST /api/rundown

Um comando por pedido. Os campos de texto de um item aceitam modelos `{{fonte.caminho}}` (ver [`FONTES.md`](FONTES.md)). A resposta é `{"ok":true}`; `add`, `duplicate` e `restore-removed` devolvem também `"item"`.

| `command` | Outros campos | O que faz |
|---|---|---|
| `add` | `scene`; opcionais `after` (id), `name`, `layer`, `fields`, `key`, `duration` | Um item novo, com os textos e a camada por omissão da cena, a seguir a `after` (ou no fim). Fica na antevisão |
| `edit` | `item`; o que mudar de `name`, `layer`, `fields`, `key`, `duration` | Muda o item. Os campos que vierem juntam-se aos que ele tem. Nada muda no ar |
| `remove` | `item` | Tira o item do alinhamento. Se estiver no ar, continua no ar |
| `restore-removed` | | Repõe o último item removido, no sítio onde estava |
| `move` | `item`, `to` (posição, a contar de 0) | Muda a ordem |
| `duplicate` | `item` | Uma cópia na linha seguinte, sem tecla. Fica na antevisão |
| `cursor` | `item` (ou `""`) | Escolhe o item da antevisão |
| `next`, `previous` | | Passa a antevisão ao item seguinte ou ao anterior |
| `take` | opcional `item` | Sem `item`: põe no ar o da antevisão e passa a antevisão ao seguinte. Com `item`: põe esse no ar e não mexe na antevisão |
| `out` | opcional `item` | Sem `item`: tira do ar o último que entrou, se ainda lá estiver. Com `item`: tira esse |
| `toggle` | `item` | Se o item não está no ar, entra; se está, sai. É o que as teclas F fazem |
| `update` | `item` | Leva para o ar o texto atual de um item que está no ar, sem repetir a animação |
| `key` | `key` (`F1` a `F12`) | O que a tecla F faz: põe no ar o item que a tem, ou tira-o se já lá está. 404 se nenhum item a tem; 400 se não for uma tecla F |
| `clear` | | Limpa tudo o que está no ar. O alinhamento fica como estava |

| Código | Quando |
|---|---|
| 400 | O pedido não é um objeto JSON, falta um campo, um valor não serve ou o comando não existe |
| 404 | O item ou a cena não existe |
| 409 | Não há nada na antevisão (`take`), o item não está no ar (`out`, `update`), não há nada para repor, ou o alinhamento está cheio (2000 itens) |
| 422, 503 | Os do playout: o item não consegue entrar. O que está no ar não muda e a antevisão não avança |
| 500 | Não foi possível gravar no disco. O alinhamento fica como estava |

Cada alteração fica gravada no ficheiro do alinhamento antes de o motor responder.

### GET /api/links e POST /api/links

O estado dos leitores de rede (ver [`LIGACOES.md`](LIGACOES.md)):

```json
{
  "osc":      { "enabled": true, "port": 5702, "bind": "127.0.0.1", "listening": true, "error": "", "received": 12, "rejected": 0, "ignored": 1 },
  "rosstalk": { "enabled": false, "port": 7788, "bind": "127.0.0.1", "listening": false, "error": "", "received": 0, "rejected": 0, "ignored": 0, "connections": 0 },
  "tally":    { "enabled": false, "port": 4003, "bind": "127.0.0.1", "listening": false, "error": "", "received": 0, "rejected": 0, "ignored": 0 },
  "bindings": 4,
  "problems": [],
  "events": [ { "time": "2026-12-07T18:00:00", "via": "osc", "what": "/smartcg/take", "result": "ok" } ]
}
```

- `received` são os disparos percebidos, `rejected` os pacotes ou linhas que não se perceberam e `ignored` os
  percebidos que nenhuma ligação responde.
- `events` são os últimos 30 disparos que fizeram alguma coisa, o mais recente primeiro. `result` é `ok` ou o motivo
  de a ação ter falhado.
- `problems` são os erros de `ligacoes.json` (ligações saltadas, portas inválidas).

`POST /api/links` com `{"command":"reload"}` volta a ler o ficheiro, fecha e reabre os leitores, e responde com o
estado. Um ficheiro que não se lê deixa tudo como estava (e diz porquê em `problems`).

### GET /api/data e POST /api/data

O estado das fontes de dados (ver [`FONTES.md`](FONTES.md)):

```json
{
  "revision": 7,
  "sources": [
    { "id": "placar", "kind": "file", "location": "C:/Evento/placar.csv", "format": "csv", "interval": 2,
      "state": "ok", "error": "", "entries": 9, "updated": "2026-12-07T18:00:00" }
  ],
  "problems": []
}
```

`state` é `loading` (ainda não leu), `ok` ou `error` (o último valor bom mantém-se). Com `?values=1`, cada fonte traz
`values` (caminho → texto, até 500) e `truncated`.

`POST /api/data`: `{"command":"reload"}` volta a ler `fontes.json`; `{"command":"refresh"}` lê já todas as fontes e
`{"command":"refresh","source":"placar"}` só essa (404 se não existir).

### GET /api/mos e POST /api/mos

O estado do dispositivo MOS (ver [`MOS.md`](MOS.md)):

```json
{
  "enabled": true, "mosID": "smartcg.mos", "bind": "127.0.0.1", "project": "MOS",
  "upper": { "port": 10541, "listening": true, "error": "" },
  "lower": { "port": 10540, "listening": true, "error": "" },
  "connections": 1, "received": 14, "rejected": 0,
  "problems": [],
  "alignments": [ { "roID": "R1", "slug": "Jornal das 20", "rundown": "jornal-das-20", "stories": 3, "items": 8 } ],
  "events": [ { "time": "2026-12-15T20:00:00", "what": "roStoryAppend", "result": "ok" } ]
}
```

`events` são as últimas 30 mensagens que fizeram alguma coisa, a mais recente primeiro; `result` é `ok` ou o motivo do erro. `POST /api/mos` com `{"command":"reload"}` volta a ler `mos.json`, fecha e reabre as portas e responde com o estado.

### GET /api/input e POST /api/input

A entrada SDI que serve de fundo ao Programa e à Antevisão **nos monitores** (nunca às saídas):

```json
{
  "open": true, "name": "DeckLink Duo 2 (3)", "signal": true, "format": "1080i50", "frames": 4210,
  "requested": { "device": 2, "id": 123456 },
  "availability": "ok", "problem": "",
  "devices": [ { "device": 1, "name": "DeckLink Duo 2 (1)", "id": 111 }, { "device": 2, "name": "DeckLink Duo 2 (3)", "id": 123456 } ]
}
```

`availability` é `ok`, `driver-missing` (sem o controlador Desktop Video) ou `not-built` (compilação sem DeckLink). `requested` é a entrada pedida (gravada em `definicoes.json`), mesmo que não tenha aberto; `problem` diz porquê.

`POST /api/input` com `{"input":{"device":2,"id":123456}}` abre essa entrada (`id` é o `persistentId`, que a segue se a placa mudar de sítio) e `{"input":null}` fecha-a e esquece-a. Responde com o estado (400 se o pedido está mal formado, 422 se a entrada não abre, com o motivo em `error`).

### GET /api/projects

```json
{
  "projects": [
    { "id": "evento", "name": "Evento", "rundowns": [ { "id": "sabado", "name": "Sábado", "items": 12, "error": "" } ] }
  ],
  "open": { "project": "evento", "rundown": "sabado" }
}
```

Um projeto é uma pasta em `projetos\` na pasta de trabalho, com os alinhamentos em `alinhamentos\*.json`. Os `id` são os nomes das pastas e dos ficheiros: derivam do nome dado (minúsculas, sem acentos, hífenes) e não mudam quando o nome muda. Um alinhamento que não se consegue ler aparece com o motivo em `error`.

### POST /api/projects

| `command` | Outros campos | O que faz |
|---|---|---|
| `create` | `name` | Cria um projeto com um alinhamento vazio. Devolve `project` e `rundown` |
| `rename` | `project`, `name` | Muda o nome do projeto |
| `delete` | `project` | Move o projeto para `lixo\`. 409 se for o que está aberto |
| `create-rundown` | `project`, `name` | Cria um alinhamento vazio. Devolve `rundown` |
| `rename-rundown` | `project`, `rundown`, `name` | Muda o nome do alinhamento |
| `duplicate-rundown` | `project`, `rundown` | Faz uma cópia, com os mesmos itens. Devolve `rundown` |
| `delete-rundown` | `project`, `rundown` | Move o alinhamento para `lixo\`. 409 se for o que está aberto |
| `open` | `project`, `rundown` | Passa a operar esse alinhamento. O que está no ar não sai, mas deixa de estar ligado a itens |

Apagar nunca destrói: move para a pasta `lixo\` da pasta de trabalho.

### Depois de uma falha

O motor grava em `estado\sessao.json` o alinhamento aberto, o item da antevisão e que item está em cada camada. Relançado depois de uma falha, reabre o mesmo alinhamento na mesma posição e volta a ligar cada camada reposta ao seu item; os itens com `duration` recomeçam a contagem. Depois de um fecho a pedido, o alinhamento e a posição voltam, com nada no ar.

## GET /api/preview.png

A antevisão sobre xadrez, em PNG, tal como `/api/program.png`. A antevisão mostra o item do `cursor` parado, como fica em permanência, e nunca chega às saídas.

## Imagens para os monitores

`GET /api/state` traz `monitors`:

```json
"monitors": { "name": "Local\\SmartCGPro.monitores.4321.0", "width": 960, "height": 540 }
```

É o nome de uma zona de memória partilhada onde o motor deixa o Programa (imagem 0, até 25 vezes por segundo), a Antevisão (imagem 1, quando muda) e o palco do editor (imagem 2, quando muda), reduzidos, em BGRA premultiplied com alfa. É por aí que o Studio mostra os monitores e o palco sem ocupar a API. O formato está em `core/include/smartcg/core/monitor_frame.h`. Só serve programas na mesma máquina e na mesma sessão do Windows; os outros usam as rotas PNG. `name` vem vazio se a zona não pôde ser criada.

## Vídeo

### GET /api/media

`{"ffmpeg": true, "jobs": [{"id", "scene", "input", "state", "output", "message"}]}`. `ffmpeg` diz se o motor encontrou o programa de conversão (variável `SMARTCG_FFMPEG`, ou `ffmpeg.exe` ao lado do motor, ou no `PATH`). `state` é `fila`, `a converter`, `pronto` ou `falhou`; `output` é o caminho dentro da pasta da cena (`media/stinger.mov`) e `message` o motivo de uma falha. Guarda as últimas 50 tarefas.

### POST /api/media

`{"scene": "id", "file": "C:/videos/stinger.mov"}` converte o vídeo para HAP Alpha em `cenas/<id>/media/`. Responde `{"ok": true, "job": 3}`; o resultado vê-se em `GET /api/media`. Um HAP (`.mov`), uma imagem ou uma pasta de imagens não precisa de conversão e o Studio nem a pede (`playsAsIs` no núcleo). 400 para um pedido mal feito, um ficheiro que não existe, um formato que não é vídeo ou a falta do `ffmpeg`; 404 para uma cena que não existe. Converte uma tarefa de cada vez, num fio à parte, e nunca atrasa o ar.

## O editor de cenas

O editor do Studio usa estas rotas; outro programa que gere cenas pode usá-las também.

### POST /api/scenes

| `command` | Outros campos | Faz |
|---|---|---|
| `create` | `name`; `width` e `height` (por omissão, os da saída) | Cria uma cena vazia. Responde com o `id`, derivado do nome |
| `create` | `preset` (o id de um preset); `name` (opcional: sem ele fica o do preset) | Cria uma cena a partir de um preset, com as suas imagens. `width` e `height` não contam: vale o tamanho do preset. 404 se o preset não existe |
| `save` | `id`, `scene` (a cena inteira, em JSON) | Valida e grava. O ficheiro fica escrito por inteiro ou não muda |
| `rename` | `id`, `name` | Muda o nome que se vê; o `id` e a pasta não mudam |
| `duplicate` | `id` | Copia a cena e as suas imagens. Responde com o `id` da cópia |
| `delete` | `id` | Move a cena para a pasta `lixo\` da pasta de trabalho |

Uma cena com erros é recusada com 422 e o motivo (`a cena tem erros: nodes[1].field: o campo "f9" não existe`). Uma cena que não existe dá 404.

Gravar não mexe no que já está no ar: a cena nova vale para o que entrar a seguir. A Antevisão de quem opera é refeita se o item escolhido for dessa cena.

### GET /api/presets

Os presets que se podem escolher para uma cena nova: os da biblioteca que se instala com o programa (`biblioteca\`, ao lado do motor; ou a pasta de `--library`) e os da pasta `presets\` da pasta de trabalho. Ver [`PRESETS.md`](PRESETS.md).

```json
{ "presets": [ { "id": "biblioteca/barra-classica", "name": "Barra clássica", "category": "Oráculos",
                 "description": "Barra azul com uma risca ciano, o nome e o cargo.", "width": 1920, "height": 1080, "user": false,
                 "fields": [ { "id": "f0", "title": "Nome", "type": "text", "default": "Maria Antónia Lopes" } ],
                 "scene": { "format": "smartcg.scene", "…": "…" } } ] }
```

Vêm por categoria (por ordem alfabética), depois pela ordem do preset e pelo nome; os do utilizador (`"user": true`, id `meus/<pasta>`) no fim. `scene` é o `scene.json` inteiro, para quem queira desenhar uma miniatura. Uma pasta sem `scene.json`, ou com uma cena que o motor não lê, não aparece.

### GET /api/scene?id=…

O `scene.json` tal como está gravado, com o que o editor lá guardou para si.

### POST /api/editor

```json
{ "command": "show", "id": "oraculo", "scene": { "format": "smartcg.scene", "…": "…" },
  "fields": { "f0": "Maria" }, "segment": "hold", "t": 0 }
```

Desenha a cena dada no **palco**, uma composição à parte que nunca chega às saídas nem à Antevisão. A cena não precisa de estar gravada assim: é o rascunho de quem está a editar. `id` diz em que pasta estão as imagens. `segment` é `in`, `hold` (por omissão) ou `out`, e `t` o instante dentro dele, em segundos: é assim que o editor passa uma animação. `fields` dá os textos dos campos; um texto ligado a um campo sem valor mostra o seu próprio `text`.

Responde com o tamanho da cena e a caixa de cada elemento, em píxeis da cena, tal como foi desenhado (um texto tem o tamanho que o tipo de letra lhe dá):

```json
{ "ok": true, "width": 1920, "height": 1080,
  "nodes": [ { "id": "barra", "x": 120, "y": 820, "width": 1100, "height": 170 } ] }
```

Uma cena com erros, ou com uma imagem em falta, dá 422 com o motivo e o palco fica como estava. `{"command":"clear"}` esvazia o palco.

### GET /api/editor.png

O palco sobre xadrez, em PNG, tal como `/api/program.png`.

## POST /api/shutdown

Sem corpo. O motor responde `{"ok":true}` e fecha com o código 0. A guarda não o relança. O que estava no ar sai: no arranque seguinte não volta nada sozinho. (Depois de uma falha é diferente: o motor relançado repõe o que estava no ar.)

## WebSocket

Em `ws://127.0.0.1:5701`. O motor envia o estado sempre que ele muda e, pelo menos, de 500 em 500 ms:

```json
{ "event": "state", "name": "Smart CG Pro", "version": "0.10.0", "layers": [], "outputs": [] }
```

A mensagem tem os mesmos campos de `/api/state`, mais `event`. O motor não lê mensagens do cliente.

Envia também o alinhamento, a quem se liga e sempre que ele muda (por um pedido ou porque um item saiu do ar):

```json
{ "event": "rundown", "revision": 43, "items": [], "cursor": "", "onAir": [] }
```

Tem os mesmos campos de `GET /api/rundown`, mais `event`.

## Linha de comandos do motor

```
smartcg-engine.exe --workspace <pasta> [--port 5700] [--width 1920] [--height 1080]
                   [--output display:<índice>:<conteúdo>]... [--output null:<fps>]
                   [--output sdi:<placa>:<formato>[:external|internal]]
                   [--library <pasta>] [--warp] [--no-restore] [--version] [--list-sdi]
```

| Opção | Faz |
|---|---|
| `--workspace` | Pasta de trabalho, com `cenas\`, `projetos\`, `estado\`, `registos\` e `definicoes.json`. Obrigatória |
| `--output` | Uma saída. Pode repetir-se. Sem nenhuma, usam-se as gravadas em `definicoes.json` |
| `--library` | A pasta dos presets que se instalam com o programa. Por omissão, `biblioteca\` ao lado do motor |
| `--warp` | Render por software, para testes em máquinas sem placa gráfica |
| `--list-sdi` | Escreve as placas SDI que se podem usar (ou porque não há nenhuma) e sai |
| `--no-restore` | Não repõe o que estava no ar quando o motor fechou |

Códigos de saída: `0` fecho pedido, `2` configuração inválida ou porta ocupada, `3` placa gráfica perdida, `4` o render deixou de produzir frames. Qualquer outro é uma falha. Com 3, 4 ou uma falha, a guarda relança o motor.
