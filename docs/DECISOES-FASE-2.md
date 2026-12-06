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
| Se a placa estiver 2 segundos sem pedir frames, a saída dá-se por perdida. | Senão o render ficava preso à espera e a guarda relançava o motor inteiro. | Uma placa muito lenta a arrancar seria dada por perdida; volta-se a aplicar as saídas. |
| Voltar a aplicar uma saída numa placa já em uso fecha primeiro as saídas atuais; se as novas falharem, reabrem-se as anteriores. | Uma placa só pode estar aberta numa saída de cada vez. | Um instante sem saídas ao reaplicar. |
| Os contadores e a referência chegam ao estado de 12 em 12 frames; só a mudança de referência conta como mudança de estado. | Para não alocar memória em frames estáveis. | Os contadores chegam ao Studio com até meio segundo de atraso. |
| Há uma rota nova, `GET /api/outputs`, com as saídas tal como foram pedidas. | O Studio precisa do keyer e da fila para não os desfazer ao aplicar; o estado não os traz. | Nenhum. |
| O motor inicia o COM em modo multi-fio no fio principal e no de render. | As interfaces das placas usam-se de fios sem apartamento próprio. | Por confirmar com a placa (ponto 1 da validação cobre a abertura). |
| A página Sistema ficou como estava. | O formato, a referência e os contadores vivem na página Saídas, ao lado da escolha da placa. | Nenhum. |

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
4. **Uma saída perdida não se reabre sozinha.** Volta-se a aplicar as saídas.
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
