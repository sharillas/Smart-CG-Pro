# Decisões das fases 0 e 1

Registo do que se decidiu ao implementar as fases 0 e 1, onde o plano era omisso ou estava errado, do que a revisão final encontrou, e do que ficou por fazer. O desenho está em `DESENHO-MOTOR-NATIVO.md`.

## Decisões que mudam o que o programa faz

| Decisão | Porquê | Se estiver errada |
|---|---|---|
| Fechar o motor a pedido (pelo Studio ou por `/api/shutdown`) limpa o diário do que estava no ar. Só depois de uma falha é que o motor repõe os grafismos. | Quem fecha de propósito tira do ar; sem isto, um oráculo antigo voltava sozinho no arranque seguinte. | Quem contava reabrir e ter tudo como estava tem de pôr no ar outra vez. |
| O servidor HTTP da API é próprio (`core/http.*`, `engine/src/http_server.*`), em vez do Qt HTTP Server. | O Qt HTTP Server só existe com licença GPLv3 ou comercial; o projeto é MIT e usa o Qt por LGPL. | Mais código nosso para manter; serve um pedido por ligação. |
| A API recusa pedidos vindos de páginas web de fora da máquina (403) e corpos que não sejam JSON (415). | Uma página aberta num navegador no PC do CG podia limpar o programa ou fechar o motor. | Uma ferramenta feita em página web alojada noutro sítio não consegue comandar o motor. |
| `update` junta os campos do pedido aos que já estavam. | Mudar só o nome não pode repor o cargo da cena. | Para apagar um campo é preciso mandá-lo vazio. |
| Um campo tem no máximo 2000 bytes e um pedido 64 campos. | Um texto desmedido parava o render enquanto era desenhado. | Textos muito longos (rodapés) têm de ser partidos. |
| Uma camada cuja preparação falha no render sai do ar e fica no registo. | A alternativa era uma camada invisível presa. | Um `update` impossível tira o grafismo do ar. |
| O id de uma cena é o nome da pasta; o `id` dentro do `scene.json` é ignorado. | O diário e a API encontram a cena pela pasta. | Copiar uma pasta muda o id, como se espera. |
| Os ecrãs contam-se a partir de 1, pela ordem do nome do dispositivo. O estado diz o ecrã de cada saída (`display`). | O plano não fixava a numeração; o Studio precisa de saber o que está ativo. | Ver "Por fazer": as saídas gravadas deviam guardar também o nome do dispositivo. |
| No ecrã, o ritmo dos frames vem do próprio ecrã (um frame em fila). Só com a janela tapada ou minimizada é que o relógio do sistema marca o passo, por instantes marcados. | Medido: com o temporizador a marcar o passo o programa corria a 58,9 fps num ecrã de 60 Hz; agora corre a 60,0. | — |
| O motor fecha com o código 4 se o render estiver 3 s sem produzir frames, e a guarda relança-o. | Um render parado com o processo vivo deixava a saída congelada sem ninguém dar por isso. | Uma cena que demore mais de 3 s a preparar provoca um relançamento. |
| A guarda e o motor pedem ao Windows para não mostrar caixas de erro, e a guarda passa ao motor as suas saídas-padrão. | Um motor com uma caixa de erro aberta não sai e não é relançado. | — |
| Fechar o Studio com grafismos no ar pede confirmação. | Fechar fecha o motor e as saídas. | Mais um clique ao fechar. |
| O instalador é por utilizador (não pede administrador) e leva os textos da LGPLv3 e da GPLv3 do Qt. | O plano não fixava; assim instala-se sem privilégios. | Para todos os utilizadores escolhe-se essa opção ao instalar. |
| O desenho de texto é feito uma vez no arranque. | O primeiro texto custa mais (fontes); assim o primeiro grafismo não atrasa um frame. | Só cobre a fonte por omissão: ver a limitação abaixo. |
| Em SDR a mistura das camadas faz-se com os valores de vídeo, não em luz linear. | Igual ao Illustrator e ao misturador. | A luz linear entra com o HDR. |
| O xadrez da antevisão acompanha o tamanho da imagem. | A miniatura do Studio fica com o aspeto do programa. | — |

## Decisões de construção

