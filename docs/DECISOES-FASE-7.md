# Fase 7: decisões e limites

O que ficou decidido ao fechar a fase 7 (versão 0.7.0), e o que ainda não está provado.

## Decisões

- **Oráculos animados, não um leitor.** A fase serve stingers, fundos e sequências com alfa. Os oráculos em HTML ficaram de fora: o produto não usa tecnologia web.
- **Só o que é leve toca no ar:** HAP (Hap1, Hap Alpha, Hap Q, Snappy, blocos) e sequências PNG, TGA e TIFF. O resto converte-se uma vez para HAP Alpha. Assim o motor não precisa de descodificadores pesados e o fio de render nunca espera por descompressão.
- **O frame vem do tempo de saída**, não do relógio: a idade da camada (`LayerSlot.age`) conta desde que a cena foi tomada e não se reinicia entre entrada, permanência e saída.
- **O `ffmpeg` é um programa à parte**, lançado pelo motor, LGPL, fora do repositório; o `scripts\package.bat` junta-o ao instalador a partir de `SMARTCG_FFMPEG_DIR`, com a sua licença. Uma tarefa de cada vez, num fio próprio, com limite de 30 minutos.
- **Falha sem derrubar o ar.** Um ficheiro de vídeo que falte ou não se leia deixa o elemento invisível e a cena no ar; o erro aparece ao carregar.
- **O áudio ficou para depois.** Não há som nos vídeos nesta versão (decisão de âmbito: o oráculo animado não precisa dele e o relógio de áudio da SDI é um risco à parte).
- **A importação é por cena** (`POST /api/media` leva o id da cena), para os ficheiros viverem com a cena e esta poder ser copiada ou arquivada inteira.

## Limites conhecidos

- A conversão para HAP Alpha tem perdas; para qualidade total, sequências TGA, PNG ou TIFF.
- Sem áudio, sem controlo de velocidade nem marcadores de tempo dentro do vídeo.
- Uma sequência de imagens grande ocupa disco (sem compressão de vídeo) e lê-se frame a frame do disco: use um disco rápido.
- Sem `ffmpeg` junto ao motor não se importam ProRes, DNxHR, H.264…; o HAP e as sequências funcionam.

## Validado em equipamento

O utilizador ensaiou, depois de fechar a fase (15 de dezembro de 2026):

- A saída SDI com vídeo em movimento numa placa DeckLink.
- Vários vídeos HAP em simultâneo.
- A importação com o `ffmpeg` LGPL do instalador.
- Stingers reais, que ficaram bem.

## Por validar

- Desempenho de muitos vídeos HAP em camadas diferentes em 1080p50 durante horas seguidas.
- Stingers de ProRes 4444 e DNxHR 444 de outros programas de edição, além dos já ensaiados.
