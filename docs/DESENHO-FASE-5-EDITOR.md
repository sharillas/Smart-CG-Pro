# Desenho da fase 5: o editor de cenas

Estado: **decidido sem aprovação prévia**, a pedido ("faça tudo por si"). As
decisões que eram tuas estão no fim, para confirmares quando o usares. O que
ficou diferente ao construir está em [`DECISOES-FASE-5.md`](DECISOES-FASE-5.md).
Assenta em [`DESENHO-MOTOR-NATIVO.md`](DESENHO-MOTOR-NATIVO.md).

## Para que serve

Até aqui, um grafismo novo fazia-se a escrever um `scene.json` à mão. Esta
fase entrega o editor: desenhar um oráculo, um marcador ou um rodapé dentro do
Studio, com imagens PNG e SVG, ver o resultado tal como vai para o ar, e
trazer grafismos do Illustrator na resolução do evento.

## Objetivos

1. Criar, duplicar, mudar o nome e apagar cenas sem tocar em ficheiros.
2. Um **palco** que mostra a cena desenhada pelo motor verdadeiro: o que se
   vê no editor é o que sai.
3. Escolher, arrastar e redimensionar os elementos no palco; acertar tudo ao
   píxel num painel de propriedades.
4. Elementos: texto, retângulo, elipse e imagem (PNG, JPG, SVG).
5. **Campos**: dizer que textos o operador preenche, com título e valor por
   omissão.
6. **Auto-ajuste** do texto: um nome comprido aperta-se até caber na largura
   dada, em vez de sair da barra.
7. **Animação** de entrada e de saída por elemento, escolhida de uma lista
   (aparecer, deslizar, crescer, revelar), com duração, atraso e curva; e ver
   a animação no palco.
8. Anular e refazer.
9. **Illustrator**: um script que exporta o documento aberto para uma cena,
   com as imagens na resolução certa e os textos como campos.

## Fora do âmbito

- Linha de tempo com chaves livres: as animações escolhem-se de uma lista. O
  formato da cena já aceita chaves livres; o editor é que ainda não as mostra.
- Passos intermédios (o botão Continuar) e animação em permanência.
- Rotação, sombras desfocadas e contornos no texto.
- Vídeo (fase 7) e ligação de campos a dados (fase 6).
- Texto dentro de um SVG: tem de vir convertido em contornos.
- Editar uma cena em dois Studios ao mesmo tempo.

## O que tornaria isto um falhanço

- O palco mostrar uma coisa e o ar outra.
- Editar uma cena mexer no que está no ar ou na Antevisão de quem opera.
- Perder trabalho: fechar sem gravar tem de avisar; gravar nunca deixa um
  ficheiro a meio.
- Uma cena gravada pelo editor que o motor depois recusa.

## Caminhos considerados

### Quem desenha o palco

| Caminho | A favor | Contra |
|---|---|---|
| **A. O motor** (escolhido): o editor envia a cena em rascunho e o motor desenha-a num terceiro monitor | O palco é exatamente o que vai para o ar; um só código de desenho | Cada alteração é um pedido ao motor; sem motor não se edita |
| B. O Studio, com o seu próprio desenho em Qt | Edita-se sem motor | Dois desenhos que nunca dão igual: fontes, cantos, mistura |

### Como se lê um SVG

| Caminho | A favor | Contra |
|---|---|---|
| **A. Qt SVG no motor** (escolhido) | Já vai no instalador; lê os estilos em CSS que o Illustrator grava; faz filtros e máscaras | O motor passa a usar mais uma biblioteca do Qt; texto em SVG não é desenhado |
| B. Direct2D | Sem bibliotecas novas | Não lê estilos por classes (o que o Illustrator grava por omissão), nem texto, nem filtros |
| C. Converter para PNG ao importar | Motor intocado | A imagem fica presa a uma resolução |

O SVG desenha-se ao tamanho a que vai ser mostrado, por isso fica nítido em
qualquer resolução do evento.

## A cena passa a aceitar

O formato continua a ser `smartcg.scene` versão 1; o que é novo é opcional.

| Novo | Onde | O que faz |
|---|---|---|
| `"kind": "ellipse"` | nó | Uma elipse com `fill` |
| ficheiros `.svg` | nó de imagem | Desenhado ao tamanho do nó |
| `name` | nó | O nome que o editor mostra na lista |
| `visible` | nó | `false` esconde o nó sem o apagar |
| `maxWidth` | nó de texto | Se o texto for mais largo, aperta-se na horizontal até caber |
| `clipLeft`, `clipRight`, `clipTop`, `clipBottom` | propriedades animáveis | Fração (0 a 1) do nó escondida desse lado: é o que faz as animações de revelar |
| `editor` | nó | O que o editor guarda para si (a animação escolhida da lista). O motor ignora |

## O editor no Studio

Uma página nova, **Editor**, entre Operar e Saídas.

