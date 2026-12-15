# Fase 9: integrações

Versão 0.9.0. O que traz: o Smart CG Pro passa a falar **MOS** com um sistema de redação (ENPS, iNEWS, Octopus, Dalet, Avid), e a **antevisão** pode ser vista **sobre uma entrada SDI** (o grafismo sobre a imagem real da câmara). O Bluefish444 e a entrega direta GPU→placa ficam adiados.

## O que fica decidido

### MOS

1. **O Smart CG Pro é um dispositivo MOS** (um "MOS device"): o sistema de redação (o NCS) liga-se a ele e envia-lhe os alinhamentos da redação. Cada alinhamento do NCS (um "running order") vira um alinhamento do Smart CG Pro, num projeto à parte ("MOS"), que o operador abre e opera como qualquer outro.
2. **Mensagens aceites** (perfis 0 e 2 do MOS, na versão 2.8): `heartbeat`, `reqMachInfo`, `roCreate`, `roReplace`, `roDelete`, `roStoryAppend`, `roStoryInsert`, `roStoryReplace`, `roStoryDelete`, `roStoryMove`, `roStorySwap`, `roItemInsert`, `roItemReplace`, `roItemDelete` e `roElementAction` (inserir, substituir, apagar, mover e trocar histórias; inserir, substituir e apagar itens). `roMetadataReplace`, `roReadyToAir` e `roStat` respondem-se com OK sem fazer nada. O resto de `ro…` responde com um erro claro; o que não é pedido (as respostas do NCS às nossas) não tem resposta.
3. **O que é um item**: o `item` do MOS é um grafismo. Diz que cena é e que textos leva num `mosPayload` (ver [`MOS.md`](MOS.md)): `<scene>`, `<layer>`, `<duration>`, `<name>` e os campos, como `<field id="f0">…</field>` ou diretamente `<f0>…</f0>`. Sem `<scene>`, o `objID` é o id da cena. Uma cena que não existe entra como item com o problema "cena em falta" visível, em vez de recusar o alinhamento todo.
4. **O NCS manda, o operador opera.** O MOS não põe nada no ar: só cria, muda e apaga itens. Quem põe no ar é o operador (ou o Companion, o OSC…). Um item que o operador apagou à mão e o NCS volta a mexer é tratado sem erro.
5. **Um substituir não perde o ar**: quando o NCS substitui uma história, os itens que continuam a existir (mesmo `itemID` e mesma cena) mudam no sítio e mantêm o id e o estado "no ar"; só os que desapareceram saem do alinhamento.
6. **Transporte**: duas portas TCP, como diz o MOS: 10541 (alinhamentos, a "upper") e 10540 (objetos, a "lower", onde só se responde aos batimentos e à identificação). As mensagens vêm em UTF-16 (a norma) ou UTF-8; o motor percebe qual vem e responde na mesma. Começa **desligado**, e por omissão só escuta em 127.0.0.1; liga-se em `mos.json`.
7. **O mapa entre ids do MOS e itens do alinhamento** grava-se em `estado/mos.json`: depois de reiniciar o motor, o NCS continua a poder mudar o alinhamento.
8. **Validação**: sem um NCS à mão, o MOS fica "feito, por validar num NCS real". O teste de ponta a ponta liga-se por TCP como um NCS (em UTF-16 e em UTF-8).

### Antevisão sobre uma entrada SDI

9. Uma placa DeckLink com entrada pode fornecer o sinal de fundo da **antevisão** (e do programa nos monitores do Studio): em vez do xadrez, o grafismo vê-se sobre a imagem da câmara. É só para o operador ver: nunca chega às saídas.
10. A entrada abre-se à escolha (`POST /api/input`), com deteção automática do formato, e fecha-se com `{"input":null}`. Fica gravada em `definicoes.json`. Só se pode usar uma placa em que a entrada não esteja ocupada pela saída (na Duo 2 as quatro ligações SDI são independentes: a entrada 1 e a 2 servem para isto; a saída usa as outras duas, ver [`VALIDACAO-DECKLINK.md`](VALIDACAO-DECKLINK.md)).
11. O formato da entrada não tem de ser o da saída: a imagem é escalada ao tamanho da composição, sem a deformar.
12. Sem validação possível no cloud (o SDK só existe no PC): feito, por validar na placa.

### Adiado

13. **Bluefish444**: sem SDK e sem placa. Como o AJA, faz-se quando houver uma placa para validar.
14. **Entrega direta GPU→placa**: depende da marca da gráfica e da placa; hoje a saída copia o frame para a memória e a placa lê-o. Mede-se antes de se mexer (a validação da fase 7 foi com a cópia).

## Abordagens consideradas

- **MOS como programa à parte** (gateway que fala com a API do motor): separava o código, mas para cada alteração teria de reconstruir o alinhamento por comandos `add`/`edit`/`remove`, sem poder mudar tudo de uma vez (e sem um rastreio dos ids). Rejeitada.
- **MOS dentro do motor, sobre o alinhamento** (escolhida): o motor já grava e valida os alinhamentos, e mudar um alinhamento aberto é uma operação só (`changeExternally`), que mantém o que está no ar.
- **Fazer do MOS um novo tipo de fonte de dados** (como as folhas de cálculo): perde a estrutura (histórias, itens) e o que o NCS apaga ou reordena.

## Ordem de trabalho

1. Núcleo: leitor de XML mínimo; `mos.h` (mensagens, codificação, respostas); o alinhamento muda "por fora" (`changeExternally`); o `MosGateway`.
2. Motor: o serviço TCP (`mos.json`), `GET/POST /api/mos`.
3. Studio: o estado do MOS na página Sistema.
4. Entrada SDI: captura DeckLink, textura de fundo na antevisão, `POST /api/input`.
5. Documentação (`MOS.md`, API, requisitos), teste de ponta a ponta, versão 0.9.0, revisão, envio.
