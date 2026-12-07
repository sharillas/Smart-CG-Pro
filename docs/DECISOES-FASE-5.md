# Fase 5: o que ficou decidido

A fase 5 entrega o editor de cenas. O desenho está em
[`DESENHO-FASE-5-EDITOR.md`](DESENHO-FASE-5-EDITOR.md); foi decidido sem
aprovação prévia, a teu pedido. Esta página guarda o que se decidiu ao
construir, o que ficou diferente do desenho e o que se sabe que falta.

## O estado em que fica

- Versão **0.5.0**: o editor, com texto, retângulos, elipses e imagens PNG,
  JPG, BMP, TIFF e SVG, e o script do Illustrator ([`ILLUSTRATOR.md`](ILLUSTRATOR.md)).
- **SVG**: o Qt SVG desenha-o no motor (fora do fio de render), ao tamanho a que a cena sai, por isso fica nítido em HD e
  em UHD. O texto de um SVG é recusado (o Illustrator exporta-o em contornos). Um SVG partido ou sem tamanho dá erro 422.
- **Illustrator**: não foi corrido num Illustrator; ver os limites em [`ILLUSTRATOR.md`](ILLUSTRATOR.md).
- Testado por programas, sem ecrã, e por um guião que cria, grava e põe no ar
  uma cena pela API. **Falta o ensaio por uma pessoa**: a lista está em
  [`VALIDACAO-EDITOR.md`](VALIDACAO-EDITOR.md).

## Decisões

| Decisão | Porquê | O que custa |
|---|---|---|
| O palco é desenhado pelo motor, numa composição à parte. | O que se vê no editor é o que sai: as mesmas fontes, os mesmos cantos, a mesma mistura. | Sem motor ligado não se edita. Cada alteração é um pedido ao motor. |
| O rascunho segue um de cada vez; se chegarem vários enquanto o motor responde, só o último conta. | Arrastar um elemento gera dezenas de alterações por segundo. | A seleção acompanha o rato de imediato; a imagem pode vir um instante atrás. |
| Uma cena recusada pelo motor mostra o motivo por baixo do palco, e o palco fica como estava. | Enquanto se edita há estados a meio que o motor não aceita; não são avisos para a barra de baixo. | O palco pode estar um passo atrás do documento até o erro ser corrigido. |
| As animações escolhem-se de uma lista (aparecer, deslizar, revelar), por elemento ou para a cena inteira. | Cobre o que um oráculo ou um marcador precisam, sem linha de tempo. | Animações com mais de dois pontos escrevem-se à mão no `scene.json`. |
| O editor guarda a escolha em `editor` e escreve as pistas a partir daí. | Reabrir a cena mostra o que foi escolhido, não uma lista de chaves. | O ficheiro leva essa informação a mais; o motor ignora-a. |
| Uma cena escrita à mão é reconhecida ao abrir; o que não for da lista fica como "feita à mão" e não se lhe mexe. | Abrir uma cena no editor não a pode estragar. | Essas animações não se editam no editor. |
| Abrir uma cena não a deixa "por gravar". | Só o que o utilizador muda conta como alteração. | Uma cena escrita à mão só ganha as marcas do editor quando for gravada. |
| O texto de um elemento ligado a um campo é o texto com que o campo começa. | No palco vê-se a cena como um item novo a traz. | Num texto ligado, a caixa "Texto" muda o campo, e todos os elementos ligados a ele. |
| O auto-ajuste aperta o texto na horizontal até à largura máxima. | É o que os geradores de caracteres fazem com nomes compridos; o tamanho da letra não muda entre itens. | Um nome muito comprido fica com letras estreitas. Não há quebra de linha. |
| Um arrasto no palco é um só passo de anular. | Anular devolve o elemento ao sítio de onde saiu. | Nenhum. |
| Carregar dentro do elemento escolhido pega nele mesmo que haja outro por cima; um clique sem arrastar escolhe o de cima. | Sem isto não se conseguia arrastar uma barra com texto por cima, nem escolher o texto. | Para escolher o de baixo num sítio tapado usa-se a lista de elementos. |
| Mudar de página não pergunta nada: a cena fica aberta, e o ícone do Editor ganha uma bolinha que lembra que há alterações. Pergunta-se ao trocar de cena e ao fechar o Studio. | Ir a Operar pôr um oráculo no ar não pode obrigar a decidir sobre o que se estava a desenhar. | O que não se gravou só está na memória do Studio. |
| As imagens são copiadas para `assets\`, dentro da pasta da cena. | A cena não depende de onde o ficheiro estava; duplicar e levar a cena para outra máquina leva as imagens. | Uma imagem usada em várias cenas fica repetida. |
| Gravar uma cena não muda o que já está no ar. | Num evento, corrigir uma cena não pode mexer no ecrã. | A correção só se vê quando o item voltar a entrar. |
| Apagar uma cena manda-a para `lixo\`. | Como nos projetos: nada se destrói por engano. | Os itens dos alinhamentos que a usavam deixam de poder entrar, e dizem porquê. |
| A cena nova nasce com a resolução da saída. | É o caso normal. | Para outra resolução muda-se em "Cena e campos". |

## O que ficou diferente do desenho

- **Não há animação "crescer"**. A escala do motor é em torno do centro da
  cena, não do elemento: um elemento a crescer fugia do sítio. Entra quando o
  motor tiver escala por elemento.
- **"Ver" são dois botões**, "▶ Entrada" e "▶ Saída", que passam a animação
  e voltam à permanência. O desenho falava de três posições paradas, mas o
  princípio da entrada e o fim da saída são, quase sempre, um palco vazio.
- **Um texto não tem pegas**: a largura máxima acerta-se nas propriedades.
- **A ordem dos elementos muda-se com "Subir" e "Descer"**, não a arrastar
  na lista.
- **Mudar o nome de uma cena** faz-se em "Cena e campos" e grava-se com a
  cena; não há um botão à parte na lista de cenas.
- **Sair da página não pergunta nada** (ver a tabela acima).

## Limitações conhecidas

1. **Sem rotação, sombras nem contornos**, como o desenho previa.
2. **Sem quebra de linha**: um texto é uma linha.
3. **A cor escolhe-se sem transparência** na caixa de cores; `#RRGGBBAA`
   pode escrever-se à mão, e a opacidade do elemento faz o resto.
4. **Uma imagem trocada no disco com o mesmo nome** só se vê no palco depois
   de uma alteração à cena.
5. **Com dois Studios** a editar a mesma cena, ganha quem gravar por último,
   e o palco é um só: cada um vê o rascunho do outro.
6. **Ctrl+Z dentro de uma caixa de texto** anula o que se escreveu nessa
   caixa, não a última alteração à cena.
7. **O tipo de letra** tem de estar instalado na máquina do motor; a lista
   mostra os que o Studio vê.
