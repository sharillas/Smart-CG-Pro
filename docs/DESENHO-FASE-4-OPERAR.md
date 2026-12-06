# Desenho da fase 4: operar um evento

Estado: **aprovado** a 2026-12-06. Assenta em [`DESENHO-MOTOR-NATIVO.md`](DESENHO-MOTOR-NATIVO.md)
e nos requisitos da secção 4 de [`REQUISITOS.md`](REQUISITOS.md).

## Para que serve

Hoje o Smart CG Pro põe um grafismo no ar de cada vez, escolhendo a cena e
escrevendo os campos na hora. Num evento isso não chega: os oráculos preparam-se
antes, saem por ordem, e o marcador ou o relógio entram e saem várias vezes
fora dessa ordem.

Esta fase entrega a janela de operação do design 3: um **alinhamento** de itens
preparados, **Antevisão e Programa** lado a lado, e o teclado a comandar tudo.
No fim, uma pessoa consegue preparar e operar um evento inteiro sem tocar na
API nem em ficheiros.

## Objetivos

1. Preparar um alinhamento: criar itens a partir das cenas, escrever os campos,
   ordenar, duplicar, remover.
2. Ver na Antevisão o item escolhido, já composto, sem tocar nas saídas.
3. Pôr no ar e tirar do ar pelo teclado, com o item seguinte a ficar pronto
   sozinho.
4. Teclas F1 a F12 atribuídas a itens, para o que entra e sai fora da ordem.
5. Corrigir o texto de um item que está no ar sem repetir a animação.
6. Pesquisar no alinhamento.
7. Margens de segurança e xadrez nos dois monitores.
8. Depois de uma falha do motor ou do Studio, voltar ao mesmo alinhamento, na
   mesma posição, com o que estava no ar identificado.
9. Deixar a API pronta para o módulo do Companion (fase 6) comandar o
   alinhamento sem o Studio aberto.

## Fora do âmbito

- **Botão Continuar** da maqueta: serve para cenas com passos intermédios, que
  nascem com o editor (fase 5).
- **Importar itens** de CSV ou de uma folha de cálculo, e ligar campos a dados
  (fase 6).
- **Ver a animação na Antevisão**: a Antevisão mostra o item parado, como fica
  em permanência. A animação vê-se no editor (fase 5).
- **Antevisão sobre o Programa** ou sobre um sinal de entrada (fase 9).
- **Atalhos fora da janela**: as teclas só funcionam com o Studio em primeiro
  plano. Comando externo é o Companion (fase 6).
- **Mudar as teclas fixas** (Espaço, Esc e as outras da tabela abaixo).
- Vários operadores a editar o mesmo alinhamento ao mesmo tempo com resolução
  de conflitos: vale a última alteração de cada item.
- Secções ou grupos dentro do alinhamento.

## O que tornaria isto um falhanço

- Um Espaço que demora a responder porque a janela está ocupada a desenhar.
- Um Espaço escrito num campo de texto que põe um grafismo no ar.
- Uma caixa de diálogo no caminho entre a tecla e o ar.
- Os monitores do Studio a custarem frames às saídas.
- Perder o que se escreveu no alinhamento porque o motor ou o Studio caíram.
- O Studio cair e levar consigo o que está no ar. (Já não acontece hoje; não
  pode voltar a acontecer.)

## Restrições

- Sem HTML: a janela é Qt Widgets, com o tema que já existe.
- O motor continua a ser a única autoridade sobre o que está no ar.
- O fio de render continua sem abrir ficheiros e sem alocar memória por frame.
- A API continua só em `127.0.0.1` e no estilo que já tem: `GET` para ler,
  `POST` com `command` para agir.
- Janela utilizável a partir de 1180 × 700.

## Caminhos considerados

### Onde vive o alinhamento

| Caminho | A favor | Contra |
|---|---|---|
| **A. No motor** (escolhido) | O Companion comanda o alinhamento sem o Studio; se o Studio cair, a posição não se perde; há uma só verdade | Mais rotas na API; não se edita o alinhamento com o motor em baixo |
| B. No Studio | Menos código agora | "Seguinte" e "item 3" não existem sem o Studio aberto; dois Studios veriam coisas diferentes; teria de ser refeito na fase 6 |
| C. Num quarto processo | Motor mais pequeno | Mais um processo para vigiar e instalar, sem ganho para o operador |

Fica o A. O custo que se sente: enquanto a guarda relança um motor caído
(segundos), o alinhamento vê-se mas não se edita.

### Como chegam as imagens aos monitores

| Caminho | A favor | Contra |
|---|---|---|
| **A. Memória partilhada** (escolhido) | 25 imagens por segundo sem passar pelo fio dos pedidos; era o previsto no desenho do motor | Só serve programas na mesma máquina |
| B. PNG por HTTP, como hoje | Já existe | Cada imagem ocupa o fio dos pedidos até 25 ms; a 25 por segundo um Espaço ficava à espera |
| C. Imagens pelo WebSocket | Serve outras máquinas | Passa pelo mesmo fio dos pedidos; nada o pede nesta fase |

