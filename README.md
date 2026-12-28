<p align="center">
  <img src="studio/resources/logo.png" width="96" alt="Smart CG Pro">
</p>

<h1 align="center">Smart CG Pro</h1>

<p align="center">
  Gerador de caracteres para emissões ao vivo: oráculos, marcadores e outros grafismos, com saída em fill e key.
</p>

<p align="center">
  <img alt="Versão 0.10.0" src="https://img.shields.io/badge/vers%C3%A3o-0.10.0-3FC1F2">
  <img alt="Licença MIT" src="https://img.shields.io/badge/licen%C3%A7a-MIT-3DA639">
  <img alt="Windows 10 e 11, 64 bits" src="https://img.shields.io/badge/Windows-10%20%7C%2011%20(64%20bits)-0078D4">
  <img alt="Último commit" src="https://img.shields.io/github/last-commit/sharillas/Smart-CG-Pro?label=%C3%BAltimo%20commit&color=4A453F">
</p>

<p align="center">
  <img alt="C++20" src="https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white">
  <img alt="Direct3D 11" src="https://img.shields.io/badge/Direct3D-11-107C10">
  <img alt="HLSL" src="https://img.shields.io/badge/HLSL-shaders-5C2D91">
  <img alt="Qt 6.8" src="https://img.shields.io/badge/Qt-6.8-41CD52?logo=qt&logoColor=white">
  <img alt="CMake" src="https://img.shields.io/badge/CMake-3.24%2B-064F8C?logo=cmake&logoColor=white">
  <img alt="PowerShell" src="https://img.shields.io/badge/PowerShell-testes-5391FE?logo=powershell&logoColor=white">
  <img alt="Inno Setup" src="https://img.shields.io/badge/Inno%20Setup-instalador-264B99">
</p>

---

É um programa nativo para Windows, escrito em C++ com Direct3D 11 e Qt. Não usa HTML nem tecnologia web: o motor de grafismo é próprio, feito para dar sinal a um misturador de vídeo.

![A janela de operação: Antevisão e Programa lado a lado, o alinhamento, o item escolhido e o que está no ar](docs/imagens/studio-operar.png)

## Fill e key

Cada saída mostra a cor (fill) ou o recorte (key) do mesmo programa, para o misturador juntar os dois sobre a imagem da emissão.

| Fill | Key |
|---|---|
| ![Saída fill](docs/imagens/saida-fill.png) | ![Saída key](docs/imagens/saida-key.png) |

## O que já faz

- **Janela de operação**: um alinhamento de itens preparados, Antevisão e Programa lado a lado, e o teclado a comandar tudo (Espaço põe no ar, F1 a F12 para o que entra e sai fora da ordem).
- **Biblioteca de presets**: 44 oráculos, marcadores e avisos já desenhados, metade deles animados elemento a elemento (linhas que abrem, blocos em cascata, textos que sobem), para escolher em "Nova" e adaptar; os teus presets ficam numa pasta à parte ([`docs/PRESETS.md`](docs/PRESETS.md)).
- **Editor de cenas**: desenhar um oráculo ou um marcador no Studio, com texto, formas e imagens, campos para o operador e animações de entrada e de saída. O palco é desenhado pelo motor: o que se vê no editor é o que sai.
- **20 camadas**, cada uma com entrada, permanência e saída animadas.
- **Cenas em JSON**: retângulos, elipses, imagens (PNG, JPG, BMP, TIFF e SVG) e texto que se aperta para caber, com campos que o operador preenche: ver [`docs/CENAS.md`](docs/CENAS.md).
- **Composição na placa gráfica**, com alfa premultiplied e 16 bits por canal; texto com DirectWrite.
- **Saídas pela placa gráfica** (Intel, AMD ou NVIDIA): fill, fill straight ou key em cada ecrã, em ecrã inteiro.
- **Saída SDI com Fill & Key** por placas Blackmagic DeckLink, com o keyer da placa: fill e key saem do mesmo frame, sempre alinhados. Em 1080p, 1080i (com campos reais) e 720p. *Escrita e testada com uma placa simulada; por validar com uma placa verdadeira: ver [`docs/VALIDACAO-DECKLINK.md`](docs/VALIDACAO-DECKLINK.md).*
- **Grafismos pesados sem soluços**: as imagens e os textos preparam-se fora do fio de render, por isso uma cena com imagens grandes entra sem a saída perder frames.
- **API local** (REST e WebSocket) para o Studio, o Companion ou qualquer outro programa: ver [`docs/API.md`](docs/API.md).
- **Ligações de fora**: OSC, RossTalk e tally TSL UMD 3.1 comandam o alinhamento sem o Studio. Tudo desligado até o pedires, e só na própria máquina: ver [`docs/LIGACOES.md`](docs/LIGACOES.md).
- **Fontes de dados**: ficheiros CSV e JSON e endereços http(s), incluindo uma folha do Google publicada como CSV. Escreve `{{placar.casa}}` num campo e o que está no ar acompanha a folha, sem repetir a animação: ver [`docs/FONTES.md`](docs/FONTES.md).
- **Módulo do Companion** próprio, para os botões do Stream Deck, em [`ferramentas/companion-module-smartcg/`](ferramentas/companion-module-smartcg).
- **Guarda** que relança o motor se ele cair, com os grafismos de volta ao ar sem animação de entrada e o alinhamento na mesma posição.
- **Instalador** com tudo o que o programa precisa.

