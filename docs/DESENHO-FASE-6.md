# Desenho da fase 6: ligar o Smart CG Pro ao resto da régie

Estado: **aprovado** a 2026-12-07 (autonomia dada pelo autor: as decisões abaixo são minhas e estão marcadas).
Assenta em [`DESENHO-MOTOR-NATIVO.md`](DESENHO-MOTOR-NATIVO.md), na API da fase 4 ([`API.md`](API.md)) e nos
requisitos da secção 3 de [`REQUISITOS.md`](REQUISITOS.md).

## Para que serve

Num evento o operador de gráficos raramente está sozinho. O misturador de vídeo diz quando uma câmara entra, o
Stream Deck ou o Companion tem os botões da régie, e os resultados, as classificações e as notícias vêm de uma
folha de cálculo ou de um serviço na rede. Hoje o Smart CG Pro só obedece à sua própria API e só mostra o que se
escreve nos campos à mão.

Esta fase entrega três coisas:

1. **Disparos externos:** OSC, RossTalk e tally (TSL UMD) comandam o alinhamento sem o Studio.
2. **Fontes de dados:** ficheiros CSV e JSON, e endereços HTTP (incluindo uma folha do Google Sheets publicada
   como CSV), preenchem campos e mantêm no ar o que lá está, sem repetir a animação.
3. **Módulo do Companion próprio**, para os botões do Stream Deck.

## Objetivos

1. Um disparo OSC, RossTalk ou tally faz o mesmo que o botão correspondente no Studio, pelo mesmo caminho
   (a mesa de operação), com os mesmos erros e a mesma gravação da sessão.
2. O operador liga disparos a ações num ficheiro simples, sem programar.
3. Um campo de um item aceita referências a uma fonte (`{{placar.casa}}`) e o que está no ar acompanha a fonte.
4. Uma fonte que falha (ficheiro apagado, URL em baixo) nunca tira o grafismo do ar nem o deixa em branco:
   mantém-se o último valor bom e o problema aparece no estado.
5. O Companion mostra no botão o que está no ar e o que vem a seguir.

## Fora do âmbito

- **GPI físico** (contactos): precisa de hardware. O RossTalk `GPI n` é aceite como mensagem, não há leitura de
  entradas físicas.
- **Autenticação OAuth** do Google (leitura de folhas privadas): usa-se a folha publicada como CSV.
- **SQL, RSS, XML e WebSocket como fonte**: ficam para depois. O motor de fontes está feito para os juntar sem
  mexer no resto, mas não entram agora.
- **Respostas elaboradas aos disparos:** o OSC e o RossTalk são só de entrada; o estado vê-se pela API e pelo
  WebSocket, que já existem.
- **Editar ligações e fontes no Studio:** nesta fase editam-se os ficheiros; o Studio mostra o estado de cada
  ligação e de cada fonte.
- **Tally de saída** (avisar o misturador de que o CG está no ar): o WebSocket e o módulo do Companion já dizem o
  que está no ar.

## O que tornaria isto um falhanço

- Abrir uma porta na rede sem o operador ter pedido. Tudo o que escuta fica **desligado** até o ficheiro de
  ligações o ligar, e escuta em `127.0.0.1` a não ser que se peça outra coisa.
- Um pacote malformado (ou hostil) a rebentar o motor ou a pôr um grafismo no ar. Cada leitor recusa o que não
  percebe e conta a recusa.
- Uma fonte lenta ou em baixo a travar o render, o alinhamento ou a API. A rede nunca é esperada no fio de
  render nem no dos pedidos.
- Um valor que muda a meio de um evento e leva o texto no ar a piscar ou a repetir a animação.
- Um disparo duplicado (o misturador repete o tally) a pôr o mesmo item no ar duas vezes.

## Desenho

### Disparos

Três leitores, todos do fio principal do Qt (o mesmo que atende a API), sem fios novos:

| Protocolo | Transporte | Porta por omissão | O que lê |
|---|---|---|---|
| OSC 1.0 | UDP | 5702 | Mensagens e bundles. Tipos `i`, `f`, `s`, `T`, `F`, `N`. Os outros argumentos saltam-se |
| RossTalk | TCP | 7788 | Linhas de texto terminadas em CR, LF ou CRLF: `GPI n`, `CC banco:página:botão` e `XPN`-ignorado |
| Tally TSL UMD 3.1 | UDP | 4003 | Pacotes de 18 bytes: endereço, os dois tallies e o texto |

O OSC tem um espaço de endereços próprio, sem configurar nada (`/smartcg/take`, `/smartcg/item/i3/toggle`,
`/smartcg/key/F2`, `/smartcg/clear`…). O RossTalk e o tally só dizem "carreguei no botão 3" ou "a fonte 2 está no
ar", e o que isso faz diz-se numa **ligação**.

Uma ligação é um par *quando → faz*, e *faz* é o mesmo corpo JSON que a API do alinhamento já aceita:

```json
{ "when": { "rosstalk": "GPI 1" },              "do": { "command": "take" } }
{ "when": { "osc": "/botao/5" },                "do": { "command": "toggle", "item": "i5" } }
{ "when": { "tally": { "source": 3, "state": "on" } },  "do": { "command": "take", "item": "i7" } }
{ "when": { "tally": { "source": 3, "state": "off" } }, "do": { "command": "out", "item": "i7" } }
```

