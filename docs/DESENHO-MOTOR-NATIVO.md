# Smart CG Pro — desenho do motor nativo

Estado: **proposta, por aprovar**. Data: 2026-12-06.

## Para que serve

Um Character Generator para broadcast e eventos ao vivo: oráculos, marcadores,
moscas, tickers e stingers, com saída SDI Fill & Key e pelas saídas da placa
gráfica. Tem de ser fiável numa régie ou numa unidade móvel, onde um frame
perdido ou um grafismo errado no ar não são aceitáveis.

A lista completa de requisitos está em `docs/REQUISITOS.md`. Este documento
diz como se constrói.

## Objetivos

- Motor de render próprio, nativo, sem HTML nem tecnologia web.
- Saída SDI Fill & Key por SDK nativa (Blackmagic DeckLink e AJA; Bluefish
  mais tarde) e saída pela placa gráfica (Intel, AMD ou NVIDIA).
- Zero frames perdidos em operação normal, com contadores à vista.
- A interface nunca consegue fazer cair o sinal: o motor é um processo à parte.
- Editor próprio de grafismos (PNG, SVG, texto, animação), com ligação ao
  Illustrator.
- Controlo externo: API para o Companion, e depois OSC, RossTalk e Tally.
- Instalador Windows com tudo embutido, exceto os drivers das placas SDI.
- Código aberto, licença MIT.

## Fora do âmbito

- Compatibilidade com templates HTML (SPX, CasparCG, Loopic). Fica no protótipo.
- Depender do CasparCG ou de qualquer outro motor de playout.
- macOS e Linux. O motor assenta em Direct3D.
- Gráficos 3D. As cenas são 2D em camadas.

## O que tornaria isto um falhanço

- Fill e key desalinhados, nem que seja por um frame.
- Frames perdidos que o operador não vê assinalados.
- A interface bloquear ou cair e o sinal ir atrás.
- Texto com contornos pretos ou brancos no misturador (alfa mal tratado).

## Restrições

- Windows 10 (22H2) ou 11, 64 bits. Placa gráfica com Direct3D 11.
- C++20, Visual Studio 2022 (MSVC), CMake e Ninja, Qt 6 na versão LTS atual.
- Orçamento por frame: a 50p há 20 ms; o render de um frame tem de ficar
  abaixo de metade, para haver folga. Mede-se e mostra-se no Studio.
- A API só responde na própria máquina, até o operador a abrir à rede com
  uma chave.

## Caminhos considerados

**Motor de render.** Havia três: manter o render HTML e sair em SDI pelo
CasparCG Server; fazer isso agora e o motor nativo por fases; ou motor nativo
de raiz. Escolhido: **nativo de raiz**. Os outros dois ficavam presos a 8 bits
SDR e a um programa GPLv3 à parte.

**Base técnica.** C++ com Direct3D 11 e interface em Qt; Rust; ou interface em
.NET com motor em C++. Escolhido: **C++, Direct3D 11 e Qt**, porque as SDK da
Blackmagic e da AJA são feitas para C++.

## Decisões de desenho

As duas de cima são tuas. As que se seguem são propostas minhas, com a razão.

