# Fase 2 · Saída SDI DeckLink com Fill & Key

Desenho aprovado em 6 de dezembro de 2026. Complementa o
[desenho do motor](DESENHO-MOTOR-NATIVO.md), que continua a ser a referência
para tudo o que aqui não se repete.

## O que se pretende

Pôr os grafismos do Smart CG Pro num misturador de vídeo por SDI, com fill e
key sincronizados ao frame, usando uma placa Blackmagic DeckLink. A placa de
validação é a **DeckLink Duo 2**.

Antes disso resolve-se a limitação n.º 1 das fases 0 e 1: um grafismo com
imagens grandes pode congelar a saída ao entrar, porque as imagens e os textos
são preparados no fio de render.

### Objetivos

1. Um grafismo, por mais pesado que seja, entra sem a saída perder frames.
2. Fill & Key por SDI com o keyer da placa, em 1080p, 1080i e 720p.
3. O relógio da placa marca o ritmo do motor.
4. O operador vê se a referência está presa e quantos frames se atrasaram ou
   perderam.
5. Quem não tem o SDK da Blackmagic continua a compilar o projeto.

### Fora desta fase

- UHD e 10 bits (a Duo 2 não os faz com keyer).
- Duas saídas independentes para fill e key.
- Áudio embutido, timecode e dados auxiliares (VANC).
- Legalizer, gama legal/total e fase H/V.
- Captura ou antevisão sobre a entrada SDI.
- Placas AJA (fase 3).

### O que seria um fracasso

- Fill e key desalinhados, nem que seja um frame.
- Uma falha da placa derrubar o motor ou tirar do ar as outras saídas.
- O repositório passar a conter ficheiros do SDK da Blackmagic.

## O que se sabe da placa

Da documentação do SDK 16.6 (interface `IDeckLinkKeyer` e perfis):

| Ponto | DeckLink Duo 2 |
|---|---|
| Keyer | Interno e externo |
| Formato máximo com keyer | 1080p60 |
| Profundidade com keyer | 8 bits (BGRA); sem YUVA de 10 bits |
| Conectores | 4, agrupados em 2 pares quando o perfil é de par (SDI 1+2 e SDI 3+4) |
| Cabos no par 1 | **Key no SDI 1, fill no SDI 2** |
| Cabos no par 2 | Key no SDI 3, fill no SDI 4 |
| Entrada de referência | Sim |

Com keyer externo o motor entrega um único frame BGRA e a placa separa-o: a
cor vai para o conector do fill e o alfa, convertido em luminância, para o do
key. Por saírem do mesmo frame, estão sempre alinhados.

O keyer só existe quando os dois conectores do par pertencem à mesma saída
(perfil de par). Se a placa estiver configurada com os quatro conectores
independentes, o motor muda o perfil ao abrir a saída. A mudança afeta a placa
toda e interrompe o que outros programas estiverem a fazer com ela; fica no
registo.

## Abordagens consideradas

| Abordagem | Vantagem | Custo | Decisão |
|---|---|---|---|
| **A. Keyer da placa** (um frame com alfa) | Sincronismo garantido pela placa; um só fluxo | 8 bits | **Escolhida** |
| B. Duas saídas agendadas em paralelo | Permite 10 bits | Sincronismo entre as duas por confirmar; o dobro das transferências | Fica para quando houver uma placa de 10 bits |
| C. Só fill, com luma key no misturador | Um cabo | Sem transparências parciais limpas | Rejeitada |

O **keyer interno** (a placa sobrepõe o grafismo ao sinal que lhe entra, sem
misturador) é a mesma abordagem A com outro modo do keyer; entra como opção.

## Desenho

### 1. Preparação fora do fio de render

Hoje o fio de render abre as imagens e desenha os textos quando um grafismo
entra. Passa a ser assim:

```
pedido (API) ─► fio de controlo: lê a cena, descodifica as imagens,
                desenha os textos, cria as texturas
             ─► comando com os recursos já prontos
             ─► fio de render: só troca ponteiros
```

- O fio de controlo é o do servidor HTTP, que já trata um pedido de cada vez;
  a ordem dos pedidos é a ordem dos comandos.
- Um `update` junta os campos novos aos que a camada já tem. Para desenhar o
  texto certo, o fio de controlo guarda uma cópia da cena e dos campos de cada
  camada, e reaproveita as texturas que não mudam.
- Se a preparação falhar, o pedido é recusado com o motivo (422) e o que está
  no ar não muda. Deixa de haver o caso "foi aceite e depois saiu do ar".
- O texto passa a ser desenhado em memória (Direct2D por software) e enviado
  para a gráfica já pronto, para não disputar o contexto da gráfica com o
  render. As imagens de referência dos testes são revistas se mudarem.
- O restauro depois de uma falha usa o mesmo caminho.

Custo assumido: enquanto um grafismo pesado é preparado, os pedidos seguintes
esperam. Um `stop` pedido durante a preparação de outra cena só é atendido
quando ela acabar.

### 2. Formatos

| Identificador | Quadro | Cadência do motor | Notas |
|---|---|---|---|
| `1080p50`, `1080p5994`, `1080p60` | 1920×1080 | 50 / 59,94 / 60 frames | |
| `1080p25`, `1080p2997`, `1080p30` | 1920×1080 | 25 / 29,97 / 30 frames | |
| `1080i50`, `1080i5994` | 1920×1080 | 50 / 59,94 **campos** | Campo superior primeiro |
| `720p50`, `720p5994`, `720p60` | 1280×720 | 50 / 59,94 / 60 frames | A composição é ajustada ao quadro |