Fica o A. As rotas PNG mantêm-se para quem usa a API (`/api/program.png`, e
uma nova `/api/preview.png`).

## Como se opera

```
┌──────────────────────────────────────────────────────────────────────────┐
│ Evento › Alinhamento ▾      1920 × 1080 · DeckLink 1080i50   LIMPAR TUDO │
├──────────────────────────────────────────────────────────────────────────┤
│ ANTEVISÃO         [Margens][Xadrez]        PROGRAMA    [Margens][Xadrez] │
│ ┌──────────────────────────┐  PÔR NO AR   ┌──────────────────────────┐   │
│ │                          │    Espaço    │                          │   │
│ │  João Ferreira           │              │  Maria Antónia Lopes     │   │
│ │  Realizador              │ Tirar do ar  │  Diretora de Produção    │   │
│ └──────────────────────────┘ Shift+Espaço └──────────────────────────┘   │
├────────────────────────────────┬──────────────────┬──────────────────────┤
│ ALINHAMENTO  [Pesquisar]  [+]  │ ITEM             │ NO AR AGORA          │
│ 1 Maria Antónia  Oráculo NO AR │ Nome             │ C12 Marcador  [Tirar]│
│ 2 João Ferreira  Oráculo ANTEV │ [João Ferreira ] │ C10 Oráculo   [Tirar]│
│ 3 A 2–1 B  Marcador  F5  NO AR │ Cargo            │     sai em 4 s       │
│ 4 Relógio  Relógio   F6        │ [Realizador    ] │                      │
│ 5 Patrocinadores  Rodapé       │ Camada [10]      │ 18 camadas livres    │
│                                │ Tecla  [nenhuma] │                      │
│                                │ Tempo no ar [0 s]│                      │
│                                │ [Atualizar no ar]│                      │
└────────────────────────────────┴──────────────────┴──────────────────────┘
```

É o design 3 que escolheste, com uma coluna a mais: o painel **Item**, entre o
alinhamento e o que está no ar, para a edição rápida dos campos.

### O item

Um item do alinhamento é uma cena com os valores dos campos e:

- **Camada** (1 a 20): começa na camada por omissão da cena.
- **Tecla**: nenhuma, ou uma de F1 a F12. Cada tecla serve um só item do
  alinhamento; atribuí-la a outro tira-a do primeiro.
- **Tempo no ar**: 0 fica até ser tirado; outro valor, em segundos, faz o item
  sair sozinho ao fim desse tempo, contado desde que entra.
- **Nome**: opcional. Sem nome, o alinhamento mostra o primeiro campo
  preenchido ("Maria Antónia Lopes").

### Pôr no ar e tirar

- O item escolhido no alinhamento é **o da Antevisão**. Escolhe-se com as
  setas ou com o rato.
- **Espaço** põe no ar o item da Antevisão e passa a Antevisão ao item
  seguinte. Depois do último, a Antevisão fica vazia ("Fim do alinhamento") e
  o Espaço não faz nada.
- Itens em camadas diferentes ficam no ar juntos. Na mesma camada, o novo
  substitui o anterior.
- **Shift+Espaço** (botão Tirar do ar) tira do ar **o último item que entrou**.
  Se esse já saiu, o botão fica desligado: não vai buscar outro mais antigo.
- **Tirar**, no painel No ar agora, tira essa camada. Aparecem lá também os
  grafismos postos no ar pela API, sem item do alinhamento.
- **F1 a F12**: se o item dessa tecla não está no ar, entra; se está, sai. A
  Antevisão não muda.
- **Esc** limpa tudo de imediato, sem animação.
- Se um item não consegue entrar (a cena tem erros ou falta-lhe uma imagem), o
  que está no ar não muda, a Antevisão não avança e o motivo aparece na barra
  de avisos. Não há caixas de diálogo.
- Um item cuja cena já não existe na pasta de trabalho fica no alinhamento,
  marcado "cena em falta", e não entra.
- Os botões da página não ficam com o foco do teclado: um Espaço nunca
  "carrega" no último botão em que se clicou.

### Editar

- Os campos do item da Antevisão editam-se no painel Item. A Antevisão
  acompanha o que se escreve e o alinhamento grava-se sozinho.
- Se o item está no ar e o texto mudou, o item fica marcado **alterado** e o
  botão **Atualizar no ar** (Ctrl+Enter) troca o texto sem repetir a animação.
  Nada muda no ar enquanto não se carregar.
- **Adicionar** (botão + ou Ctrl+N) abre a lista das cenas; o item novo entra
  a seguir ao escolhido, com os textos por omissão da cena, e o cursor vai
  para o primeiro campo.