- Repositório git local com um commit inicial em `main` (o protótipo como estava) e o trabalho no ramo `fases-0-1`.
- `.gitattributes`: texto em LF no repositório; `.bat` em CRLF.
- Os alvos com Qt compilam com `QT_NO_KEYWORDS` (o núcleo tem `LayerStack::slots()`); `small` não se usa como nome (é uma macro do Windows).
- O núcleo ganhou, além do plano: `Track::keys()`, `easingName()`, `isValidSceneId()`, `quoteWindowsArgument()`, `StallDetector`, o leitor de HTTP, `EngineStatus::adapter`, `OutputInfo::display`, `kExitGpuLost`, `kExitStalled`.
- O render ganhou: `encodePng`, `loadPngRaw`, `decodeImage`, `narrow`; os shaders partilham `quad_common.hlsli`.
- As saídas ganharam: `enableDpiAwareness()`, `rateForRefresh()`, `IOutput::displayIndex()`, `DisplayOutput::window()` e `timerPacedFrames()`.
- O motor ganhou: `FrameLoop::journal()`, `stateVersion()`, `framesDelivered()`; `SceneLibrary::checkImages()`; `output_factory`; as portas são ocupadas antes de se tocar na gráfica.
- O Studio ganhou: `--workspace` e `--port`; `EngineClient::outputsApplied()`; em `--screenshot` só fecha o motor que ele próprio lançou.
- Testes: os ficheiros de ajuda chamam-se `render_helpers.h` e `engine_helpers.h`; o contador de alocações é partilhado por todos os testes; correções a testes do plano que não compilavam ou dependiam do relógio (lambda com `std::string`, `find_if` sobre um temporário, espera ativa de 70 ms, `QJsonObject` constante).
- As referências de imagem (`texto-nome.png`, `oraculo-permanencia.png`) foram revistas à vista antes de aceites.
- Sem teste automático, verificados à mão: a supressão das caixas de erro, o arranque a quente do texto, a ligação do detetor de render parado e a pré-seleção da página Saídas.

## Limitações conhecidas

1. **As imagens e os textos de uma cena são preparados no fio de render**, depois de o pedido ser aceite. Cenas só com texto e retângulos entram sem perder frames (medido). Uma cena com uma imagem grande, ou com uma fonte ainda não usada, pode congelar a saída durante um ou mais frames ao entrar. O remédio é preparar noutro fio e entregar as texturas prontas com o comando; fica para o início da fase 2, antes do SDI.
2. **Fill e key em dois ecrãs não têm sincronismo garantido ao frame**: a placa gráfica não o promete. É para isso que servem as placas SDI (fase 2).
3. **O instalador não está assinado**: o Windows SmartScreen avisa ao instalar.
4. **Não há mira (padrão de teste)**: vem com o SDI.

## Por fazer (pequenas coisas)

- A imagem do programa para o Studio ocupa o fio da API durante 2 frames por pedido; um "Pôr no ar" pode esperar 2 ou 3 frames com o Studio aberto.
- `definicoes.json` guarda o número do ecrã e não o nome do dispositivo: tirar um monitor entre sessões pode trocar fill e key.
- A gravação do diário não é repetida se falhar, e há uma janela de 50 ms.
- Um conteúdo que faça rebentar o motor é reposto em cada relançamento, até a guarda desistir.
- Com a gráfica perdida, alguns pedidos esperam pelo tempo limite antes de o motor sair.
- O registo escreve em disco a partir do fio de render; o ficheiro fica com a data do arranque.
- Uma saída perdida não recupera sozinha quando o monitor volta, e o aviso só aparece na página Saídas.
- A saída que marca o ritmo é a primeira da lista: uma janela no ecrã principal pode marcar o ritmo de uma saída a 50 Hz.
- `renderMs` é tempo de CPU, suavizado.
- Texto centrado ou à direita cortado aos 8192 px fica fora do sítio; o raio dos cantos e a opacidade das animações não são limitados; os fades de um grupo fazem-se nó a nó.
- Alguns testes dependem do relógio (fps e tempo de render em WARP; zero frames perdidos no teste de ponta a ponta).
- Instalar por cima com um motor órfão a correr; a desinstalação fecha todas as instâncias.
- Com o motor em baixo, o Studio só mostra "Motor desligado", sem botão para o relançar.
- O número de camadas (20) está repetido em quatro sítios.
- O WebSocket não verifica a origem (só dá o estado, não aceita comandos).
