# Requisitos — CG profissional para broadcast

O que o **Smart CG Pro** (nome final do produto) tem de ser: um Character Generator fiável numa
régie, numa unidade móvel ou num evento ao vivo de alta exigência, com saída
SDI Fill & Key. Não é uma aplicação web: é um programa Windows com instalador
e, se possível, todas as dependências embutidas.

Esta página guarda a lista de requisitos e, para cada um, o ponto em que
estamos (versão 0.2.0). **Sim** = já faz. **Parte** = faz uma parte.
**Não** = por fazer.

## Decisões fechadas

- Logótipo: **A · Terço inferior**, em ciano (`#3FC1F2`).
- Janela do operador: **design 3 · Antevisão e programa**, em ciano.
- Instalador Windows com as dependências embutidas.
- Motor de render nativo, de raiz (ver abaixo).
- Nome do produto: **Smart CG Pro**.
- Base técnica: C++ com Direct3D 11 e interface em Qt. O desenho está em
  `docs/DESENHO-MOTOR-NATIVO.md`.

## Decisão do motor de render: nativo, de raiz

Decidido a 2026-12-06: **motor de render nativo** (C++ com DirectX e as SDK
das placas), sem HTML. Placas disponíveis para testes: Blackmagic DeckLink e
AJA Corvid/Kona.

Os outros caminhos ficaram de fora: manter o render HTML e sair em SDI pelo
CasparCG Server (mais rápido, mas preso a 8 bits SDR e a um programa GPLv3 à
parte), ou fazer as duas coisas por fases.

O que isto implica:

- A versão 0.2.0 (aplicação Electron, motor vindo do SPX-GC, grafismos e
  editor em HTML) passa a ser o **protótipo**: serve de referência funcional,
  mas o seu código não entra no motor novo.
- Os templates HTML feitos para SPX ou CasparCG deixam de ser compatíveis. O
  editor passa a gravar um formato de cena próprio.
- Aproveita-se o que não é código de render: o modelo de projeto e rundown, o
  desenho da API (`docs/API.md`), o formato do editor (`project.json`), o
  logótipo e o design 3.
- A coluna "Hoje" das tabelas abaixo descreve o protótipo. No motor nativo
  tudo começa em "Não".
- Qualquer saída SDI só se valida com uma placa e um misturador reais.

## 1. Saída de vídeo, hardware e sincronismo

| Requisito | Hoje | O que falta |
|---|---|---|
| Placas SDI por SDK nativo: Blackmagic DeckLink (Duo 2, Quad 2, 8K Pro), AJA Corvid/Kona, Bluefish444 | Não | A saída é uma janela num ecrã ou uma fonte de browser. Precisa de um módulo de saída nativo, ou do CasparCG |
| Saída também pelas saídas da placa gráfica (Intel, AMD ou NVIDIA), e render a funcionar nas três marcas | Parte | O protótipo já sai em ecrã inteiro num ecrã ligado à gráfica. No motor nativo obriga a uma API de render comum às três marcas (Direct3D). Fill e key em duas saídas da gráfica não têm a garantia de sincronismo de uma placa SDI |
| Fill & Key sincronizados no mesmo frame | Não | Vem com a saída SDI. Nem todas as placas dão fill e key sincronizados: depende do modelo |
| Alfa premultiplied ou straight, comutável | Não | Opção do módulo de saída |
| Genlock (Black Burst, Tri-Level) com ajuste de fase H/V | Não | Vem da referência da placa, exposta pela SDK |
| Rec. 709, Rec. 2020, HLG, PQ | Parte | Feito no motor nativo, por saída (ver [`COR.md`](COR.md)); a placa recebe 8 bits, sem metadados HDR, por validar em placa que o faça |
| Legalizer (16–235 / 64–940) | Parte | Gama legal de 8 bits (16–235) por saída, feita; a de 10 bits (64–940) vem com os 10 bits |
| 1080i50, 1080i59.94, 1080p50, 1080p59.94, 2160p50, 2160p59.94 | Parte | 1080 feito e validado na DeckLink; 2160 está na tabela e nos modos 4K da placa, por validar com uma placa que os faça |

## 2. Motor de render e grafismo em tempo real