```
┌ CENAS ───────┬ PALCO ─────────────────────────────┬ CAMADAS ───────────────┐
│ Oráculo      │  [Entrada ▸ Permanência ▸ Saída]   │ T  Nome          👁     │
│ Marcador     │ ┌────────────────────────────────┐ │ T  Cargo         👁     │
│ Rodapé       │ │                                │ │ ▭  Barra         👁     │
│              │ │   ┌──────────────┐             │ │ [+ Texto][+ Forma][+ Imagem]
│ [Nova]       │ │   │ Maria Lopes  │◄ escolhido  │ ├ PROPRIEDADES ──────────┤
│ [Duplicar]   │ │   └──────────────┘             │ │ X [170] Y [845]        │
│ [Apagar]     │ └────────────────────────────────┘ │ Tipo de letra [Arial ] │
│              │  [▶ Ver animação]  [Margens]       │ Campo [Nome ▾]         │
│              │                                    ├ ANIMAÇÃO ──────────────┤
│              │                       [Gravar]     │ Entrada [Deslizar ↑ ▾] │
└──────────────┴────────────────────────────────────┴────────────────────────┘
```

- **Palco**: clicar escolhe o elemento de cima; arrastar move; as pegas dos
  cantos redimensionam; as setas movem 1 px (10 com Shift). Um texto
  redimensiona-se pela largura máxima.
- **Camadas**: a ordem de desenho, de cima para baixo; arrastar reordena; o
  olho esconde.
- **Propriedades**: posição, tamanho, cor, cantos, opacidade; no texto, tipo
  de letra, tamanho, peso, alinhamento, largura máxima e a que campo está
  ligado.
- **Cena**: nome, resolução, camada por omissão e a lista de campos.
- **Animação**: por elemento (ou para a cena inteira), entrada e saída: tipo,
  duração, atraso, curva.
- **Ver**: três posições (princípio da entrada, permanência, fim da saída) e
  um botão que passa a animação inteira.
- **Gravar** (Ctrl+S) grava a cena; o motor valida-a antes. Sair da página ou
  mudar de cena com alterações por gravar pergunta o que fazer.
- **Anular e refazer**: Ctrl+Z e Ctrl+Y.

Enquanto se edita, quem opera não é afetado: o palco é um terceiro monitor do
motor, à parte do Programa e da Antevisão. Uma cena só muda para quem opera
quando é gravada, e só nos itens que entrarem depois.

## No motor

- **Rascunho**: `POST /api/editor` recebe a cena em JSON, tal como ficaria
  gravada, e o instante a mostrar. O motor valida-a, prepara-a e desenha-a num
  terceiro alvo, que segue para a memória dos monitores (imagem 2). Responde
  com a caixa de cada nó, em coordenadas da cena: é com isso que o palco
  desenha a seleção. Uma cena com erros devolve 422 com o motivo e o palco
  fica como estava.
- **Cenas**: `POST /api/scenes` com `create`, `save`, `rename`, `duplicate` e
  `delete` (move para `lixo\`). Gravar escreve o ficheiro por inteiro ou não
  escreve nada.
- **Imagens**: o Studio copia os ficheiros para `assets\` da cena. O motor lê
  PNG, JPG, BMP e TIFF como até aqui, e SVG pelo Qt SVG.

## O script do Illustrator

`ferramentas\illustrator\Exportar para Smart CG Pro.jsx`, para o menu
Ficheiro › Scripts. Exporta o documento aberto para uma pasta de cena:

- cada camada de topo visível vira uma imagem (PNG à escala pedida, ou SVG
  com o texto em contornos), na posição que tem na prancheta;
- uma camada cujo nome comece por `#` vira um **campo de texto**: o script lê
  o tipo de letra, o tamanho, a cor e a posição do primeiro texto que lá
  estiver, e o nome da camada (sem o `#`) fica o título do campo;
- a prancheta dá a resolução da cena; pergunta-se a escala (1×, 2×) para
  eventos em UHD.

O script não foi corrido num Illustrator: neste PC não há nenhum. O que ficou feito está em [`ILLUSTRATOR.md`](ILLUSTRATOR.md). As suas
contas (posições, nomes, o JSON que escreve) têm testes; a parte que fala com
o Illustrator fica para validares, com a lista em `docs\VALIDACAO-EDITOR.md`.

## Testes

- **Núcleo**: o que é novo no formato e nas poses.
- **Render**: elipse, auto-ajuste e recorte, por imagens de referência.
- **Motor**: o rascunho não toca no Programa nem na Antevisão; as caixas dos
  nós; gravar, duplicar e apagar cenas; ler um SVG.
- **Studio**: o documento (anular e refazer), o palco (escolher, mover,
  redimensionar) e os painéis, sem ecrã.
- **Ponta a ponta**: criar uma cena pela API, gravá-la, pô-la no ar.

## Versões

- **0.4.0**: formato, rascunho no motor, editor com palco, camadas,
  propriedades, campos, animações e gravação; imagens PNG e JPG.
- **0.5.0**: SVG e o script do Illustrator.

## Decisões minhas, para confirmares

1. **Animações por lista**, não por linha de tempo com chaves.
2. **O palco é desenhado pelo motor**: sem motor ligado não se edita.
3. **Auto-ajuste por aperto horizontal** (não por reduzir o tamanho da letra).
4. **Camadas `#nome` no Illustrator** viram campos de texto.
5. **SVG sem texto**: o texto tem de vir em contornos.
6. **Duas versões** (0.4.0 e 0.5.0) em vez de uma só.
