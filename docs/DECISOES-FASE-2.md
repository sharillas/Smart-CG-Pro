# Fase 2: o que se decidiu pelo caminho

O desenho está em [DESENHO-FASE-2-SDI-DECKLINK.md](DESENHO-FASE-2-SDI-DECKLINK.md).
Aqui fica o que se decidiu ao implementar, o que ficou diferente do plano, e o
que se sabe que falta.

## O estado em que fica

- A preparação dos grafismos saiu do fio de render. Medido: preparar uma cena
  com uma imagem de 3000×3000 demora cerca de 75 ms e a saída não perde frames
  (com a preparação no fio de render perdia 6).
- A saída DeckLink está escrita e testada contra uma placa simulada que
  implementa as interfaces do SDK 16.6. **Não correu ainda numa placa
  verdadeira**: o que falta confirmar está em
  [VALIDACAO-DECKLINK.md](VALIDACAO-DECKLINK.md).
- Todos os testes passam e a compilação não tem avisos, com e sem o SDK.

## Decisões

| Decisão | Porquê | O que custa se estiver errada |
|---|---|---|
| A preparação faz-se no fio dos pedidos (o da API), não num fio novo. | Esse fio já trata um pedido de cada vez, por isso a ordem dos pedidos é a ordem dos comandos, sem mais nada. | Enquanto um grafismo pesado é preparado, os outros pedidos esperam (ver limitações). |
| Um `play` abre sempre as imagens de novo; só um `update` reaproveita texturas. | A cópia de controlo guarda a camada depois de ela sair do ar; reaproveitar aí mostraria uma imagem antiga se o ficheiro tivesse sido editado. | Cada `play` paga a abertura das imagens, fora do render. |
| O texto é desenhado em memória (Direct2D por software) e enviado pronto para a gráfica. | Para não disputar o contexto da gráfica com o render. | Nada visível: as imagens de referência dos testes passaram sem serem refeitas. |
| Um `update` sem recursos novos mantém o texto antigo no ar. | Antes a camada deixava de ser desenhada até ser preparada; agora nunca pisca. | Nenhum. |
| O motor só começa a responder à API depois de o primeiro estado estar publicado. | Sem isto, a primeira resposta depois de um relançamento podia vir sem as camadas repostas (apanhado pelo teste de restauro). | O arranque espera, no máximo, um frame. |
| Nas saídas com alfa, as barras de ajuste (720p, outras proporções) são transparentes. | O keyer não deve tapar o vídeo onde não há grafismo. | Nenhum. |
| Os frames da placa criam-se depois de ligar a saída de vídeo, como nos exemplos do SDK. | Segurança: é a ordem que a Blackmagic usa. | Nenhum. |
| A placa chama um objeto à parte (com contagem de referências), que se desliga da saída ao fechar. | A placa pode chamar depois de a saída ter sido fechada. | Nenhum. |
| Se a placa estiver 1 segundo sem pedir frames, a saída dá-se por perdida e larga a placa. | Senão o render ficava preso à espera e a guarda relançava o motor inteiro. | Uma placa muito lenta a responder seria dada por perdida; volta-se a aplicar as saídas. |
| Uma saída cujo pedido não muda fica aberta; uma placa que mude de pedido fecha antes de reabrir, e se a nova não abrir volta a anterior. | Uma placa só pode estar aberta numa saída de cada vez, e mexer noutra saída não pode tirá-la do ar. | Um instante sem sinal nessa placa quando o pedido dela muda. |
| Os contadores e a referência chegam ao estado de 12 em 12 frames; só a mudança de referência conta como mudança de estado. | Para não alocar memória em frames estáveis. | Os contadores chegam ao Studio com até meio segundo de atraso. |
| Há uma rota nova, `GET /api/outputs`, com as saídas tal como foram pedidas. | O Studio precisa do keyer e da fila para não os desfazer ao aplicar; o estado não os traz. | Nenhum. |
| O motor inicia o COM em modo multi-fio no fio principal e no de render. | As interfaces das placas usam-se de fios sem apartamento próprio. | Por confirmar com a placa (ponto 1 da validação cobre a abertura). |
| A página Sistema ficou como estava. | O formato, a referência e os contadores vivem na página Saídas, ao lado da escolha da placa. | Nenhum. |

## A revisão final

Um revisor que não acompanhou o trabalho leu o ramo inteiro contra o desenho, o
plano e o SDK. Não encontrou defeitos críticos; encontrou seis importantes, todos
na parte SDI, corrigidos com teste a falhar primeiro:

| O que estava mal | O que podia acontecer | Como ficou |
|---|---|---|
| Uma saída SDI perdida continuava com o keyer e o vídeo ligados. | O último grafismo ficava parado no ar, por cima do programa, até alguém reparar. | Ao perder-se, a saída pára a reprodução e desliga o keyer e o vídeo. |
| Voltar a aplicar as saídas fechava e reabria a placa SDI, mesmo sem ela mudar. | Mudar o sinal de um monitor tirava fill e key do misturador por uns instantes. | Uma saída cujo pedido não muda fica como está, sem perder frames. |
| O Studio desistia de esperar ao fim de 3 segundos. | Abrir uma placa pode demorar mais: o Studio dava erro com a saída já aberta. | Aplicar saídas espera 20 segundos. |
| Uma saída gravada que não abrisse no arranque só ficava no registo. | O operador via "sem saída SDI" sem saber porquê, e a secção perdia a escolha. | O motivo vai para o estado e aparece no Studio; a placa fica escolhida para tentar outra vez. |
| Um identificador de placa desconhecido caía no número da placa. | Tirada uma placa, os grafismos podiam sair por outra, ligada a outro sítio. | Com identificador, se a placa não está ligada o pedido é recusado. |
| Aplicar antes de a lista de placas chegar não enviava a saída SDI. | Mexer num monitor nesse instante tirava o SDI do ar. | Enquanto a lista não chega, a saída SDI pedida segue tal como está. |

Da mesma revisão, por precaução para a placa verdadeira: as interfaces da placa
pedem-se depois de o perfil estar mudado; um conector que fica inativo no perfil
de pares (o segundo de cada par) já não aparece como placa; e o tempo de silêncio
que dá a placa por perdida desceu de 2 para 1 segundo.

Havia também testes que não conseguiam falhar (um aviso da placa depois de a
saída fechar; dois `update` seguidos) e comportamentos sem teste (o silêncio da
placa, o salto depois de um frame atrasado, fechar e voltar a abrir). Foram
refeitos ou acrescentados.

### Fica por fazer (apontado pela revisão, sem urgência)

- A memória fixada pedida ao Windows cresce cada vez que a placa é reaberta, e
  não se diz no registo quando os buffers ficam por fixar.
- Os primeiros frames depois de abrir a placa podem contar como atrasados
  (o relógio da placa arranca antes de o motor entregar o primeiro frame).
- Depois de um soluço, uma segunda placa SDI (que não marca o ritmo) fica com
  pouca folga na fila.
- Duas placas SDI com cadências diferentes são aceites pela API.
- A mudança de perfil da placa não fica escrita no registo.
- Pedir keyer interno com alfa `straight` pela API fica gravado como `straight`,
  embora a saída use sempre `premultiplied`.
- A indicação dos cabos fala sempre do primeiro par (SDI 1 e 2), mesmo para o segundo.
- A cópia de controlo guarda as texturas de uma camada que já saiu do ar até ao
  pedido seguinte nessa camada.
- Em 1080i não há filtro vertical: linhas horizontais de 1 píxel podem tremer.
- A lista de placas é pedida ao controlador mais vezes do que é preciso ao abrir.
- A abertura da placa corre no fio dos pedidos: um "Pôr no ar" pedido durante
  esses segundos só é atendido no fim.
- A mudança de perfil espera pelo keyer aparecer no perfil ativo, em vez de
  esperar pelo aviso da placa de que a mudança acabou. Só a placa diz se chega.

## O que ficou diferente do plano

- `apply` recebe o comando por referência a temporário (`Command&&`), porque
  os testes existentes o chamam com temporários.
- O pool de frames devolve o frame e a sua memória de uma vez
  (`acquire(Slot&)`), em vez de se procurar a memória por frame em cada passo.
- O render usa `dynamic_cast` para reconhecer os recursos de uma camada:
  recursos de outro tipo são ignorados em vez de rebentarem.
- A tarefa 3 e a 4 ficaram num só commit, porque o motor não compila entre as
  duas.
- Além do plano: a correção da corrida no arranque (acima) e a rota
  `GET /api/outputs`.

## Limitações conhecidas

1. **Nada foi validado com hardware.** Ver [VALIDACAO-DECKLINK.md](VALIDACAO-DECKLINK.md).
2. **Os pedidos fazem fila atrás de uma preparação pesada.** Um `stop` pedido
   enquanto outra cena está a ser preparada só é atendido quando ela acabar
   (dezenas de milissegundos para uma imagem grande).
3. **O perfil da placa não é reposto ao fechar.** Se o motor mudou a Duo 2
   para pares, ela fica em pares.
4. **Uma saída perdida não se reabre sozinha**, nem uma que não tenha aberto no arranque. O Studio diz porquê; volta-se a aplicar as saídas.
5. **Uma só saída SDI por placa**, com 8 bits. Duas saídas independentes para
   fill e key a 10 bits ficam para quando houver uma placa que o justifique.
6. **Sem áudio, timecode nem dados auxiliares** na saída SDI.
7. **A leitura da gráfica é síncrona**: cada frame é copiado da gráfica para a
   memória no próprio passo. Se o ponto 7 da validação mostrar frames
   atrasados, o remédio é uma leitura com um frame de atraso.
8. **O instalador continua sem assinatura**: o Windows SmartScreen avisa ao instalar.

## Verificado à mão, sem teste automático

- A compilação sem o SDK (pasta de compilação à parte): compila, os testes das
  saídas passam e a lista de placas diz que não há suporte.
- `smartcg-engine --list-sdi` neste computador, sem controlador: escreve o
  motivo e sai com 0.
- Mutações para confirmar que os testes apanham erros: campos trocados, salto
  de recuperação desligado, alfa `straight` ignorado (4 testes falham) e uma
  pausa de 120 ms no fio de render ao entrar uma cena (6 frames perdidos, o
  teste falha).