- **MOS e entrada SDI**: o motor fala MOS com um sistema de redação (ENPS, iNEWS…) e preenche alinhamentos sem pôr nada no ar; e uma entrada DeckLink serve de fundo ao Programa e à Antevisão nos monitores: ver [`docs/MOS.md`](docs/MOS.md).
- **Cor por saída**: cada ecrã e cada placa SDI escolhe a norma (Rec. 709, Rec. 2020, HLG ou PQ) e a gama (completa ou legal), e o Studio tem forma de onda, parada RGB e vectorscópio do programa: ver [`docs/COR.md`](docs/COR.md).
- **Vídeo nos oráculos**: stingers, fundos animados e sequências com alfa, em HAP ou em sequências PNG, TGA e TIFF; o ProRes e outros formatos convertem-se uma vez ao importar: ver [`docs/VIDEO.md`](docs/VIDEO.md).
- **Do Illustrator**: um script exporta o documento aberto para uma cena, com as camadas em SVG e as camadas `#nome` em campos de texto: ver [`docs/ILLUSTRATOR.md`](docs/ILLUSTRATOR.md).

A seguir vem o áudio dos vídeos. As saídas SDI por placas AJA ficam para quando houver uma placa para as validar.

## Saída SDI

Com uma placa DeckLink com keyer (a de referência é a **DeckLink Duo 2**) e o controlador **Desktop Video** da Blackmagic instalado, a página Saídas do Studio mostra a secção "Placa SDI": escolhe-se a placa, o formato e o keyer.

| Keyer | O que faz | Cabos na Duo 2 |
|---|---|---|
| Externo | Fill e key em dois conectores, para o misturador | SDI 1 = key, SDI 2 = fill |
| Interno | A placa sobrepõe o grafismo ao sinal que lhe entra, sem misturador | Entra no SDI 1, sai no SDI 2 |

Com uma placa SDI ativa é ela que marca o ritmo do motor. A secção mostra se a referência está presa e quantos frames se atrasaram ou perderam.

O Smart CG Pro não distribui nada da Blackmagic: o controlador instala-se à parte, a partir do sítio do fabricante.

## Os três programas

| Programa | O que faz |
|---|---|
| `smartcg.exe` | Studio: a janela do operador |
| `smartcg-engine.exe` | Motor: camadas, composição, saídas e API |
| `smartcg-guard.exe` | Guarda: relança o motor se ele cair |

O motor corre separado do Studio. Se o Studio fechar por engano ou falhar, o que está no ar continua no ar.

## O Studio

