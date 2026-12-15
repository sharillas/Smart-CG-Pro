# Fase 8: cor e UHD

Versão 0.8.0. O que traz: a norma de cor de cada saída (Rec. 709, Rec. 2020, HLG, PQ), o limite legal do sinal, os formatos UHD (2160p) na tabela de saídas e os osciloscópios (forma de onda, parada RGB e vectorscópio) para ver o programa.

## O ponto de partida

A composição faz-se num alvo `R16G16B16A16_FLOAT` com alfa premultiplied, em valores de sinal (a cena é desenhada em sRGB/Rec. 709, como o operador a vê). O passo de saída (`output_ps.hlsl`) escolhe só o conteúdo (fill, key, fill+key, antevisão) e escreve BGRA de 8 bits. Não há norma de cor, nem limite legal, nem formatos acima de 1080p. A placa do utilizador (DeckLink Duo 2) faz 1080p a 8 bits sem HDR; os formatos UHD e o HDR não se podem ensaiar nela.

## O que fica decidido

1. **O conteúdo é SDR Rec. 709.** As cenas não mudam. Cada saída escolhe a norma do sinal que sai (`color`):
   - `rec709` (por omissão): o sinal passa como está.
   - `rec2020`: o sinal SDR é posto nas primárias de Rec. 2020 (matriz 709 para 2020, em luz linear) com a mesma curva de gama 2,4.
   - `pq` (SMPTE ST 2084): o branco do grafismo (1,0) fica em 203 nits (BT.2408) e o sinal sai em primárias 2020 com a curva PQ.
   - `hlg` (ARIB STD-B67, BT.2100): o branco do grafismo fica a 75 % do sinal HLG (BT.2408), em primárias 2020.
2. **Limite legal (`range`).** `full` (por omissão): 0 a 255. `legal`: 16 a 235 (o preto em 16 e o branco em 235), para misturadores e conversores que esperam o sinal com margens. Aplica-se ao fill e ao key; no `fill+key` o alfa fica em gama total.
3. **A conversão é um passo único no shader de saída**, depois de voltar a dividir pela alfa nos conteúdos "straight" (as curvas não são lineares). Nos conteúdos premultiplied converte-se o sinal já multiplicado, que é o que o misturador soma sobre o fundo: a aproximação é a de todos os motores com mistura no domínio do sinal, e as bordas translúcidas ficam ligeiramente diferentes do que ficariam com mistura em luz linear. Documentado.
4. **A mesma matemática existe em C++ no núcleo** (`color.h`), como referência testada com valores conhecidos da norma; o teste do render compara o shader com ela, píxel a píxel.
5. **UHD.** A tabela de formatos ganha 2160p25, 2997, 30, 50, 5994 e 60, e o DeckLink os modos 4K correspondentes. A placa só mostra os que suporta, por isso na Duo 2 não aparecem. O motor compõe no tamanho de `--width`/`--height` (3840x2160 para UHD verdadeiro); com um motor a 1080p a saída UHD é um ajuste sem deformar (nítido, mas sem mais detalhe).
6. **HDR e 10 bits na placa.** A saída continua a empacotar BGRA de 8 bits. Com `pq` ou `hlg` em 8 bits há bandas visíveis em degradés: o Studio avisa o operador na secção da placa SDI (o motor aceita o pedido e não o recusa, porque um misturador já ajustado a HDR pode precisar dele mesmo assim). O empacotamento a 10 bits e os metadados HDR da placa ficam para quando houver uma placa que os faça (não há validação possível na Duo 2).
7. **Osciloscópios.** `GET /api/scope.png?mode=waveform|parade|vector&width=` devolve uma imagem do programa: forma de onda de luma, parada RGB ou vectorscópio, com a escala de 0 a 100 %. Calculados no processador sobre o frame do programa já lido para as imagens do monitor, fora do fio do ar. O Studio mostra-os na página das saídas.

## Abordagens consideradas

- **Aplicar a conversão na composição** (em luz linear, a 16 bits): mais correto nas bordas, mas obriga a refazer o texto, as imagens e o vídeo em luz linear e muda o aspeto de todas as cenas existentes. Rejeitada para esta fase.
- **Um passo no shader de saída** (escolhida): muda só o sinal que sai, as cenas ficam iguais, e cada saída tem a sua norma (uma SDR e outra HDR ao mesmo tempo).
- **Uma tabela de cores 3D** (LUT) carregada de um ficheiro: flexível, fica para depois; não resolve a validação das normas.

## Ordem de trabalho

1. Núcleo: `color.h` (normas, matriz, curvas, limite legal) e `scope.h` (forma de onda, parada, vectorscópio).
2. Render: o passo de saída com norma de cor e limite legal; teste contra a referência do núcleo.
3. Saídas: `color` e `range` nas saídas de ecrã e SDI; formatos UHD e modos 4K do DeckLink.
4. Motor: `color` e `range` na configuração e em `/api/outputs`; `/api/scope.png`.
5. Studio: norma e limite por saída, aviso de HDR a 8 bits; osciloscópios.
6. Documentação, teste de ponta a ponta, versão 0.8.0, revisão, envio.