Duas ações novas, por não existirem na API do alinhamento: `{"command":"key","key":"F2"}` (o que a tecla F2 faz) e
`{"command":"clear"}` (limpa tudo). A API REST ganha as duas também, para o Companion usar o mesmo vocabulário.

O tally só dispara quando o estado **muda** (o TSL repete o estado a cada poucos segundos). Um OSC ou RossTalk
repetido dispara de cada vez: são botões.

### Fontes de dados

Um ficheiro `fontes.json` na pasta de trabalho lista as fontes:

```json
{ "version": 1, "sources": [
  { "id": "placar",  "kind": "file", "location": "C:\\Evento\\placar.csv", "interval": 2 },
  { "id": "meteo",   "kind": "url",  "location": "https://exemplo.pt/meteo.json", "interval": 60 },
  { "id": "classif", "kind": "url",  "location": "https://docs.google.com/spreadsheets/d/…/pub?output=csv", "interval": 30 }
] }
```

O formato (CSV ou JSON) deduz-se da extensão ou do tipo do conteúdo; pode forçar-se com `"format"`.

Cada fonte reduz-se a uma tabela plana de **caminho → texto**:

- **CSV:** a primeira linha são os nomes das colunas. `placar.casa` é a coluna `casa` da primeira linha de dados;
  `placar[3].casa` a da terceira (conta-se a partir de 1). `placar.#` é o número de linhas.
- **JSON:** os objetos juntam-se com `.` e as listas com `[n]` (a partir de 1): `meteo.main.temp`,
  `noticias[2].titulo`. Números e booleanos viram texto.

Num campo de um item escreve-se `{{caminho}}` no meio do texto (`{{placar.casa}} - {{placar.fora}}`). O item
guarda o modelo; o motor expande-o ao pôr no ar, na antevisão e sempre que a fonte muda. Referência que não existe
dá texto vazio e aparece como problema na fonte. Não há expressões nem formatação: o que a fonte diz é o que sai.

Quando uma fonte muda, o motor refaz os campos dos itens que estão no ar e **só se o resultado mudou** envia um
`update` à camada (sem repetir a animação, como o botão "Atualizar" do Studio).

A rede faz-se em segundo plano (`QNetworkAccessManager` é assíncrono; os ficheiros leem-se só quando a data de
alteração muda). Os limites são fixos: 2 MB por fonte, 5 s de tempo limite, 50 fontes, 10 000 caminhos por fonte,
intervalo entre 1 s e 1 h. Só `http` e `https`; sem redirecionamentos para outros esquemas.

### Módulo do Companion

Uma pasta `ferramentas/companion-module-smartcg/` com um módulo Node (o formato que o Companion exige; não faz
parte do motor nem do instalador). Liga-se à API REST e ao WebSocket do motor.

- **Ações:** pôr no ar o seguinte, tirar, anterior, seguinte, alternar um item, carregar numa tecla F, atualizar,
  limpar tudo e pôr uma cena no ar diretamente.
- **Feedbacks:** item no ar, item na antevisão, "motor ligado".
- **Variáveis:** título do item da antevisão, do último que entrou e quantos estão no ar.
- **Presets** prontos: Take, Out, Seguinte, Anterior, Limpar e um botão por tecla F1…F12.

Os pedidos e a decisão do que mostrar vivem em ficheiros sem dependência do Companion, e testam-se com o motor
simulado.

## Alternativas consideradas

| Alternativa | Porque não |
|---|---|
| Um fio por protocolo | O motor já tem um laço de eventos do Qt; mais fios são mais corridas e mais código para o que são três sockets de baixo tráfego |
| Os disparos a falarem diretamente com o playout | Teriam outro caminho para o ar, sem a mesa de operação: não gravavam a sessão, não avançavam a antevisão, não davam os mesmos erros |
| Ligar campos a dados no modelo da cena (formato v2) | Obrigava a mudar o editor, o formato e as cenas gravadas. O modelo `{{…}}` nos textos dos itens funciona já em tudo o que tem texto, incluindo cenas feitas por scripts |
| Folha do Google por API com OAuth | Um fluxo de autorização numa ferramenta que corre sem ecrã; a folha publicada como CSV resolve o caso real |
| Módulo do Companion em Rust ou em C++ | O Companion só carrega módulos Node |

## Decisões minhas (a rever se discordares)

1. Portas por omissão 5702 (OSC), 7788 (RossTalk, a porta habitual) e 4003 (TSL); todas desligadas até
   `ligacoes.json` as ligar.
2. `ligacoes.json` e `fontes.json` editam-se à mão; `POST /api/links` e `POST /api/data` com `reload` relêem-nos
   sem fechar o motor. O Studio só mostra o estado.
3. Modelos `{{fonte.caminho}}` nos textos em vez de campos ligados na cena.
4. O tally dispara só nas mudanças; o OSC e o RossTalk disparam de cada vez.
5. Uma fonte com erro mantém o último valor bom e nunca esvazia o que está no ar.
6. Versão **0.6.0** no fim da fase.