**Operar**: a janela de trabalho num evento, descrita em [Operar um evento](#operar-um-evento).

**Editor**: onde se desenham as cenas, descrito em [Desenhar uma cena](#desenhar-uma-cena).

![Página Editor](docs/imagens/studio-editor.png)

**Saídas**: o sinal de cada ecrã e a placa SDI.

![Página Saídas](docs/imagens/studio-saidas.png)

**Sistema**: a placa gráfica, os frames por segundo e o tempo de render.

![Página Sistema](docs/imagens/studio-sistema.png)

## Usar

1. Em **Saídas**, escolha o sinal de cada ecrã (Fill, Fill straight ou Key) e carregue em "Aplicar saídas". Num ecrã que não é o principal, a saída ocupa o ecrã inteiro.
2. Em **Operar**, prepare o alinhamento e opere-o, como se descreve a seguir.

Na primeira vez, o Studio cria a pasta de trabalho em `Documentos\Smart CG Pro` com uma cena de exemplo e o projeto "Evento". Cada cena é uma pasta dentro de `cenas\`, com um `scene.json`: faz-se no **Editor**, e o formato está em [`docs/CENAS.md`](docs/CENAS.md).

### Desenhar uma cena

Em **Editor**, "Nova" (por cima do palco) abre os presets, com miniaturas e categorias, ou uma cena em branco ([`docs/PRESETS.md`](docs/PRESETS.md)); "Cenas" abre a lista das que existem com a resolução da saída. Os botões "+ Texto", "+ Retângulo", "+ Elipse" e "+ Imagem" juntam elementos; no palco, clicar escolhe, arrastar move e as pegas mudam o tamanho. As setas movem 1 px (10 com Shift) e Delete apaga.

![Janela Nova cena, com os presets](docs/imagens/studio-presets.png)

| Painel | O que se acerta |
|---|---|
| Propriedades | Posição, tamanho, cor, cantos e opacidade; num texto, o tipo de letra, o tamanho, o peso, o alinhamento, a largura máxima e o campo a que está ligado |
| Animação | A entrada e a saída do elemento escolhido, ou da cena inteira se não houver nenhum escolhido: aparecer, deslizar ou revelar, com duração, atraso e curva |
| Cena e campos | O nome, a resolução, a camada, e os **campos**: o que o operador preenche em cada item |

Um texto **ligado a um campo** mostra o que o operador escrever nesse campo. Com **largura máxima**, um nome comprido aperta-se até caber em vez de sair da barra. "▶ Entrada" e "▶ Saída" passam as animações no palco.

"Gravar" (Ctrl+S) grava a cena; Ctrl+Z e Ctrl+Y anulam e refazem. Editar não mexe no que está no ar nem na Antevisão: uma cena gravada vale para os itens que entrarem a seguir. As imagens são copiadas para a pasta da cena.

### Operar um evento

**Preparar.** "Adicionar item" cria um item a partir de uma cena; os campos escrevem-se no painel Item e a Antevisão acompanha o que se escreve. Ctrl+D duplica o item e leva o cursor ao primeiro campo: é o caminho rápido para fazer uma série de oráculos. Tudo fica gravado sozinho.

**Operar.** O item escolhido no alinhamento é o da Antevisão. Espaço põe-no no ar e a Antevisão passa ao seguinte.

| Tecla | O que faz |
|---|---|
| Espaço | Põe no ar o item da Antevisão e avança |
| Shift+Espaço | Tira do ar o último item que entrou |
| F1 a F12 | Põe ou tira o item a que a tecla foi atribuída, sem mexer na Antevisão |
| Esc | Limpa tudo de imediato. Dentro de um campo de texto só sai do campo |
| ↑ ↓ | Muda o item da Antevisão |
| Enter | Vai para o primeiro campo do item; num campo, passa ao seguinte |
| Ctrl+Enter | Leva para o ar o texto corrigido de um item que está no ar, sem repetir a animação |
| Ctrl+1 a Ctrl+4 | Mudar de página: Operar, Editor, Saídas, Sistema (os ícones da faixa à esquerda) |
| Ctrl+F | Pesquisar no alinhamento |
| Ctrl+N, Ctrl+D | Adicionar e duplicar |
| Delete, Ctrl+Z | Remover e repor o último removido |
| Alt+↑ Alt+↓ | Mudar a ordem (ou arrastar) |

Dentro de um campo de texto, o Espaço, o Delete e o Ctrl+Z são do texto.

Cada item pode ter uma **tecla** (F1 a F12), para o que entra e sai fora da ordem, como um marcador, e um **tempo no ar**, ao fim do qual sai sozinho. Os dois monitores têm **margens de segurança** (ação a 3,5 % e grafismo a 5 %, EBU R 95) e fundo em **xadrez** ou preto.

O botão do canto superior esquerdo abre os **projetos**: um projeto é um evento e tem um ou mais alinhamentos, por exemplo um por dia. Apagar move para a pasta `lixo\` da pasta de trabalho; nada é destruído.

### Comandar por API

```powershell
# Pôr o oráculo no ar
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:5700/api/playout -ContentType "application/json" `
  -Body '{"command":"play","scene":"oraculo-de-exemplo","fields":{"f0":"João Ferreira","f1":"Realizador"}}'

# Tirá-lo do ar
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:5700/api/playout -ContentType "application/json" `
  -Body '{"command":"stop","layer":10}'

# Operar o alinhamento: pôr no ar o item da antevisão e avançar, como o Espaço
Invoke-RestMethod -Method Post -Uri http://127.0.0.1:5700/api/rundown -ContentType "application/json" -Body '{"command":"take"}'
```

O alinhamento vive no motor, por isso estas rotas funcionam com ou sem o Studio aberto.

A API só escuta em `127.0.0.1`.

## Instalar

O instalador (`SmartCGPro-0.10.0-setup.exe`) faz-se com `scripts\package.bat`. Instala para o utilizador atual, sem pedir administrador, e traz o Qt e o runtime de C++.

Precisa do Windows 10 (22H2) ou 11, de 64 bits, e de uma placa gráfica com Direct3D 11.

## Compilar

Precisa do Visual Studio 2022 Build Tools (C++), do Windows SDK e do Qt 6.8 (com `qtwebsockets`). Os caminhos estão em `scripts\env.bat`.

```
scripts\build.bat      compila para build\
scripts\test.bat       compila e corre todos os testes
scripts\package.bat    faz o instalador em dist\ (precisa do Inno Setup 6)
```

Para compilar com saída SDI é preciso o **SDK DeckLink** da Blackmagic, que não faz parte deste repositório: descarrega-se em [blackmagicdesign.com/developer](https://www.blackmagicdesign.com/developer) e indica-se a pasta `Win\include` na variável `SMARTCG_DECKLINK_SDK`. Sem o SDK tudo compila na mesma; o programa fica sem saídas SDI e diz porquê.

A biblioteca `core` não depende do Windows e compila em Linux:

```
cmake -S . -B build-core -DSMARTCG_CORE_ONLY=ON
cmake --build build-core
ctest --test-dir build-core
```

## Pastas

| Pasta | Conteúdo |
|---|---|
| `core/` | Cenas, camadas, comandos e protocolo (sem Windows nem Qt) |
| `render/` | Composição Direct3D 11, texto, imagens e o passo de fill e key |
| `outputs/` | Saídas: ecrã, placa SDI DeckLink e relógio interno |
| `engine/` | O motor: ciclo de frames, API e diário do que está no ar |
| `guard/` | A guarda |
| `studio/` | O Studio |
| `exemplos/` | Cenas de exemplo |
| `ferramentas/companion-module-smartcg/` | Módulo do Bitfocus Companion (Node), para o Stream Deck |
| `tests/e2e/` | Testes de ponta a ponta |
| `installer/` | Instalador (Inno Setup) |
| `docs/` | Requisitos, desenho do motor, API, formato das cenas e decisões |
| `prototipo/` | A primeira versão, em Electron, guardada como referência |

## Caminho

| Fase | O que traz | Estado |
|---|---|---|
| 0 e 1 | Motor nativo, primeiro oráculo, fill e key pela placa gráfica, Studio, instalador | Feito |
| 2 | Saída SDI com Blackmagic DeckLink (Fill & Key pelo keyer da placa) | Feito, por validar com a placa |
| 3 | Saída SDI com AJA | Adiada: faz-se quando houver uma placa AJA para a validar |
| 4 | Janela de operação completa (alinhamento, antevisão e programa) | Feito |
| 5 | Editor de cenas, com PNG e SVG, e ligação ao Illustrator | Feito (0.5.0); o script do Illustrator por validar num Illustrator |
| 6 | Fontes de dados, Companion, OSC, RossTalk e tally | Feito (0.6.0); o módulo do Companion por validar num Companion real |
| 7 | Vídeo para oráculos animados (HAP, sequências de imagens, importação de ProRes e outros); o áudio fica para depois | Feito e validado na placa DeckLink (0.7.0) |
| 8 | Cor e UHD: norma de cor (Rec. 709, Rec. 2020, HLG, PQ) e gama legal por saída, formatos 2160p, osciloscópios | Feito (0.8.0); o HDR e o UHD por validar com uma placa que os faça |
| 9 | Integrações: MOS e antevisão sobre uma entrada SDI (o Bluefish fica adiado) | Feito (0.9.0); o MOS por validar num NCS real e a entrada SDI por validar na placa |
| 10 | Animação em ciclo (`segments.loop`) e texto que corre (`marquee`), com dois presets novos | Feito (0.10.0) |

O desenho está em [`docs/DESENHO-MOTOR-NATIVO.md`](docs/DESENHO-MOTOR-NATIVO.md) e, para a saída SDI, em [`docs/DESENHO-FASE-2-SDI-DECKLINK.md`](docs/DESENHO-FASE-2-SDI-DECKLINK.md). Os requisitos estão em [`docs/REQUISITOS.md`](docs/REQUISITOS.md). O que se decidiu pelo caminho, com as limitações conhecidas, está em [`docs/DECISOES-FASES-0-1.md`](docs/DECISOES-FASES-0-1.md), [`docs/DECISOES-FASE-2.md`](docs/DECISOES-FASE-2.md), [`docs/DECISOES-FASE-4.md`](docs/DECISOES-FASE-4.md) e [`docs/DECISOES-FASE-5.md`](docs/DECISOES-FASE-5.md). O desenho da janela de operação está em [`docs/DESENHO-FASE-4-OPERAR.md`](docs/DESENHO-FASE-4-OPERAR.md), e a lista para a ensaiar em [`docs/VALIDACAO-OPERAR.md`](docs/VALIDACAO-OPERAR.md). O do editor está em [`docs/DESENHO-FASE-5-EDITOR.md`](docs/DESENHO-FASE-5-EDITOR.md), com a lista em [`docs/VALIDACAO-EDITOR.md`](docs/VALIDACAO-EDITOR.md). As ligações de fora (OSC, RossTalk, tally) estão em [`docs/LIGACOES.md`](docs/LIGACOES.md), as fontes de dados em [`docs/FONTES.md`](docs/FONTES.md), o desenho da fase 6 em [`docs/DESENHO-FASE-6.md`](docs/DESENHO-FASE-6.md), com as decisões e os limites em [`docs/DECISOES-FASE-6.md`](docs/DECISOES-FASE-6.md), e o vídeo em [`docs/VIDEO.md`](docs/VIDEO.md), com as decisões da fase 7 em [`docs/DECISOES-FASE-7.md`](docs/DECISOES-FASE-7.md). A cor e o UHD estão em [`docs/COR.md`](docs/COR.md), com o desenho em [`docs/DESENHO-FASE-8.md`](docs/DESENHO-FASE-8.md) e as decisões em [`docs/DECISOES-FASE-8.md`](docs/DECISOES-FASE-8.md). O MOS e a entrada SDI estão em [`docs/MOS.md`](docs/MOS.md), com o desenho em [`docs/DESENHO-FASE-9.md`](docs/DESENHO-FASE-9.md) e as decisões em [`docs/DECISOES-FASE-9.md`](docs/DECISOES-FASE-9.md).

## Licença

MIT. Ver [`LICENSE`](LICENSE). As licenças do software de terceiros estão em [`installer/LICENCAS-TERCEIROS.txt`](installer/LICENCAS-TERCEIROS.txt).
