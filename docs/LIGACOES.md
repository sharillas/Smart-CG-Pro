# Ligações: comandar o Smart CG Pro de fora

O alinhamento pode ser comandado por **OSC**, **RossTalk** e **tally TSL UMD 3.1**, sem o Studio aberto. Cada
disparo faz o mesmo que o botão correspondente no Studio, pelo mesmo caminho (a mesa de operação), com os mesmos
erros, e fica gravado na sessão.

Tudo está **desligado por omissão**. Nada escuta na rede até `ligacoes.json`, na pasta de trabalho, o pedir. E
escuta só em `127.0.0.1`, a não ser que se diga outro endereço em `bind`.

O estado de cada leitor vê-se no Studio, em **Sistema**, e em `GET /api/links` ([`API.md`](API.md)).

## O ficheiro `ligacoes.json`

```json
{
  "osc":      { "enabled": true,  "port": 5702 },
  "rosstalk": { "enabled": true,  "port": 7788 },
  "tally":    { "enabled": false, "port": 4003 },
  "bindings": [
    { "when": { "rosstalk": "GPI 1" },                         "do": { "command": "take" } },
    { "when": { "osc": "/botao/5" },                           "do": { "command": "toggle", "item": "i5" } },
    { "when": { "tally": { "source": 3, "state": "on" } },     "do": { "command": "take", "item": "i7" } },
    { "when": { "tally": { "source": 3, "state": "off" } },    "do": { "command": "out",  "item": "i7" } }
  ]
}
```

| Campo | O que é |
|---|---|
| `osc`, `rosstalk`, `tally` | `enabled` (falso por omissão), `port` (1024 a 65535) e `bind` (um endereço IPv4; por omissão `127.0.0.1`) |
| `bindings` | Até 500 ligações. Cada uma diz **quando** (`when`) e **o que faz** (`do`) |

Um `do` é uma ação: o mesmo corpo JSON que `POST /api/rundown` aceita, com duas adições, `key` e `clear`. Pode ser
uma lista de ações: correm por ordem e param na primeira que falha.

Depois de mudar o ficheiro, carrega em **Reler ligações** no Studio (Sistema), ou faz
`POST /api/links` com `{"command":"reload"}`. Se o ficheiro estiver estragado, ficam as ligações que já estavam e o
problema aparece no Studio. Ligações com erro são saltadas e as outras funcionam.

## OSC (UDP, porta 5702)

Aceita mensagens e *bundles* OSC 1.0. Os argumentos `i`, `f`, `s`, `T`, `F` e `N` são percebidos. Um pacote que não
se percebe é contado como recusado e ignorado.

Já vem com um espaço de endereços próprio, sem configurar nada:

| Endereço | O que faz |
|---|---|
| `/smartcg/take` | Põe no ar o item da antevisão. Com um texto como argumento (`"i4"`), põe esse item |
| `/smartcg/out` | Tira o último que entrou. Com um texto (`"i4"`), tira esse |
| `/smartcg/next`, `/smartcg/previous` | Passa a antevisão ao item seguinte ou ao anterior |
| `/smartcg/clear` | Limpa tudo |
| `/smartcg/key/F3` ou `/smartcg/key 3` | O que a tecla F3 faz (põe e tira o item que a tem) |
| `/smartcg/item/i4/take`, `…/out`, `…/toggle`, `…/update` | A ação sobre o item `i4` |
| `/smartcg/item/i4/field/f1 "texto"` | Muda o campo `f1` do item (sem mexer no ar; depois usa `update`) |

Os botões enviam o valor 1 ao carregar e 0 ao largar (ou só `T`/`F`). **Largar não dispara nada**: só o carregar
conta. Mensagens sem argumentos também contam como carregar.

Os teus próprios endereços fazem-se com `bindings`: `{ "when": { "osc": "/botao/5" }, "do": {…} }`. Uma ligação do
operador ganha a uma embutida com o mesmo endereço.

## RossTalk (TCP, porta 7788)

Linhas de texto terminadas em CR, LF ou CRLF. O Smart CG Pro percebe:

- `GPI n` (n de 1 a 999);
- `CC banco:página:botão`, o carregar de um botão do painel.

O resto das linhas (o RossTalk tem muitos comandos de outros equipamentos) é recusado e contado. Linhas com mais de
256 caracteres descartam-se. Aceita até 8 ligações ao mesmo tempo.

O RossTalk só diz "carreguei no botão", por isso o que isso faz diz-se numa ligação:
`{ "when": { "rosstalk": "GPI 1" }, "do": { "command": "take" } }`. Sem ligação, a linha é percebida e ignorada.

## Tally (UDP, porta 4003)

O protocolo **TSL UMD 3.1**, o que a maioria dos misturadores envia: pacotes de 18 bytes com o endereço (a *fonte*,
de 0 a 126) e as quatro lâmpadas. O Smart CG Pro dispara **quando a lâmpada muda** de estado, não a cada repetição
do pacote: o misturador repete o estado de poucos em poucos segundos, e um item não pode entrar duas vezes.

```json
{ "when": { "tally": { "source": 3, "state": "on" } },  "do": { "command": "take", "item": "i7" } }
{ "when": { "tally": { "source": 3, "lamp": 2, "state": "off" } }, "do": { "command": "out", "item": "i7" } }
```

`lamp` é de 1 a 4 (por omissão 1: o tally vermelho). A primeira vez que se vê uma fonte já acesa conta como
acender.

## Acções

Qualquer corpo de `POST /api/rundown` serve (`take`, `out`, `toggle`, `update`, `next`, `previous`, `cursor`,
`edit`…) e ainda:

| Ação | O que faz |
|---|---|
| `{"command":"key","key":"F2"}` | O que a tecla F2 faz: põe no ar o item que a tem, ou tira-o se já lá está. 404 se nenhum item a tem |
| `{"command":"clear"}` | Limpa tudo o que está no ar |

## Segurança

- Tudo desligado e só em `127.0.0.1` até se pedir outra coisa. Para receber de outro computador, põe
  `"bind": "0.0.0.0"` (ou o IP da placa de rede) **e só numa rede de produção que controlas**: o OSC e o RossTalk
  não têm palavra-passe, e quem os alcança opera o alinhamento.
- Um pacote que não se percebe nunca chega ao ar: é recusado e conta-se em "recusados".
- Se a porta já estiver ocupada, o leitor não abre, o motor continua e o Studio diz porquê.
- Um dilúvio de pacotes não prende o motor: lê-se em lotes, entre pedidos da API.

## Ver o que se passa

No Studio, **Sistema → Ligações e fontes de dados** mostra, para cada leitor, onde escuta, quantos disparos recebeu,
quantos recusou, e o último disparo (cumprido, ou o motivo de ter falhado). Com `GET /api/links` há também os 30
últimos disparos.
