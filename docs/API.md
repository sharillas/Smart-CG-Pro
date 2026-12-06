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
| POST | `/api/playout` | Pôr no ar, tirar do ar ou atualizar campos |
| POST | `/api/clear` | Limpar todas as camadas de imediato |
| GET | `/api/displays` | Ecrãs ligados à máquina |
| POST | `/api/outputs` | Escolher as saídas |
| GET | `/api/program.png` | Imagem do programa |
| POST | `/api/shutdown` | Fechar o motor |

## Camadas

Há 20 camadas. A 1 fica atrás e a 20 à frente. Cada camada tem um grafismo de cada vez e passa por três estados: `in` (a entrar), `hold` (em permanência) e `out` (a sair).

## GET /api/state

```json
{
  "name": "Smart CG Pro",
  "version": "0.1.0",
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
    { "name": "Ecrã 2 (1920×1080)", "content": "fill", "status": "ok", "display": 2 }
  ]
}
```

`renderMs` é o tempo de render do último frame. `frames.dropped` conta os frames que não chegaram a tempo à saída que marca o ritmo. Uma saída que se perdeu (monitor desligado, por exemplo) fica com `status` igual a `perdida`. `display` é o número do ecrã da saída, ou 0 se não for um ecrã.

## GET /api/scenes

```json
{
  "scenes": [
    {
      "id": "oraculo-de-exemplo",
      "name": "Oráculo de exemplo",
      "defaultLayer": 10,
      "fields": [
        { "id": "f0", "title": "Nome", "type": "text", "default": "Maria Antónia Lopes" },
        { "id": "f1", "title": "Cargo", "type": "text", "default": "Diretora de Produção" }
      ]
    }
  ]
}
```

As cenas são as pastas de `cenas\` na pasta de trabalho. Cada uma tem um `scene.json`.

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

## POST /api/outputs

```json
{ "outputs": [ { "display": 2, "content": "fill" }, { "display": 3, "content": "key" } ] }
```

`content` é um de:

| Valor | Sinal |
|---|---|
| `fill` | A cor, premultiplied, sobre preto |
| `fill-straight` | A cor sem premultiplicar (para misturadores que o pedem) |
| `key` | O alfa em tons de cinzento |
| `preview` | O programa sobre xadrez, para conferir |

A primeira saída da lista marca o ritmo dos frames. A troca faz-se entre dois frames e fica gravada em `definicoes.json`, para voltar no arranque seguinte. Uma lista vazia deixa o motor só com o relógio interno.

Num ecrã que não é o principal a saída ocupa o ecrã inteiro. No ecrã principal abre numa janela, para não tapar o trabalho do operador.

Resposta: `{"ok":true}`. Código 422 se um dos ecrãs não existir.

## GET /api/program.png

O programa sobre xadrez, em PNG. `?width=480` escolhe a largura (entre 64 e a largura da composição); a altura acompanha.

## POST /api/shutdown

Sem corpo. O motor responde `{"ok":true}` e fecha com o código 0. A guarda não o relança. O que estava no ar sai: no arranque seguinte não volta nada sozinho. (Depois de uma falha é diferente: o motor relançado repõe o que estava no ar.)

## WebSocket

Em `ws://127.0.0.1:5701`. O motor envia o estado sempre que ele muda e, pelo menos, de 500 em 500 ms:

```json
{ "event": "state", "name": "Smart CG Pro", "version": "0.1.0", "layers": [], "outputs": [] }
```

A mensagem tem os mesmos campos de `/api/state`, mais `event`. O motor não lê mensagens do cliente.

## Linha de comandos do motor

```
smartcg-engine.exe --workspace <pasta> [--port 5700] [--width 1920] [--height 1080]
                   [--output display:<índice>:<conteúdo>]... [--output null:<fps>]
                   [--warp] [--no-restore] [--version]
```

| Opção | Faz |
|---|---|
| `--workspace` | Pasta de trabalho, com `cenas\`, `estado\`, `registos\` e `definicoes.json`. Obrigatória |
| `--output` | Uma saída. Pode repetir-se. Sem nenhuma, usam-se as gravadas em `definicoes.json` |
| `--warp` | Render por software, para testes em máquinas sem placa gráfica |
| `--no-restore` | Não repõe o que estava no ar quando o motor fechou |

Códigos de saída: `0` fecho pedido, `2` configuração inválida ou porta ocupada, `3` placa gráfica perdida, `4` o render deixou de produzir frames. Qualquer outro é uma falha. Com 3, 4 ou uma falha, a guarda relança o motor.