| Decisão | Porquê |
|---|---|
| **Direct3D 11**, e não 12 ou Vulkan | Corre igual em Intel, AMD e NVIDIA, e liga diretamente ao Direct2D/DirectWrite para o texto. O 12 e o Vulkan dão mais controlo que não nos faz falta em 2D e custam muito mais código |
| **Três processos**: motor, Studio e guarda | O motor desenha e sai; o Studio é a interface; a guarda só vigia o motor e relança-o. Nenhum depende de o outro estar vivo |
| **Composição em vírgula flutuante linear de 16 bits, alfa premultiplied** | É o que permite 10 bits e HDR mais tarde sem refazer o motor. A conversão para a norma de saída é o último passo |
| **O relógio é o da saída** | O motor desenha o frame que a placa pede, quando ela o pede. É assim que se garante cadência exata e genlock |
| **Entrelaçado desenhado campo a campo** | 1080i50 são 50 imagens por segundo, não 25: o movimento fica correto |
| **Texto com DirectWrite e Direct2D, anti-aliasing em tons de cinzento** | O anti-aliasing por sub-píxel de cor (ClearType) deixa franjas coloridas sobre fundo transparente; em vídeo usa-se cinzento com posicionamento ao sub-píxel |
| **Cena em JSON**, evoluída do `project.json` do protótipo | Legível, versionável no git, fácil de gerar pelo editor e por scripts |
| **Controlo por WebSocket e REST em JSON**, com o desenho de `docs/API.md` | O Companion e a automação falam isto sem bibliotecas especiais; o WebSocket dá o estado em tempo real |
| **O motor usa Qt só sem interface** (rede, ficheiros, temporizadores) | Evita meia dúzia de bibliotecas avulsas; o Qt já vai no instalador |
| **O núcleo (cena, linha de tempo, camadas) é C++ sem Windows** | Testa-se em qualquer máquina e no CI, sem placa nem GPU |

## Arquitetura

```
 smartcg.exe (Studio, Qt)            smartcg-guard.exe
   Operar · Editor · Dados              vigia e relança o motor
   Saídas · Sistema                              │
        │  WebSocket/REST                        │
        ▼                                        ▼
 ┌──────────────────── smartcg-engine.exe (motor) ────────────────────┐
 │  controlo ─► camadas (20+) ─► compositor D3D11 ─► saídas           │
 │               cada uma com      texto, imagem,     ├ DeckLink F+K   │
 │               In/Loop/Out       forma, vídeo       ├ AJA F+K        │
 │                                                    ├ placa gráfica  │
 │  estado no ar gravado em disco a cada mudança      └ antevisão      │
 └─────────────────────────────────────────────────────────────────────┘
        ▲
 Companion · OSC · RossTalk · Tally · dados externos
```

**Motor.** Sem janela. Prioridade alta. Um fio de render por saída mestre.
Guarda em disco o que está no ar a cada mudança; ao relançar repõe as camadas
já no estado de permanência, sem repetir a animação de entrada.

**Studio.** Qt 6 Widgets com tema próprio (grafite e ciano `#3FC1F2`, logótipo
A). A janela de operação é o design 3: Antevisão e Programa lado a lado,
alinhamento, e o que está no ar por camada. Fechar o Studio de propósito fecha
o motor; se o Studio cair, o motor continua no ar.

**Guarda.** Pequeno, sem dependências. Relança o motor se ele cair e regista
porquê.

### Fios do motor

| Fio | Faz | Nunca faz |
|---|---|---|
| Render e composição | Avança as linhas de tempo, compõe as camadas, prepara fill e key | Ler disco, esperar pela rede ou pela interface, alocar memória |
| Saída (um por placa) | Entrega o frame pronto quando a placa o pede e agenda o seguinte | Desenhar |
| Recursos e dados | Carrega texturas, fontes e vídeo; lê fontes de dados externas | Tocar no que está a ser desenhado |
| Controlo | Recebe comandos (Studio, API, OSC, RossTalk) e prepara o novo estado | Bloquear o render |

O estado das cenas passa entre fios por **instantâneos imutáveis**: o fio de
controlo prepara o estado seguinte à parte e o de render troca para ele no
início de um frame, numa única operação. Uma textura ou fonte só entra numa
cena depois de estar completamente carregada.

### Um frame, do princípio ao fim

Todo o grafismo vive na memória da gráfica; só o frame final desce para a
memória do sistema.

1. Trocar para o instantâneo mais recente.
2. Avançar as linhas de tempo para o instante deste frame.
3. Compor as camadas num alvo `R16G16B16A16_FLOAT`, alfa premultiplied.
4. Passo de saída, num só shader: norma de cor (Rec. 709 ou 2020), legalizer,
   fill (premultiplied ou straight), key (o alfa em tons de cinzento) e
   empacotamento no formato da placa (BGRA de 8 bits, YUV ou RGB de 10 bits).