- **Duplicar** (Ctrl+D) copia o item para a linha seguinte e leva o cursor ao
  primeiro campo: é o caminho rápido para fazer trinta oráculos.
- **Remover** (Delete) tira o item do alinhamento sem perguntar; **Ctrl+Z**
  repõe o último removido. Remover um item que está no ar não o tira do ar.
- **Mover**: arrastar, ou Alt+↑ e Alt+↓.

### Teclas

| Tecla | O que faz | Dentro de um campo de texto |
|---|---|---|
| Espaço | Põe no ar o item da Antevisão e avança | Escreve um espaço |
| Shift+Espaço | Tira do ar o último que entrou | Escreve um espaço |
| F1 a F12 | Põe ou tira o item dessa tecla | Igual |
| Esc | Limpa tudo | Sai do campo, sem limpar |
| ↑ ↓ | Muda o item da Antevisão | Movem o cursor do texto |
| Enter | Vai para o primeiro campo do item | Passa ao campo seguinte; no último volta ao alinhamento |
| Ctrl+Enter | Atualizar no ar | Igual |
| Ctrl+F | Pesquisar | Igual |
| Ctrl+N, Ctrl+D, Delete, Ctrl+Z | Adicionar, duplicar, remover, repor | Delete e Ctrl+Z ficam para o texto |
| Alt+↑ Alt+↓ | Move o item | Igual |

O Esc dentro de um campo só sai do campo. É de propósito: quem carrega em Esc
para desistir de uma edição não pode tirar tudo do ar.

### Pesquisa

Escrever na caixa filtra o alinhamento pelo nome, pelos campos e pela cena. Os
números das linhas não mudam. Enter escolhe o primeiro resultado; Esc limpa a
pesquisa. Pôr um item no ar limpa a pesquisa, para se ver onde ficou a
Antevisão.

### Monitores

- Antevisão e Programa a 25 imagens por segundo.
- **Margens** liga as duas linhas de segurança da recomendação EBU R 95: ação
  a 3,5 % de cada lado, grafismo a 5 %.
- **Xadrez** troca o fundo entre xadrez e preto.
- As duas opções guardam-se por monitor, entre sessões.

### Projetos e alinhamentos

Um projeto é um evento e tem um ou mais alinhamentos (por exemplo, um por dia).
O botão do canto superior esquerdo abre a lista: criar, abrir, mudar o nome,
duplicar e apagar.