**Entrelaçado com campos reais.** Em 1080i o motor desenha um passo por campo
(50 por segundo em 1080i50): as linhas pares do frame vêm do primeiro passo e
as ímpares do segundo. O movimento fica com a fluidez de 50 imagens por
segundo, como num CG de emissão.

### 3. A saída DeckLink

Cumpre o contrato das saídas (`IOutput`) e acrescenta o que é próprio do SDI.

**Abrir.** Escolher o dispositivo → garantir um perfil com keyer → confirmar
que o formato é suportado com keyer em BGRA de 8 bits → ligar a saída de
vídeo → ligar o keyer (externo ou interno, nível 255) → agendar a fila inicial
com frames transparentes → arrancar a reprodução agendada.

**Cada frame.** Converter a composição para BGRA de 8 bits com alfa → ler da
gráfica para um buffer do pool → agendar na placa para o instante seguinte.
Quando a saída marca o ritmo, espera por lugar na fila; quando não marca,
nunca espera, e se a fila estiver cheia o frame fica de fora e conta.

**Memória.** Um pool fixo de buffers alocado ao abrir, em memória fixada (não
paginável). Nenhuma alocação por frame.

**Fila.** 3 frames por omissão, ajustável de 2 a 6: menos fila é resposta mais
rápida a um Take, mais fila é folga contra picos.

**Recuperação.** Se o motor se atrasar e a placa deixar cair frames, a saída
salta para o instante atual da placa em vez de ficar a agendar no passado.

**Fechar.** Parar a reprodução, desligar o keyer e a saída de vídeo. O perfil
da placa fica como estava ao fechar (não se repõe o anterior).

**Perda.** Se a reprodução parar sem ser pedida, ou agendar falhar, a saída
fica "perdida": o motor continua com as outras saídas ou com o relógio
interno. Volta-se a abrir aplicando as saídas outra vez.

### 4. Alfa

| Modo | O que a placa recebe | Para quê |
|---|---|---|
| `premultiplied` (por omissão) | Cor já multiplicada pelo alfa | Misturadores com key "pre-multiplied" (ATEM e a maioria) |
| `straight` | Cor por multiplicar | Misturadores com key linear clássico |

No keyer interno usa-se sempre `premultiplied`.

### 5. Quem marca o ritmo

Uma saída SDI tem sempre prioridade sobre os ecrãs e sobre o relógio interno.
Com SDI e ecrãs ao mesmo tempo, os ecrãs acompanham sem marcar o ritmo.

### 6. Estado e API

- `GET /api/sdi`: se há suporte DeckLink, e a lista de saídas com keyer
  (nome, modelo, modos de keyer, formatos, entrada de referência).
- `POST /api/outputs` aceita saídas SDI:
  `{"sdi":1,"format":"1080i50","keyer":"external","alpha":"premultiplied","queue":3}`.
- `GET /api/state`, por saída: tipo, formato, referência (`locked`,
  `unlocked`, ou vazio se não se aplica), frames atrasados e perdidos.
- As saídas SDI gravam-se em `definicoes.json` com o identificador persistente
  da placa, para a escolha sobreviver a uma troca de ordem.
- Linha de comandos: `--output sdi:<n>:<formato>[:external|internal]` e
  `--list-sdi`, que mostra as placas e sai.

### 7. Studio

A página Saídas ganha a secção **Placa SDI**: dispositivo, formato, keyer,
alfa e fila, com a indicação dos cabos. Mostra a referência e os contadores.
Sem o controlador da Blackmagic instalado, a secção diz o que falta em vez de
ficar vazia.

### 8. SDK e licenças

- O SDK **não entra no repositório**. A compilação procura-o na variável
  `SMARTCG_DECKLINK_SDK` (a pasta `Win\include` do SDK). Sem ela, tudo compila
  e o motor diz que não tem suporte DeckLink.
- O acesso à placa é por COM, através do controlador Desktop Video instalado
  na máquina. O instalador do Smart CG Pro não inclui nada da Blackmagic.
- Sem Desktop Video, o motor arranca normalmente e a API diz que falta o
  controlador.

## Como se testa

| O quê | Como |
|---|---|
| Formatos, campos, cópia das camadas, salto de recuperação | Testes do núcleo, sem placa nem gráfica |
| Preparação e texto por software | Testes de render com imagens de referência |
| Saída DeckLink | Uma **placa simulada** que implementa as interfaces COM do SDK: ordem de abertura, conteúdo dos frames, campos, fila, contadores, perda, zero alocações |
| API, gravação e prioridade do ritmo | Testes do motor |
| Página Saídas | Testes do Studio com um motor simulado |

### O que só a placa confirma

Nenhuma linha que fala com o controlador real corre até a placa estar montada.
Ficam por confirmar, com a lista em [VALIDACAO-DECKLINK.md](VALIDACAO-DECKLINK.md):

1. A mudança de perfil na Duo 2 e quanto tempo demora.
2. Os conectores do fill e do key.
3. Fill e key alinhados num misturador, em progressivo e em entrelaçado.
4. A ordem dos campos em 1080i.
5. O alfa `premultiplied` e `straight` num misturador real.
6. O keyer interno com um sinal de entrada.
7. O tempo de leitura da gráfica com a placa a pedir frames (frames atrasados).
8. O estado da referência com e sem sinal.

## Decisões deixadas a quem implementa

- Nomes internos e divisão em ficheiros.
- A forma do pool e da espera pela fila, desde que não haja alocações por
  frame nem bloqueios do fio de render fora da espera pelo ritmo.
- O aspeto exato da secção SDI no Studio, dentro do tema existente.