5. Ler o resultado para um buffer do pool.
6. Entregar à saída, que o agenda na placa.

O texto é desenhado com DirectWrite/Direct2D para uma textura por nó, refeita
só quando o texto ou o estilo mudam. Um atlas MSDF (glifos como campos de
distância) fica como otimização, se a medição mostrar que texto a mudar de
escala em todos os frames pesa.

### Memória e latência

- **Pools pré-alocados** no arranque: 4 a 8 frames por saída SDI, em memória
  fixada (não paginável), para as transferências serem rápidas e previsíveis.
- **Zero alocações no ciclo de frame.** Nas builds de teste, um contador de
  alocações no fio de render faz o teste falhar se alguma acontecer.
- **Profundidade da fila de saída ajustável por saída**: 2 frames para a
  resposta mais rápida a um Take, 4 a 6 para mais folga contra picos da
  gráfica. Por omissão 3. A latência é a profundidade vezes a duração do
  frame, e o Studio mostra-a.

### Cena

Um grafismo é uma pasta com `scene.json` e `assets/`:

- **Nós**: grupo, imagem (PNG, JPG, TGA, SVG), texto, forma (retângulo, elipse,
  caminho), vídeo, máscara.
- **Propriedades animáveis** com keyframes e curvas: posição, escala, rotação,
  opacidade, recorte, cor.
- **Segmentos** da linha de tempo: Entrada, Permanência (pode repetir), Saída,
  e passos intermédios.
- **Campos**: o que o operador preenche (texto, imagem, número), com valor por
  omissão e ligação opcional a uma fonte de dados.
- **Regra de troca**: o que acontece quando o grafismo já está no ar e chega
  outro (trocar só o texto com transição, ou sair e entrar).

Cada cena tem uma resolução de desenho (a do evento). Se a saída for outra,
o motor ajusta-a inteira ao quadro, sem a deformar. Os tempos são em segundos,
para a mesma cena servir a 50 e a 59.94.

### Camadas

Vinte ou mais, da 1 (atrás) à última (à frente). Cada uma é uma máquina de
estados: vazia → entrada → permanência → saída → vazia. A antevisão é um
segundo compositor com as mesmas cenas, que nunca toca nas saídas.

### Saídas

Todas implementam o mesmo contrato: anunciam formatos, pedem frames ao seu
ritmo, reportam frames perdidos e estado da referência.

| Saída | Fill & Key | Notas |
|---|---|---|
| DeckLink | Keyer da placa (um frame com alfa, a placa separa) ou duas saídas emparelhadas, conforme o modelo | Formato de píxel de 8 ou 10 bits conforme o modo |
| AJA | Dois canais a partir do mesmo framebuffer | Biblioteca `libajantv2`, MIT |
| Placa gráfica | Fill e key em duas saídas, ou lado a lado numa só | Sem garantia de sincronismo entre conectores |
| Antevisão | — | Para os monitores do Studio |

**DeckLink, passo a passo.** Reprodução agendada (*scheduled playback*):
enumerar as placas, obter `IDeckLinkOutput`, validar o modo e o formato de
píxel com `DoesSupportVideoMode`, criar os frames uma vez sobre os buffers do
pool, agendar a fila inicial (*preroll*) com `ScheduleVideoFrame` e arrancar
com `StartScheduledPlayback`. Em cada `ScheduledFrameCompleted` contam-se os
frames atrasados, perdidos ou descartados, recicla-se o buffer e agenda-se o
frame seguinte. Antes de arrancar confirma-se que a referência está presa.

O Fill & Key faz-se com `IDeckLinkKeyer`: `Enable(true)` é keying externo,
`Enable(false)` é o interno. Na Duo 2 e na Quad 2, segundo a documentação dos
perfis do SDK, o key sai no primeiro conector do par e o fill no segundo
(SDI 1 e SDI 2). O desenho da fase 2 está em
[DESENHO-FASE-2-SDI-DECKLINK.md](DESENHO-FASE-2-SDI-DECKLINK.md).

