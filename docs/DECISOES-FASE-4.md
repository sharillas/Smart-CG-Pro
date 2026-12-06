# Fase 4: o que ficou decidido

A fase 4 entregou a janela de operação: alinhamento, Antevisão e Programa,
teclas, pesquisa e projetos. O desenho aprovado está em
[`DESENHO-FASE-4-OPERAR.md`](DESENHO-FASE-4-OPERAR.md). Esta página guarda o
que se decidiu ao construir, o que ficou diferente e o que se sabe que falta.

## O estado em que fica

- Versão **0.3.0**.
- Tudo o que está no desenho está feito, menos o que ele próprio deixou de
  fora (o botão Continuar, importar itens, ver a animação na Antevisão).
- Testado por programas, sem ecrã. **Falta o ensaio por uma pessoa**: a lista
  está em [`VALIDACAO-OPERAR.md`](VALIDACAO-OPERAR.md).

## Decisões

| Decisão | Porquê | O que custa |
|---|---|---|
| O alinhamento vive no motor; o Studio só mostra e pede. | O Companion (fase 6) comanda-o sem o Studio, e a posição não se perde se o Studio cair. | Com o motor em baixo (os segundos em que a guarda o relança) o alinhamento vê-se mas não se edita. |
| Quase toda a lógica está no núcleo (`RundownDesk`), atrás de uma porta para o motor. | Testa-se em qualquer máquina, sem placa gráfica. | Uma camada de adaptação no motor (`RundownService`). |
| Os pedidos ao alinhamento saem do Studio um de cada vez, pela ordem em que foram feitos. | Escrever um texto e carregar logo em Espaço tem de levar o texto primeiro. | Um pedido lento atrasa os seguintes. Na prática respondem em milésimos. |
| O alinhamento chega ao Studio só pelo WebSocket, com um número de revisão. | Uma resposta HTTP que se atrasasse punha um alinhamento antigo por cima de um mais recente. | Nenhum para quem opera. |
| Um item "está no ar" enquanto a sua camada tiver a cena dele; nos primeiros 0,5 s depois de entrar não se confia no estado do motor. | O estado publicado pode ser de antes de o comando ser aplicado: sem a folga, o item deixava de aparecer "no ar" logo a seguir a entrar. | Um item que saia em menos de 0,5 s só deixa de aparecer "no ar" passado esse tempo. |
| Remover um item que está no ar não o tira do ar, e a ligação à camada mantém-se. | Repor o item com Ctrl+Z devolve-o "no ar". | O painel No ar agora mostra uma camada cujo item já não está na lista (com o texto que foi para o ar). |
| Abrir outro alinhamento não tira nada do ar, mas desliga os itens das camadas. | Trocar de alinhamento a meio de um evento não pode apagar o ecrã. | O que ficou no ar tira-se pelo painel No ar agora ou com Esc. |
| Um item com tempo no ar recomeça a contagem depois de uma falha do motor. | A alternativa era ficar no ar para sempre. | Fica mais tempo do que o previsto, no máximo o seu próprio tempo. |
| Os monitores recebem imagens de 960 × 540 por memória partilhada: o Programa a 25 por segundo, a Antevisão só quando muda. | Não passam pelo fio dos pedidos; um Espaço nunca fica à espera de uma imagem. | Só funciona na mesma máquina e na mesma sessão do Windows. Outros programas usam `/api/program.png` e `/api/preview.png`. |
| A Antevisão tem a sua própria composição no motor. | Nunca toca no que vai para as saídas. | Mais um alvo de composição na memória da gráfica. |
| Escrever num campo envia o texto 0,2 s depois da última tecla. | A Antevisão acompanha sem um pedido por tecla. | A Antevisão anda 0,2 s atrás do que se escreve. |
| O que o motor diz não entra no campo em que se está a escrever. | Senão o texto saltava debaixo dos dedos. | Se outro programa mudar esse mesmo campo ao mesmo tempo, ganha quem gravar por último. |
| Os botões da página não ficam com o foco do teclado. | Um Espaço nunca "carrega" no último botão em que se clicou. | Não se chega aos botões com Tab; tudo o que fazem tem tecla própria. |
| Apagar projetos e alinhamentos move-os para `lixo\`. | Num evento não se destrói nada por engano. | A pasta `lixo` cresce; esvazia-se à mão. |
| Os nomes das pastas derivam do nome dado e não mudam quando o nome muda. | Mudar um nome não pode partir ligações (sessão, Companion). | O nome da pasta pode deixar de parecer o nome que se vê. |
| Com o cursor num campo, numa caixa de escolha ou num número do painel Item, o Espaço, o Shift+Espaço e o Delete não operam. | Quem está a editar um item não pode pôr nada no ar nem remover nada por engano. | Para operar é preciso voltar ao alinhamento (Esc, Enter ou um clique na lista). As teclas F e o Esc funcionam sempre. |
| Uma Antevisão que não se consegue fazer fica vazia, com o motivo escrito. | Deixar à vista o item anterior levava a tomá-lo pelo escolhido. | Não se vê nada do item com problema. |
| Os campos "Camada" e "Tempo no ar" não têm setas. | As setas do tema ficavam ilegíveis. | O valor escreve-se, ou muda-se com as setas do teclado e a roda do rato. |

## O que ficou diferente do desenho

- **Tirar do ar um item que está a sair**: a tecla F de um item que ainda está
  na animação de saída volta a pô-lo no ar, em vez de não fazer nada.
- **Esc na caixa de pesquisa** limpa a pesquisa e devolve o teclado ao
  alinhamento (o desenho só dizia que não limpava o ar).
- **Mover com a pesquisa ligada** não é possível (nem a arrastar nem com
  Alt+setas): as linhas à vista não são todas.
- **A API tem mais um comando**, `restore-removed`, que é o Ctrl+Z.

## Limitações conhecidas

1. **Uma cena alterada no disco** não refaz a Antevisão do item escolhido:
   só quando se muda de item ou se escreve num campo.
2. **A Antevisão é só do item**, parado: não mostra a animação nem o que está
   no Programa por baixo.
3. **Com vários Studios** ligados ao mesmo motor, todos veem o mesmo
   alinhamento e a mesma Antevisão: o item escolhido é um só.
4. **O Ctrl+Z repõe só o último item removido**, e só enquanto não se abrir
   outro alinhamento.
5. **Um item cuja cena tem uma imagem em falta** só mostra o problema quando
   se tenta pôr no ar ou na Antevisão; a lista não o marca antes.
6. **Preparar um item pesado** (imagens grandes) ocupa o fio dos pedidos: os
   pedidos seguintes esperam. É a mesma regra da fase 2.
7. **As teclas só funcionam com o Studio em primeiro plano** e com a página
   Operar à vista.
8. **Cada alteração reenvia o alinhamento inteiro** ao Studio. Com centenas
   de itens não se nota; perto do limite de 2000 pode notar-se ao escrever.

## Verificado à mão, sem teste automático

- O aspeto da janela, numa captura com um alinhamento de cinco itens, um deles
  no ar e alterado: `docs/imagens/studio-operar.png`.
