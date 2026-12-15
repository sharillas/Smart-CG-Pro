# Vídeo nos oráculos

O Smart CG Pro não é um leitor de vídeo: o vídeo serve para oráculos animados, como stingers, fundos em movimento, sequências de entrada e saída. Um elemento `video` entra numa cena como qualquer outro, com transparência, e sai na placa gráfica e na SDI com fill & key.

## O que se toca em tempo real

| Formato | Como se usa |
|---|---|
| **HAP** (Hap1, Hap Alpha, Hap Q), num `.mov` | Copia-se para `media/` da cena e toca como está. É o formato recomendado: descomprime-se na própria placa gráfica. |
| **Sequência de imagens** PNG, TGA ou TIFF | Uma pasta com os ficheiros numerados (`f_000.png`, `f_001.png`…), em `media/<nome>/`. Sem perdas e com alfa; a cadência é a do elemento (`fps`, por omissão 25). |

Tudo o resto (ProRes, DNxHR, H.264, GIF, MP4, MKV, AVI, MXF, WebM) **importa-se uma vez** para HAP Alpha. A conversão tem perdas: se precisar de qualidade sem perdas, exporte uma sequência TGA, PNG ou TIFF do programa de edição.

## Como juntar um vídeo

No editor, **+ Vídeo** e escolha o ficheiro (ou o primeiro de uma sequência).

- Um HAP ou uma sequência é copiado para a pasta `media/` da cena e o elemento junta-se logo.
- Qualquer outro vídeo é convertido pelo motor (`POST /api/media`); o Studio avisa e junta o elemento quando a conversão acaba. Pode continuar a trabalhar entretanto, e converte-se um vídeo de cada vez.

O `ffmpeg.exe` faz a conversão. O instalador traz uma versão LGPL ao lado do motor; sem ele, o motor procura-o em `SMARTCG_FFMPEG` e no `PATH`. Sem `ffmpeg` o HAP e as sequências continuam a funcionar.

## Propriedades do elemento

- **Repetir em ciclo** (`loop`): volta ao primeiro frame no fim.
- **No fim** (`end`): sem ciclo, fica no último frame (`hold`) ou desaparece (`hide`).
- **Cadência** (`fps`): só nas sequências; um `.mov` traz a sua.
- **Largura e altura**: vazias, o elemento tem o tamanho do vídeo.

## O tempo do vídeo

O vídeo começa quando o grafismo entra no ar e conta em frames de saída, nunca pelo relógio do computador: a 50 fps de saída, 25 frames por segundo de vídeo mostram cada frame duas vezes, sem saltos. Passar da entrada à permanência e à saída não o reinicia. Voltar a pôr a cena no ar, sim.

## Limites desta versão

- **Sem áudio.** O som dos vídeos (misturador, áudio embebido na SDI, monitorização) fica para uma versão seguinte; o `ffmpeg` importa só a imagem.
- Os formatos HAP com a variante de 16 bits ou outros compressores além do Snappy não se tocam; o motor diz qual é o problema ao carregar a cena.
- A conversão para HAP Alpha tem perdas.
- Ensaiado numa placa DeckLink, com vários HAP em simultâneo e com a importação pelo `ffmpeg` do instalador; o que falta validar está em [`DECISOES-FASE-7.md`](DECISOES-FASE-7.md).
