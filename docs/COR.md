# Cor, gama e UHD

Desde a 0.8.0 cada saída escolhe a norma de cor e a gama do sinal que sai. As cenas não mudam: são sempre desenhadas em Rec. 709, como o operador as vê no Studio, e a conversão faz-se no último passo, à saída.

## As normas

| `color` | O que sai |
|---|---|
| `rec709` | O sinal como está. É o normal e o único que não converte nada |
| `rec2020` | As mesmas cores nas primárias de Rec. 2020, que é uma gama de cores mais larga. As cores não ficam mais vivas: ficam as mesmas, escritas para um ecrã de gama larga |
| `pq` | HDR SMPTE ST 2084. O branco do grafismo fica em 203 nits (BT.2408), nas primárias de Rec. 2020 |
| `hlg` | HDR ARIB STD-B67 (BT.2100). O branco do grafismo fica a cerca de 75 % do sinal (BT.2408), nas primárias de Rec. 2020 |

Com `pq` e `hlg` o grafismo não rouba a cena ao vídeo HDR: o branco fica no nível de "branco de referência" e não no máximo do ecrã.

## A gama

| `range` | O que é |
|---|---|
| `full` | 0 a 255, o normal |
| `legal` | 16 a 235: o preto em 16 e o branco em 235. É o que a maioria dos misturadores e conversores de broadcast espera por SDI |

A gama aplica-se ao fill e ao key. No `fill+key` o alfa fica sempre em gama completa. O key nunca leva norma de cor: só a gama.

## Onde se escolhe

- No **Studio**, na página Saídas: cada ecrã tem a sua norma e a sua gama ao lado do sinal (Nada, Fill, Fill straight, Key), e a placa SDI tem "Norma de cor" e "Gama do sinal". A norma só se pode escolher onde há cor para converter (num ecrã com Key não aparece ativa).
- Na **API**: `color` e `range` em `POST /api/outputs`, ver [`API.md`](API.md). O estado e `GET /api/outputs` dizem o que cada saída está a fazer.

Mudar a norma de uma saída não mexe nas outras: um ecrã pode sair em Rec. 709 e outro em HLG ao mesmo tempo, do mesmo programa.

## O que a conversão aproxima

- A mistura das camadas continua a ser feita em valores de sinal (não em luz linear), como em SDR. A conversão faz-se depois, sobre o resultado. Nas bordas translúcidas (um degradé de sombra, o contorno suave de um texto) o resultado difere ligeiramente do que daria uma mistura em luz linear.
- Nas saídas premultiplied converte-se o sinal já multiplicado pelo alfa, que é o que o misturador soma sobre o fundo. Nas saídas "straight" converte-se a cor antes de multiplicar.
- O Rec. 2020 e o HDR convertem o grafismo SDR para o HDR de forma neutra: o branco em 203 nits. Isto não é um mapeamento de tons para um vídeo HDR: serve para pôr grafismo SDR sobre um programa HDR.

A mesma matemática existe em C++ no núcleo, com valores conhecidos das normas (o branco em PQ é 0,5807; em HLG, cerca de 0,75), e o teste do render compara o shader com ela pixel a pixel.

## HDR e 10 bits na placa SDI

O motor envia 8 bits por canal para a placa e não marca o sinal como HDR. Em PQ ou HLG isto funciona, mas os degradés suaves podem mostrar degraus, e o monitor ou misturador tem de estar ajustado à mão à norma. O Studio avisa disto quando se escolhe HDR numa placa SDI. O envio a 10 bits e os metadados HDR da placa ficam para quando houver uma placa que os faça e permita validá-los: a DeckLink Duo 2 não os faz com keyer.

## UHD

A tabela de formatos tem agora `2160p25`, `2160p2997`, `2160p30`, `2160p50`, `2160p5994` e `2160p60` (3840×2160). Na placa DeckLink correspondem aos modos 4K. A placa só lista os formatos que faz com keyer, por isso na Duo 2 e na Quad 2 não aparecem; numa 4K Extreme 12G ou 8K Pro aparecem.

O motor compõe no tamanho dado por `--width` e `--height` (3840×2160 para UHD a sério). Com o motor a 1080p, uma saída UHD é um ajuste sem deformar: fica nítido, mas sem mais detalhe do que o 1080p.

O UHD e o HDR não foram validados em placa: não há uma que os faça à mão. A lista abaixo serve para quando houver.

## Osciloscópios

A página Saídas do Studio tem um painel com três instrumentos que medem o programa (a cada meio segundo, só enquanto a página está à vista):

- **Forma de onda**: o brilho de cada coluna do frame, de 0 a 100 %. Serve para ver onde estão o branco e o preto do grafismo.
- **Parada RGB**: a forma de onda de cada canal, lado a lado. Serve para ver se uma cor está certa.
- **Vectorscópio**: o matiz e a saturação de cada pixel, com as marcas das primárias e secundárias.

Medem o programa a compor, antes da norma de cor e da gama das saídas, e onde não há grafismo o sinal é preto (0 %). O mesmo está em `GET /api/scope.png`, ver [`API.md`](API.md).

## Para validar numa placa que faça UHD ou HDR

1. Abrir uma saída `2160p50` com o motor a 3840×2160; confirmar imagem estável e sem frames perdidos.
2. Com `range` `legal`, medir num monitor de formas de onda: o preto do grafismo em 16 e o branco em 235.
3. Com `pq` e `hlg`, comparar o branco do grafismo com o branco de um vídeo HDR de referência.
4. Com `rec2020`, comparar o vermelho, verde e azul puros com a mesma imagem em Rec. 709: devem parecer as mesmas cores no monitor, cada um na sua norma.