- Apagar pede confirmação com o nome e move a pasta para `lixo\` dentro da
  pasta de trabalho. Nada é destruído.
- O alinhamento aberto não se pode apagar.
- No primeiro arranque o motor cria o projeto "Evento" com um alinhamento
  vazio.
- As cenas continuam a ser de toda a pasta de trabalho, não de um projeto.

## Como é feito

### Em disco

```
projetos/<projeto>/projeto.json            nome do projeto
projetos/<projeto>/alinhamentos/<id>.json  itens, por ordem
estado/sessao.json                         projeto e alinhamento abertos, posição, o que está no ar
lixo/                                      o que foi apagado
```

O nome das pastas e dos ficheiros deriva do nome dado (minúsculas, sem
acentos, hífenes) e não muda quando se muda o nome.

```json
{
  "format": "smartcg.rundown", "version": 1, "name": "Sábado", "next": 4,
  "items": [
    { "id": "i1", "scene": "oraculo-de-exemplo", "name": "", "layer": 10,
      "fields": { "f0": "Maria Antónia Lopes", "f1": "Diretora de Produção" },
      "key": "", "duration": 0 },
    { "id": "i3", "scene": "marcador", "name": "Marcador", "layer": 12,
      "fields": { "f0": "2", "f1": "1" }, "key": "F5", "duration": 0 }
  ]
}
```

Cada alteração grava o ficheiro por inteiro, para um temporário que troca de
nome, antes de o motor responder. Limites: 2000 itens por alinhamento; campos
com os limites que o playout já tem.

### No motor

- **Núcleo (portátil, testado sem Windows):** o modelo do alinhamento e as
  suas operações; a sessão (item da Antevisão, último que entrou, que item
  está em que camada) e as regras de pôr no ar, tirar, alternar e avançar.
- **Projetos em disco:** listar, criar, abrir, gravar, mover para o lixo.
- **Controlador do alinhamento**, no fio dos pedidos: liga a sessão ao
  `PlayoutDirector` que já existe, guarda os temporizadores de saída
  automática e avisa pelo WebSocket.
- **Antevisão:** uma camada à parte no ciclo de frames, sempre em permanência,
  desenhada só quando muda e nunca entregue às saídas. Prepara-se no fio dos
  pedidos, como qualquer grafismo, aproveitando as texturas que não mudaram.
- **Monitores:** o Programa e a Antevisão reduzidos a 960 × 540, BGRA
  premultiplied, escritos numa zona de memória partilhada. O Programa a 25 por
  segundo; a Antevisão só quando muda. A leitura da gráfica não bloqueia o fio
  de render.

Um item "está no ar" enquanto a camada tiver o grafismo que ele lá pôs. Deixa
de estar quando a animação de saída acaba, quando outro grafismo entra nessa
camada (pelo alinhamento ou pela API) e quando se limpa tudo.

### API

O que já existe não muda. Acrescenta-se:

| Rota | Para quê |
|---|---|
| `GET /api/projects` | Projetos, com os alinhamentos de cada um, e qual está aberto |
| `POST /api/projects` | `create`, `rename`, `delete`, `create-rundown`, `rename-rundown`, `duplicate-rundown`, `delete-rundown`, `open` |
| `GET /api/rundown` | O alinhamento aberto: itens, item da Antevisão, último que entrou, item de cada camada e tempo que falta aos que saem sozinhos |
| `POST /api/rundown` | `add`, `edit`, `remove`, `move`, `duplicate`, `cursor`, `next`, `previous`, `take`, `out`, `toggle`, `update` |
| `GET /api/preview.png` | A Antevisão em PNG, como `/api/program.png` |

- `take` sem item põe no ar o da Antevisão e avança; com `item` põe esse e não
  mexe na Antevisão. `toggle` é o que as teclas F fazem. `out` sem item tira o
  último que entrou.
- O WebSocket passa a enviar também `{"event":"rundown", …}` com o mesmo
  conteúdo de `GET /api/rundown`, sempre que algo muda.
- `GET /api/state` ganha `monitors`: o nome da zona de memória partilhada e o
  tamanho das imagens.

### Restauro

- **O motor cai:** a guarda relança-o, as camadas voltam como hoje, e o motor
  reabre o alinhamento na mesma posição. Cada camada reposta volta a estar
  ligada ao seu item. Os itens com tempo no ar recomeçam a contagem do
  princípio: ficam um pouco mais, mas não ficam para sempre.
- **O Studio cai ou fecha-se sem querer:** ao voltar lê tudo do motor. Nada
  mudou no ar.
- **Fecho a pedido:** tudo sai do ar, como hoje; no arranque seguinte abre-se o
  mesmo alinhamento, na mesma posição, com nada no ar.

### No Studio

A página Operar provisória é substituída. Peças novas, cada uma testável
sozinha: os dois monitores (leem a memória partilhada e desenham margens e
xadrez), o alinhamento (lista com modelo próprio), o painel Item, o painel No
ar agora, a barra de cima e a janela de projetos. As páginas Saídas e Sistema
não mudam.

Com o motor desligado a página fica à vista, mas sem ações, com "À espera do
motor".

## Testes

- **Núcleo:** todas as regras de pôr no ar, tirar, alternar, avançar, teclas
  únicas e leitura de ficheiros estragados. Correm em qualquer máquina.
- **Motor:** projetos em disco; as rotas novas; a saída automática; o restauro
  da sessão; a Antevisão a não tocar nas saídas; os monitores a não custarem
  frames.
- **Studio:** a página, sem ecrã, contra o motor simulado que já existe:
  teclas dentro e fora de campos, pesquisa, edição, estados vazios.
- **Ponta a ponta:** um guião que cria um alinhamento, opera-o, mata o motor e
  confirma que tudo volta.
- **Contigo:** `docs/VALIDACAO-OPERAR.md`, o ensaio de um alinhamento completo
  num monitor.

## Versão e documentos

Sai como **0.3.0**. Atualizam-se o `README` (a ordem das fases: a AJA passa
para quando houver placa), o `API.md`, os `REQUISITOS.md` e escreve-se
`DECISOES-FASE-4.md`.

## Fica para quem implementa

- A estrutura interna das classes e dos widgets.
- O formato exato do cabeçalho da memória partilhada, desde que um leitor
  nunca veja uma imagem a meio.
- Como a Antevisão se desenha (alvo próprio ou transformação), desde que não
  custe frames.
- O aspeto de cada linha do alinhamento, dentro do tema.

## Decisões minhas, para confirmares

1. **Shift+Espaço tira o último que entrou**, e só esse.
2. **Esc dentro de um campo não limpa tudo.**
3. **Remover não pergunta**; repõe-se com Ctrl+Z.
4. **Depois do último item o Espaço não faz nada**, em vez de voltar ao
   primeiro.
5. **A Antevisão mostra o item parado e sozinho**, sem o Programa por baixo.
6. **Um item com tempo no ar recomeça a contagem depois de uma falha.**
7. **Painel Item** como terceira coluna, que a maqueta não tinha.
8. **Versão 0.3.0**, com a fase da AJA adiada para quando houver placa.
