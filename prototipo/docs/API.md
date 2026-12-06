# API do Smart Overlay

Para comandar o Smart Overlay de fora: Bitfocus Companion, Stream Deck,
automação, outro computador da régie.

- Endereço base: `http://<ip-da-máquina>:5656/so/api` (a porta está em Sistema).
- Pedidos e respostas em JSON.
- Erros vêm como `{ "error": "mensagem" }` com o código HTTP adequado.
- Com o motor a correr, `GET /so/api` devolve esta lista de endpoints.

## Acesso

Sem `apikey` na configuração, a API está aberta a quem chegar à máquina pela
rede. Para a fechar, define `general.apikey` em `workspace/config.json`
e reinicia o motor. Depois envia-a em todos os pedidos:

```
x-api-key: a-minha-chave
```

Também é aceite como `?apikey=...` no endereço. Chave errada ou em falta: `401`.

## Estado

### `GET /so/api/state`

```json
{
  "name": "Smart Overlay",
  "version": "0.2.0",
  "resolution": { "mode": "HD", "width": 1920, "height": 1080 },
  "maxLayers": 20,
  "renderers": 1,
  "controllers": 1,
  "layers": [
    {
      "layer": 10,
      "relpath": "/smartoverlay/oraculo-de-exemplo/index.html",
      "itemId": "1796515200002",
      "fields": { "f0": "João Ferreira", "f1": "Realizador" },
      "since": "2026-12-06T02:10:31.512Z"
    }
  ]
}
```

- `layers` só traz as camadas ocupadas. `itemId` é `null` quando o grafismo
  foi posto no ar diretamente (sem rundown).
- `renderers` é o número de saídas ligadas (janela de saída, OBS, vMix…);
  `controllers` o de controladores abertos.
- O estado conta desde que o motor arrancou; não sobrevive a um reinício.

## Projetos e rundowns

### `GET /so/api/projects`

```json
{ "projects": [ { "name": "Exemplo", "rundowns": ["Alinhamento"] } ] }
```

### `GET /so/api/projects/:project/rundowns/:rundown`

```json
{
  "project": "Exemplo",
  "rundown": "Alinhamento",
  "items": [
    {
      "id": "1796515200001",
      "description": "Oráculo de exemplo",
      "relpath": "/smartoverlay/oraculo-de-exemplo/index.html",
      "layer": 10,
      "out": "manual",
      "onAir": false,
      "fields": [
        { "field": "f0", "title": "Nome", "type": "textfield", "value": "Maria Antónia Lopes" },
        { "field": "f1", "title": "Cargo", "type": "textfield", "value": "Diretora de Produção" }
      ]
    }
  ]
}
```

## Pôr no ar

### `POST /so/api/projects/:project/rundowns/:rundown/items/:id/:command`

`:command` é `play`, `stop` ou `continue` (passo seguinte de um grafismo com
vários passos). Não precisa de corpo. Funciona com o controlador fechado; se
estiver aberto nesse rundown, o item acende e apaga lá também. Itens com saída
automática (`out` em milissegundos) saem sozinhos.

```
POST /so/api/projects/Exemplo/rundowns/Alinhamento/items/1796515200001/play
→ { "ok": true, "command": "play", "item": "1796515200001" }
```

### `POST /so/api/playout`

Põe um template no ar sem passar por um rundown.

```json
{
  "command": "play",
  "relpath": "/smartoverlay/oraculo-de-exemplo/index.html",
  "layer": 12,
  "fields": [ { "field": "f0", "value": "Texto" } ]
}
```

- `command`: `play`, `stop`, `update` (muda os campos sem reanimar) ou `next`.
- `layer`: 1 a 20. A 1 fica mais atrás.
- `relpath`: caminho dentro de `ASSETS/templates`, a começar por `/`.

### `POST /so/api/controller/:command`

Carrega nos botões do controlador que estiver aberto, sobre o item em foco:
`play`, `stop`, `continue`, `next`, `previous`, `first`, `last`, `stop-all`.
Responde `409` se não houver nenhum controlador aberto.

### `POST /so/api/clear`

Pânico: limpa todas as camadas de todas as saídas, de imediato e sem animação.

## Configuração

### `GET /so/api/resolution` · `POST /so/api/resolution`

```json
{ "resolution": "3840x1080" }
```

Aceita `HD`, `4K`, `AUTO` ou `LARGURAxALTURA` (16 a 16384 píxeis por lado).
A resposta é a resolução em vigor: `{ "mode": "3840x1080", "width": 3840, "height": 1080 }`.
As saídas já abertas só mudam ao recarregar.

### `POST /so/api/projects/:project/templates`

```json
{ "relpath": "/smartoverlay/oraculo-de-exemplo/index.html" }
```

Adiciona o template ao projeto, ou atualiza a definição se já lá estiver
(`"action": "added"` ou `"updated"`). Os itens que já existem nos rundowns
guardam a sua cópia dos campos e não mudam.

## Para o módulo do Companion

- **Feedback dos botões**: consultar `GET /so/api/state` de segundo a segundo e
  comparar `layers[].itemId` e `layers[].layer`.
- **Botão por item**: `GET .../rundowns/:rundown` dá os ids, as descrições e os
  textos para legendar os botões; `POST .../items/:id/play|stop` executa.
- **Botões genéricos** (play/stop/seguinte no item em foco): `POST /so/api/controller/:command`.
- **Pânico**: `POST /so/api/clear`.

## API v1 herdada

Os endpoints `/api/v1/...` do SPX-GC que funcionavam continuam a funcionar,
para integrações já feitas. Os restantes respondem `501`. Lista em `/api/v1`.