**AJA.** Dois conectores SDI alimentados pelo mesmo framebuffer com alfa, um
com a cor e o outro com o key, em AutoCirculate.

### Placas alvo

| Placa | Fill & Key | Limite |
|---|---|---|
| DeckLink Duo 2, Quad 2 | Keyer interno e externo | Até 1080p60, 8 bits, sem HDR |
| DeckLink 4K Extreme 12G | Keyer interno e externo | Até 2160p60, 8 bits, sem HDR |
| DeckLink 8K Pro G2 | Keyer interno e externo | Até 2160p60, 10 bits com alfa, Rec. 2020 e HDR |
| DeckLink SDI 4K | Só keyer interno | Não serve para fill e key separados |
| AJA KONA 5 | Dois keyers, 4 conectores 12G | 2160p60 por um cabo |
| AJA KONA 4, Corvid 44 | Fill e key em dois conectores 3G | 2160p60 só com quatro cabos |

A tabela das DeckLink vem da documentação do SDK da Blackmagic; a das AJA,
da comparação de modelos da AJA e do que outros motores suportam. Nas Duo 2 e
Quad 2 o keyer é de 8 bits: Fill & Key a 10 bits nessas placas obriga a duas
saídas agendadas em sincronia, o que só se confirma com a placa na mão.

Em cada saída: formato (1080i50, 1080i59.94, 1080p50, 1080p59.94, 2160p50,
2160p59.94 e os de 25/29.97), alfa premultiplied ou straight, gama legal ou
total, legalizer, e fase H/V onde a placa a expuser.

## Dados em disco

Uma pasta de trabalho, por omissão em `Documentos\Smart CG Pro`:

```
projetos/<nome>/projeto.json        o que o evento usa
projetos/<nome>/alinhamentos/*.json itens, campos e ordem
cenas/<id>/scene.json + assets/     os grafismos
definicoes.json                     saídas, formatos, atalhos
estado/no-ar.json                   o que está no ar (para o restauro)
registos/                           um ficheiro por dia e por processo
```

Os grafismos feitos no protótipo (`project.json`) importam-se para cenas.

## A lista de desenho que deste: o que entrou e o que difere

Entrou tudo o que diz respeito ao tempo real: os fios do motor, os
instantâneos imutáveis, o alvo de composição em vírgula flutuante, o legalizer
em shader, a separação de fill e key, os pools pré-alocados em memória fixada,
as zero alocações no ciclo de frame, a profundidade de fila ajustável e a
reprodução agendada da DeckLink.

Três pontos ficam diferentes:

- **Interface.** A lista admite C#/WinUI ou HTML local; fica Qt, como
  decidiste, e sem HTML.
- **Keyer da DeckLink.** A lista indica `Enable(false)` para key externo; na
  documentação do SDK o parâmetro chama-se `isExternal`, por isso o externo é
  `Enable(true)`.
- **Texto.** Entre Direct2D/DirectWrite e atlas SDF/MSDF, começa-se pelo
  primeiro, que dá a melhor qualidade em tamanhos pequenos e contornos; o MSDF
  fica como otimização.

## Bibliotecas e licenças

| Peça | Biblioteca | Licença |
|---|---|---|
| Interface e rede | Qt 6 | LGPLv3, ligação dinâmica |
| Texto e 2D | DirectWrite, Direct2D | Windows |
| Imagens | WIC, DirectXTex | Windows, MIT |
| SVG | lunasvg | MIT |
| Vídeo e áudio | FFmpeg, compilação LGPL | LGPL, ligação dinâmica |
| JSON | nlohmann/json | MIT |
| Placas AJA | libajantv2 | MIT |
| Placas Blackmagic | DeckLink SDK | Cabeçalhos com licença permissiva; o SDK só se descarrega da Blackmagic, sob EULA |
| Testes | doctest | MIT |

O SDK da Blackmagic não vai dentro do repositório: descarrega-se no passo de
build. As licenças LGPL obrigam a incluir os avisos e a permitir trocar as
DLL, o que o instalador respeita. Não sou advogado; antes da primeira versão
pública convém rever isto.

