# Decisões da fase 9: integrações

Versão 0.9.0. O desenho está em [`DESENHO-FASE-9.md`](DESENHO-FASE-9.md); o guia do MOS em [`MOS.md`](MOS.md). Aqui fica o que se decidiu pelo caminho e os limites conhecidos.

| Decisão | Porquê | O que custa |
|---|---|---|
| O MOS vive **dentro do motor**, sobre o modelo de alinhamentos que já existe. | O motor já grava e valida os alinhamentos; mudar um alinhamento aberto é uma operação só. | O motor fica com um parser de XML e de MOS (pequenos, no núcleo, testados sem rede). |
| Um **leitor de XML mínimo próprio** (sem DTD, entidades nem namespaces). | O MOS usa um subconjunto simples de XML; evitámos uma dependência nova e o risco de entidades externas. | Mensagens com construções XML raras são recusadas com um motivo claro. |
| **O MOS nunca põe nada no ar.** | A redação cria a lista; quem decide o que sai é o operador. | O NCS não "dispara" grafismos (os perfis 3 e 4 do MOS ficam de fora). |
| **Um substituir não perde o ar**: os itens que continuam (mesmo `itemID` e cena) mudam no sítio e mantêm o estado. | Uma correção da redação a meio de um jornal não pode tirar um oráculo do ar. | O texto no ar pode ficar diferente do item (`dirty`) até o operador o atualizar. |
| `roDelete` **esvazia** o alinhamento em vez de o apagar. | O operador pode tê-lo aberto, com itens no ar. | Fica um alinhamento vazio que se apaga à mão. |
| O **mapa de ids** grava-se em `estado\mos.json`. | O motor reinicia-se (o guarda) e o NCS não repete o `roCreate`. | Um ficheiro de estado a mais. |
| Começa **desligado e em 127.0.0.1**; sem autenticação própria (só a lista `ncsIDs`). | Uma porta TCP aberta que escreve nos alinhamentos não deve existir sem querer. | Quem usa o MOS tem de o ligar e de proteger a rede. |
| A **porta dos objetos** só responde a batimentos e identificação, e recusa mensagens `ro…` dizendo a porta certa. | É o que o MOS prevê para essa porta; o erro explica o engano comum. | — |
| A entrada SDI serve **só de fundo aos monitores** do Studio e **nunca vai às saídas**. | O objetivo é ver o grafismo sobre a câmara; entregar vídeo de entrada às saídas é outro produto (e outro risco). | A imagem tem a qualidade dos monitores (decimada até 960 px de largura, 8 bits). |
| O fundo mistura-se no shader (`modo 6`): `cor + fundo × (1 − alfa)`. | O compósito é premultiplied; é a soma certa do misturador. | Um passo de shader a mais só nos monitores. |
| A conversão **UYVY → BGRA** é inteira, no núcleo, com decimação. | Corre fora do fio do ar, é testável sem placa e não pede GPU. | Sem filtragem de croma: chega para ver, não para medir cor. |
| O fundo ao Programa e à Antevisão é a **mesma entrada**. | Uma placa de entrada chega; a antevisão e o programa mostram o mesmo fundo. | Não se pode ter dois sinais diferentes por monitor. |
| A entrada abre-se à escolha e **fica gravada** em `definicoes.json` (chave `input`). | O operador não reconfigura em cada arranque. | Se a placa mudar de sítio, a escolha (por `persistentId`) segue-a; se desaparece, aparece como pedida e não aberta. |

## Limites conhecidos

- O **MOS** está por validar num NCS real (ENPS, iNEWS…). Cada NCS tem as suas manias; o registo de eventos e as respostas com motivo servem para as afinar.
- A **entrada SDI** está por validar na placa: o que a Duo 2 permite em simultâneo (saídas e entrada nos mesmos conectores) depende do perfil da placa, e um conector ocupado dá "este conector está ocupado".
- Sem **áudio**, sem 10 bits e sem HDR na entrada.
- Adiados: **Bluefish444** (sem SDK nem placa, como o AJA) e a **entrega direta GPU→placa** (mede-se antes de se mexer).
