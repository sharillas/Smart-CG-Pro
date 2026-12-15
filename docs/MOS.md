# MOS: o Smart CG Pro ligado à redação

Desde a versão 0.9.0 o motor fala **MOS** (Media Object Server, versão 2.8, perfis 0 e 2). O sistema da redação (ENPS, iNEWS, Octopus, Dalet, Avid…), a que o MOS chama NCS, liga-se ao motor e envia-lhe os alinhamentos do jornal: cada história com os seus grafismos (oráculos, genéricos). O Smart CG Pro é o "MOS device".

**Estado:** feito e testado com um NCS simulado por TCP (UTF-16 e UTF-8). **Por validar num NCS real.** Se o teu sistema diz que o dispositivo não responde ou recusa uma mensagem, o campo `events` de `GET /api/mos` diz o que chegou e o que se respondeu.

## Ligar

O MOS vem **desligado**. Para o ligar, cria `mos.json` na pasta de trabalho e reinicia o motor (ou usa o botão "Reler o MOS" na página Sistema do Studio):

```json
{
  "enabled": true,
  "mosID": "smartcg.mos",
  "bind": "0.0.0.0",
  "upperPort": 10541,
  "lowerPort": 10540,
  "ncsIDs": ["enps"],
  "project": "MOS"
}
```

- `bind` é `127.0.0.1` por omissão (só a própria máquina). Para um NCS noutra máquina, põe o endereço da placa de rede ou `0.0.0.0`, e **abre as portas na firewall**. O MOS não tem autenticação: `ncsIDs` (se não estiver vazio) limita as mensagens aos `ncsID` listados, mas quem alcança a porta pode escrever nos alinhamentos. Põe-no só numa rede de produção.
- `upperPort` (10541) recebe os alinhamentos; `lowerPort` (10540) é a porta dos objetos, onde só se respondem batimentos e a identificação.
- Um valor inválido deixa o padrão e aparece em `problems`.

No NCS, regista o Smart CG Pro como dispositivo MOS com o `mosID` acima e as duas portas.

## O que se aceita

| Mensagem | O que faz |
|---|---|
| `heartbeat`, `reqMachInfo` | Responde (batimento e identificação) |
| `roCreate`, `roReplace` | Cria ou substitui o alinhamento desse `roID` |
| `roDelete` | Esvazia o alinhamento (nunca o apaga, para o que está no ar não ficar sem sítio) |
| `roStoryAppend`, `roStoryInsert`, `roStoryReplace`, `roStoryDelete`, `roStoryMove`, `roStorySwap` | Mudam as histórias |
| `roItemInsert`, `roItemReplace`, `roItemDelete`, `roElementAction` | Mudam os itens de uma história |
| `roMetadataReplace`, `roReadyToAir`, `roStat` | Respondem OK, sem fazer nada |
| outras `ro…` | Respondem com erro (NACK) e o motivo |

As mensagens vêm em UTF-16 (a norma, big ou little endian) ou UTF-8; o motor percebe qual vem e responde na mesma. O motor nunca inicia ligações.

## O que é um item

O `item` do MOS é um grafismo. O `mosPayload` diz a cena e os textos:

```xml
<item>
  <itemID>I1</itemID>
  <objID>oraculo-de-exemplo</objID>
  <mosPayload>
    <scene>oraculo-de-exemplo</scene>   <!-- opcional: sem ele, o objID é o id da cena -->
    <layer>10</layer>                    <!-- opcional: a camada da cena -->
    <duration>8</duration>               <!-- opcional: segundos no ar -->
    <name>Maria Antónia</name>           <!-- opcional: o nome que o operador vê -->
    <key>F2</key>                        <!-- opcional: atalho de teclado -->
    <field id="f0">Maria Antónia Lopes</field>
    <f1>Diretora de Produção</f1>        <!-- também se aceita o id como etiqueta -->
  </mosPayload>
</item>
```

Os campos também podem vir dentro de `<fields>…</fields>`. Uma cena que não existe entra como item com o problema "cena em falta" visível no alinhamento, em vez de recusar tudo.

## Como se trabalha

1. O NCS envia o alinhamento. No Studio, o projeto **MOS** passa a ter um alinhamento por `roID`, com o nome do `roSlug`. Abre-o como qualquer outro.
2. Cada história do NCS vira os seus itens no alinhamento, por ordem. Se o NCS reordena ou muda texto, o alinhamento aberto muda no sítio.
3. **O MOS nunca põe nada no ar.** Quem faz o take é o operador (ou o Companion, OSC, RossTalk). Um item que o NCS substitui e que continua o mesmo (mesmo `itemID` e mesma cena) **mantém o estado "no ar"**: o texto fica marcado como alterado (`dirty`) para o operador o atualizar.
4. O mapa entre ids do MOS e itens grava-se em `estado\mos.json`: depois de reiniciar o motor, o NCS continua a poder mudar o alinhamento.
5. Um item que o operador apagou à mão e o NCS volta a mexer não dá erro.

## Resolver problemas

- **Não liga:** `GET /api/mos` (ou a página Sistema) diz se as portas estão à escuta e porque não (porta ocupada, endereço inválido).
- **O NCS diz "NACK":** a resposta traz o motivo em texto. As causas comuns são um `roID` que não existe, uma mensagem de alinhamento na porta dos objetos (usa a porta 10541) ou um `ncsID` que não está na lista.
- **Textos com acentos errados:** verifica a codificação que o NCS anuncia; o motor aceita UTF-16 e UTF-8.
- **Muitas ligações:** o motor aceita até 8 ligações em simultâneo.
