# Fase 7: vídeo e áudio

Estado: desenho decidido pelo autor com autonomia total (as escolhas estão marcadas como "decisão"). Versão alvo: 0.7.0.

## Para quê

Pôr no ar, dentro de uma cena, vídeo com alfa (um stinger, uma mosca animada, um fundo em loop) e o som que o acompanha, com o mesmo rigor de tempo dos grafismos: cada frame de vídeo sai no frame de saída certo e o som segue o mesmo relógio, para nunca se desencontrarem.

O requisito vem de [`REQUISITOS.md`](REQUISITOS.md): ProRes 4444, DNxHR 444, HAP Alpha, Animation e sequências PNG/TGA; áudio PCM embebido no SDI.

## Objetivos

- Um novo elemento de cena, `video`, com HAP (incluindo HAP Alpha e HAP Q) e sequências PNG e TGA, tocados dentro do motor sem dependências.
- Áudio WAV (PCM 16, 24 ou 32 bits, ou float) ligado ao vídeo, misturado no motor e entregue como áudio embebido à saída SDI.
- Qualquer outro vídeo (ProRes 4444, DNxHR 444, Animation, H.264…) entra por uma importação que o converte uma vez para HAP Alpha mais WAV.
- Loops sem falha, paragem no último frame e a mesma cena a funcionar em qualquer formato de saída.

## Não objetivos

- Descodificar ProRes, DNxHR, H.264 e afins em tempo real. A razão está em "Abordagens".
- Vídeo em direto de uma entrada SDI (fase 9).
- Transições stinger com troca de cena no ponto de corte. Um stinger toca-se como um vídeo numa camada; a troca do que está por baixo é manual.
- HAP Q Alpha (dois planos), vídeo de 10 bits e áudio com mais de 8 canais.

## Anti-objetivo

Uma cena que toca bem no ensaio e falha no ar. Por isso o tempo real só usa o que se pode preparar antes: tudo o que um vídeo precisa (ficheiro aberto, primeiros frames lidos, áudio carregado) está pronto antes de a camada entrar, no mesmo sítio onde hoje se preparam as imagens e os textos.

## Abordagens

1. **FFmpeg dentro do motor** (libavcodec em DLL). Lê tudo, mas traz uma dependência grande e licenciada à parte, um descodificador de software no caminho do render (ProRes 4444 a 1080p50 gasta vários núcleos), e um ficheiro estragado pode deitar abaixo o motor.
2. **FFmpeg como programa à parte, em tempo real** (um processo que cospe frames). Isola as falhas, mas um loop recomeça o processo e deixa uma falha visível, e um pipe a 1080p50 move 400 MB/s.
3. **Tempo real nativo só com formatos feitos para isso, e importação para o resto.** HAP guarda blocos que a placa gráfica lê diretamente: o motor só descomprime a camada Snappy e entrega a textura, quase sem CPU, com acesso aleatório (loops e cortes exatos). Os outros formatos convertem-se uma vez, com o FFmpeg como programa à parte, para HAP Alpha mais WAV.

**Decisão: a abordagem 3.** É a única em que o caminho do ar é pequeno, determinista e testável sem placa, e é o fluxo que o autor já usa no Smart Encoder (HAP mais um WAV à parte). O custo é aceite e fica dito: ProRes 4444 e DNxHR 444 não se tocam diretamente; passam por uma conversão que tem perdas (HAP Alpha é DXT5, com blocos de 4x4) e que demora. Quem quiser a qualidade original usa uma sequência PNG ou TGA, que o motor também toca.

## O elemento `video`

```json
{ "id": "stinger", "kind": "video", "file": "assets/stinger.mov", "x": 0, "y": 0, "width": 1920, "height": 1080,
  "loop": false, "end": "hold", "volume": 1.0, "fps": 50 }
```

