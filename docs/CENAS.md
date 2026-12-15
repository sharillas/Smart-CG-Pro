# O formato das cenas

Uma cena é uma pasta dentro de `cenas\`, na pasta de trabalho, com um
`scene.json` e, se tiver imagens, uma pasta `assets\`. O nome da pasta é o
`id` da cena.

O editor do Studio escreve este ficheiro; também se pode escrever à mão ou
por outro programa. O motor valida a cena quando a lê e diz onde está o erro
(`nodes[2].fill: cor inválida…`).

```json
{
  "format": "smartcg.scene",
  "version": 1,
  "id": "oraculo",
  "name": "Oráculo",
  "width": 1920,
  "height": 1080,
  "defaultLayer": 10,
  "fields": [
    { "id": "f0", "title": "Nome", "type": "text", "default": "Maria Lopes" }
  ],
  "nodes": [
    { "id": "barra", "kind": "rect", "x": 120, "y": 820, "width": 1100, "height": 170, "radius": 18, "fill": "#12355B" },
    { "id": "nome", "kind": "text", "x": 170, "y": 845, "field": "f0", "text": "Maria Lopes",
      "fontFamily": "Arial", "fontSize": 64, "fontWeight": 700, "color": "#FFFFFF", "maxWidth": 1000 }
  ],
  "segments": {
    "in":  { "duration": 0.4, "tracks": [
      { "node": "*", "property": "opacity", "keys": [ { "t": 0, "v": 0 }, { "t": 0.4, "v": 1, "ease": "easeOut" } ] } ] },
    "out": { "duration": 0.4, "tracks": [
      { "node": "*", "property": "opacity", "keys": [ { "t": 0, "v": 1 }, { "t": 0.4, "v": 0, "ease": "easeIn" } ] } ] }
  }
}
```

## A cena

| Chave | Valor |
|---|---|
| `format`, `version` | Sempre `"smartcg.scene"` e `1` |
| `id` | O nome da pasta: letras minúsculas, algarismos e hífenes |
| `name` | O nome que se vê no Studio |
| `width`, `height` | O tamanho em que a cena foi desenhada, de 16 a 16384. Numa saída de outro tamanho a cena ajusta-se inteira, centrada |
| `defaultLayer` | A camada (1 a 20) em que entra se quem a põe no ar não disser outra |

## Campos

O que o operador preenche em cada item. Cada campo tem `id` (único na cena),
`title` (o que se vê no painel do item), `type` (só existe `"text"`) e
`default` (o texto com que um item novo começa).

## Elementos (`nodes`)

A ordem da lista é a ordem de desenho: o último fica por cima. Todos têm:

| Chave | Valor |
|---|---|
| `id` | Único na cena |
| `kind` | `"rect"`, `"ellipse"`, `"image"`, `"video"` ou `"text"` |
| `name` | O nome na lista de elementos do editor (opcional) |
| `visible` | `false` esconde o elemento sem o apagar |
| `x`, `y` | A posição, em píxeis da cena |
| `opacity` | De 0 a 1 (por omissão 1) |

Conforme o tipo:

| Tipo | Chaves |
|---|---|
| `rect` | `width`, `height`, `fill` (cor), `radius` (cantos redondos) |
| `ellipse` | `width`, `height`, `fill` |
| `image` | `file`, o caminho dentro da pasta da cena (`"assets/logo.png"`); `width` e `height`, ou nada para o tamanho da imagem. PNG, JPG, BMP, TIFF e SVG (o SVG desenha-se ao tamanho a que a cena sai, sem perder nitidez; o texto de um SVG não é desenhado: o Illustrator exporta-o em contornos) |
| `video` | `file`, o caminho dentro da pasta da cena de um HAP (`"media/stinger.mov"`) ou de uma pasta com uma sequência de imagens PNG, TGA ou TIFF (`"media/fumo"`); `width` e `height`, ou nada para o tamanho do vídeo; `loop` (repete em ciclo, por omissão não); `end`, o que faz ao chegar ao fim sem ciclo: `"hold"` (fica no último frame, por omissão) ou `"hide"` (desaparece); `fps`, só para sequências (por omissão 25). O vídeo conta o tempo desde que o grafismo entra no ar: ver [`VIDEO.md`](VIDEO.md) |
| `text` | `text`; `field`, o campo de onde vem o texto; `fontFamily`, `fontSize`, `fontWeight` (100 a 900), `color`; `align` (`"left"`, `"center"`, `"right"`: de que lado do `x` o texto fica); `maxWidth` |

As cores escrevem-se `"#RRGGBB"` ou `"#RRGGBBAA"`.

Um texto com `field` mostra o que o operador escreveu nesse campo; se quem
põe a cena no ar não der valor ao campo, mostra o seu próprio `text`. O
editor mantém o `text` igual ao `default` do campo. Com
`maxWidth`, um texto mais largo do que esse valor aperta-se na horizontal até
caber: um nome comprido não sai da barra.

## Animação (`segments`)

Há dois segmentos, `in` (a entrada) e `out` (a saída), cada um com a sua
`duration` em segundos e as suas pistas (`tracks`). Entre os dois, o grafismo
fica em permanência tal como está desenhado.

Uma pista anima uma propriedade de um elemento (`"node": "*"` é a cena
inteira) entre chaves. Cada chave tem o instante `t`, o valor `v` e a curva
`ease` com que se chega a ela: `"linear"`, `"easeIn"`, `"easeOut"`,
`"easeInOut"` ou `"hold"` (salta para o valor nesse instante). Os tempos das
chaves têm de ser crescentes.

| Propriedade | O que faz |
|---|---|
| `opacity` | Multiplica a opacidade (0 a 1) |
| `offsetX`, `offsetY` | Desloca, em píxeis da cena |
| `scale` | Escala em torno do centro da cena |
| `clipLeft`, `clipRight`, `clipTop`, `clipBottom` | A fração (0 a 1) do elemento escondida desse lado. Animar `clipRight` de 1 para 0 revela o elemento da esquerda para a direita |

## O que o editor guarda para si

O editor guarda em `editor`, na cena e em cada elemento, a animação escolhida
da lista (`{"preset":"from-bottom","duration":0.4,"delay":0,"ease":"easeOut","distance":80}`
para `in` e para `out`), e escreve as pistas a partir daí. O motor ignora
`editor`: só lê `segments`.

Uma cena escrita à mão não tem `editor`. Ao abri-la, o editor reconhece as
animações que correspondem às da sua lista; as outras ficam como "feita à
mão" e não lhes mexe.