Os drivers das placas (Blackmagic Desktop Video, AJA) não podem ir no
instalador: o Smart CG Pro deteta-os e diz o que falta.

## Fases

Cada fase acaba com algo que se pode pôr a funcionar e testar.

| Fase | Entrega | Como se valida |
|---|---|---|
| 0 · Esqueleto | Projeto CMake, os três processos, motor a desenhar uma mira e uma linha de texto numa janela, Studio com o tema a mostrar o estado do motor, instalador | Testes automáticos; arranca no teu PC |
| 1 · Primeiro oráculo | Cena v1 (imagem, texto, retângulo), animação de entrada e saída, 20 camadas, comandos por API, saída em ecrã inteiro pela gráfica com fill e key | Testes de imagem de referência; oráculo no ar num monitor |
| 2 · SDI DeckLink | Saída DeckLink Fill & Key, formatos, alfa, contadores de frames, estado da referência | Com a tua placa e um misturador |
| 3 · SDI AJA | O mesmo em AJA | Com a tua placa |
| 4 · Operar | Janela do design 3, alinhamento, atalhos, pesquisa, edição rápida, margens de segurança, restauro após falha | Ensaio de um alinhamento completo |
| 5 · Editor | Palco, camadas, propriedades, linha de tempo, estilos de texto, auto-ajuste, máscaras, PNG/SVG, script do Illustrator | Recriar um pacote gráfico real |
| 6 · Dados e controlo | Fontes de dados, troca inteligente, módulo do Companion, OSC, RossTalk, Tally | Marcador alimentado por dados |
| 7 · Vídeo e áudio | ProRes 4444, DNxHR, HAP, sequências, stingers com áudio embebido | Stinger com som no misturador |
| 8 · Cor e UHD | Rec. 2020, HLG, PQ, legalizer, 2160p | Com monitor de forma de onda |
| 9 · Integrações | MOS, antevisão sobre entrada SDI, entrega direta GPU→placa, Bluefish | Caso a caso |

O primeiro plano de implementação cobre as fases 0 e 1.

## Testes

- **Núcleo**: testes unitários da linha de tempo, das camadas, das regras de
  troca e do protocolo. Correm em qualquer máquina.
- **Render**: imagens de referência com o rasterizador por software do
  Direct3D (WARP), para darem o mesmo resultado no teu PC e no CI.
- **Saídas SDI**: uma saída simulada com o mesmo contrato, para testar ritmo e
  contagem de frames sem placa. A validação real é contigo, com placa e
  misturador, seguindo uma lista de verificação por fase.

## O que acontece ao protótipo

A versão 0.2.0 (Smart Overlay) fica como está, para referência e para o caso
de precisares dela num evento entretanto. A pasta do projeto passa a chamar-se
`H:\Smart_CG_Pro`; quando a implementação começar, o protótipo vai para a
subpasta `prototipo\`. Não recebe
funcionalidades novas. O logótipo, o design 3, o desenho da API e o formato do
editor passam para o Smart CG Pro.

## Fica para quem implementa

- Bibliotecas concretas de registo e de servidor HTTP dentro do que o Qt dá.
- Estrutura interna das classes do compositor.
- Formato binário da antevisão entre o motor e o Studio (memória partilhada
  primeiro; textura partilhada se a medição o justificar).
- Nomes exatos das mensagens do protocolo, respeitando `docs/API.md`.

## Decidido contigo

- **Pasta**: `H:\Smart_Overlay` passa a `H:\Smart_CG_Pro`.
- **Compilação**: Visual Studio Build Tools, CMake e Qt instalados no H:
  (`H:\DevTools`), porque o C: tem pouco espaço.
- **Placas**: as famílias mais usadas, DeckLink e AJA KONA (tabela acima).

## Por decidir contigo

1. **Aprovação deste desenho.**
2. **A placa de validação**: na fase 2 é preciso uma DeckLink concreta ligada
   a um misturador. Neste PC não há nenhuma.