| Chave | Valor |
|---|---|
| `file` | Um `.mov` HAP, ou uma pasta de imagens (sequência PNG ou TGA: `assets/seq/`), ou um ficheiro de uma sequência (`frame_0001.png`) |
| `loop` | `true` recomeça no fim (sem falha); por omissão `false` |
| `end` | Sem loop: `"hold"` fica no último frame, `"hide"` desaparece. Por omissão `"hold"` |
| `volume` | De 0 a 1 (por omissão 1); sem áudio ligado, não conta |
| `fps` | Só nas sequências: a cadência (por omissão 25). Num `.mov` vem do ficheiro |
| `audio` | O WAV do vídeo; por omissão procura-se `<nome do vídeo>.wav` ao lado |

O vídeo começa quando a camada entra (início do segmento `in`) e acompanha o relógio da saída: o frame mostrado é sempre calculado a partir do número do frame de saída, nunca do relógio da parede. Se a máquina se atrasar, o vídeo salta frames como a saída os salta, e o som segue a mesma conta, por isso nunca se desencontram. Um vídeo `16:9` numa saída de outro tamanho ajusta-se como as imagens.

HAP Alpha tem alfa direto (não premultiplicado); o motor multiplica-o no desenho, como faz com as sequências PNG e TGA.

## Áudio

- O motor mantém um misturador de 48 kHz estéreo (decisão: 2 canais; mais canais ficam para depois). Cada camada com áudio tem uma fonte; a soma sai em blocos do tamanho exato de um frame de vídeo (1920 amostras a 25 fps, e a cadência 1602/1601 a 29,97), que é o que garante o sincronismo.
- Um WAV com outra taxa converte-se para 48 kHz ao carregar (interpolação linear: decisão, o áudio de um grafismo é curto e não é música). Mono passa a estéreo.
- A saída SDI com DeckLink recebe esses blocos como áudio embebido (modo contínuo, 48 kHz, 16 bits, 2 canais). As saídas por placa gráfica não têm áudio; há uma saída de monitorização opcional pelo dispositivo de áudio do Windows (WASAPI, partilhado) para ouvir sem uma placa SDI.
- `GET /api/audio` e `POST /api/audio` (volume geral, silenciar) e a página Sistema mostram o estado.

## Importação

`POST /api/media` com `{"scene": "id", "file": "C:/videos/stinger.mov"}` converte o ficheiro para `<cena>/media/<nome>.mov` (HAP Alpha, com o tamanho de origem; a versão 0.7.0 não extrai áudio), pela linha de comandos do `ffmpeg.exe` que vem com o instalador (ou que estiver no `PATH`). Corre num fio à parte, mostra o estado em `GET /api/media` e nunca bloqueia o ar. O Studio ganha o botão «+ Vídeo» no editor, que junta o elemento quando a conversão acaba.

O `ffmpeg.exe` vai no instalador mas não no repositório: uma versão LGPL, sem GPL, que o `scripts\package.bat` junta ao pacote a partir da pasta indicada em `SMARTCG_FFMPEG_DIR`, com a sua licença junto. O motor não o carrega nem liga a ele: só o lança como programa.

## Ordem de trabalho

1. Núcleo: o elemento `video` no formato das cenas e a sua validação.
2. Núcleo: leitor de sequências (nomes, TGA nativo; PNG pelo desenho que já lê imagens) e leitor de HAP (MOV mínimo, Snappy, blocos).
3. Núcleo: leitor de WAV, conversão para 48 kHz estéreo e o misturador com blocos por frame.
4. Render: o vídeo no preparador de camadas e no compositor (texturas BC1/BC3, YCoCg do HAP Q, alfa direto).
5. Motor: o relógio do vídeo e do áudio ligados ao ciclo de frames; áudio na saída DeckLink e monitorização WASAPI.
6. Importação com FFmpeg e rotas `/api/media` e `/api/audio`.
7. Studio: o elemento `video` no editor, importar, e o estado do áudio na página Sistema.
8. Documentação, teste de ponta a ponta, versão 0.7.0, revisão, fusão e envio.

## O que fica por validar

- Sincronismo de áudio e vídeo medido numa saída SDI verdadeira, e o áudio embebido numa DeckLink real (os testes usam a placa simulada).
- Desempenho de HAP a 4K em máquinas reais.
- A conversão de ficheiros reais de produção (ProRes 4444 e DNxHR 444 de várias origens).