| Requisito | Hoje | O que falta |
|---|---|---|
| Pipeline GPU de baixa latência, textura direta para a placa (1–2 frames) | Não | Só com motor nativo. A entrega direta da GPU à placa SDI depende da marca e da gama da gráfica; onde não existir faz-se por cópia, a confirmar em cada combinação |
| Tipografia: anti-aliasing, kerning, sombras, contornos, máscaras | Parte | O HTML dá tudo isto, mas o editor ainda só expõe fonte, peso, tamanho e cor |
| Auto-squeeze / quebra de linha em nomes compridos | Não | Editor e runtime dos grafismos |
| Vídeo com alfa: ProRes 4444, DNxHR 444, HAP Alpha, Animation, sequências PNG/TGA | Não | O Chromium não os lê. Motor nativo (HAP e sequências direto; ProRes e DNxHR convertidos para HAP ao importar) ou CasparCG |
| Composições animadas com In → Loop → Out | Parte | Templates HTML/Lottie de terceiros funcionam; o editor só tem entrada e saída |
| Várias camadas em simultâneo (mosca, ticker, oráculo, stinger) | Sim | 20 camadas |
| Update/Replace inteligente (back-to-back) | Não | Hoje o update troca o texto sem animação |

**No Smart CG Pro nativo (versão 0.10.0)**: a composição é na placa gráfica,
com 20 camadas; o texto tem anti-aliasing e kerning do DirectWrite, e
aperta-se para caber numa largura máxima (auto-squeeze, sem quebra de linha).
Sombras, contornos e máscaras ainda não existem; o vídeo com alfa (HAP e sequências PNG, TGA e TIFF; ProRes e DNxHR importam-se para HAP) está feito, sem áudio: ver [`VIDEO.md`](VIDEO.md).

## 3. Dados dinâmicos e automação

| Requisito | Hoje | O que falta |
|---|---|---|
| Fontes externas: CSV, JSON, XML, Google Sheets, SQL, RSS, com polling ou websockets | Parte | CSV, JSON, endereços http(s) e folhas do Google publicadas como CSV, com atualização contínua do que está no ar (fase 6). Faltam XML, SQL, RSS e WebSocket como fonte |
| RossTalk, GPI, Tally | Parte | RossTalk (`GPI` e `CC`) e tally TSL UMD 3.1 por rede (fase 6). Falta a leitura de contactos GPI físicos, que precisa de hardware |
| OSC | Sim | Embutido, com endereços `/smartcg/…` e ligações do operador (fase 6) |
| WebSocket / REST API (Companion, Stream Deck) | Sim | REST e WebSocket com o estado em tempo real, e módulo do Companion próprio (fase 6) |
| MOS (ENPS, iNEWS, Octopus) | Sim | Feito na fase 9 (0.9.0), por validar num NCS real: ver [`MOS.md`](MOS.md) |

**No Smart CG Pro nativo (versão 0.6.0)**: OSC, RossTalk e tally comandam o
alinhamento ([`LIGACOES.md`](LIGACOES.md)); ficheiros e endereços preenchem os
campos com `{{fonte.caminho}}` e o ar acompanha-os ([`FONTES.md`](FONTES.md));
e o módulo do Companion está em `ferramentas/companion-module-smartcg/`.

## 4. Interface de operação

| Requisito | Hoje | O que falta |
|---|---|---|
| Rundown com atalhos (F1–F12, Espaço, Esc), pesquisa e edição rápida de campos | Parte | Há rundown, Espaço, Esc, setas e edição de campos; faltam F1–F12 e pesquisa |
| Antevisão e Programa lado a lado | Parte | O controlador tem uma pré-visualização pequena do item; falta o Programa ao lado. É o design 3 escolhido |
| Margens Title Safe / Action Safe e fundo em xadrez | Parte | O xadrez existe no editor; as margens não |
| Antevisão sobre um sinal de vídeo de entrada (SDI) | Sim | Feito na fase 9 (0.9.0), por validar na placa: fundo dos monitores do Studio |
| Áudio PCM embebido no SDI (stingers) | Não | Vem com a saída SDI |

**No Smart CG Pro nativo (versão 0.6.0)** as três primeiras linhas estão feitas:
alinhamento com Espaço, Esc e F1 a F12, pesquisa e edição rápida dos campos;
Antevisão e Programa lado a lado; margens de segurança da EBU R 95 e fundo em
xadrez. A antevisão sobre uma entrada SDI veio na fase 9 (por validar na
placa); o áudio embebido continua por fazer.

## 5. Estabilidade, telemetria e fail-safe

| Requisito | Hoje | O que falta |
|---|---|---|
| Motor isolado da interface | Parte | O motor de controlo corre à parte e reinicia sozinho; o render da saída ainda é uma janela da aplicação |
| Indicadores: FPS, frames perdidos, genlock, GPU | Não | Vêm do módulo de saída |
| Watchdog com restauro do que estava no ar | Parte | O motor reinicia e sabe o que estava em cada camada, mas não o repõe |
| Instalador Windows com dependências embutidas | Não | Hoje arranca com `npm start` |
