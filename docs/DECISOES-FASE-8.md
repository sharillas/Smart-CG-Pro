# Decisões da fase 8: cor e UHD

Versão 0.8.0. O desenho está em [`DESENHO-FASE-8.md`](DESENHO-FASE-8.md) e o guia em [`COR.md`](COR.md). Aqui fica o que se decidiu pelo caminho e os limites conhecidos.

| Decisão | Porquê | O que custa |
|---|---|---|
| A norma de cor é uma propriedade da **saída**, não da cena. | Um programa pode ir a uma saída SDR e a outra HDR ao mesmo tempo, e as cenas existentes ficam iguais. | O mesmo grafismo tem de ser convertido uma vez por saída: custo de um passo de shader por saída. |
| A conversão é um **passo único no shader de saída**, depois de desmultiplicar o alfa nas saídas straight. | As curvas de gama não são lineares: converter com a cor já multiplicada dá cores erradas nas bordas. | Nas saídas premultiplied converte-se o sinal multiplicado, que é o que o misturador soma: uma aproximação documentada em [`COR.md`](COR.md). |
| A mistura das camadas **não passa para luz linear**. | Obrigava a refazer texto, imagens e vídeo e mudava o aspeto de todas as cenas existentes. | As bordas translúcidas não são as de uma mistura em luz linear. |
| O **branco do grafismo** vai a 203 nits em PQ e a ~75 % em HLG. | É a referência do BT.2408 para grafismo SDR sobre HDR. | Quem quiser outro nível de branco não o pode escolher (fica para uma opção futura). |
| O **key só leva gama**, nunca norma de cor. | O key é um alfa, não uma cor. | — |
| A **gama legal** é 16–235 (8 bits). | É a que a placa recebe. | A de 10 bits (64–940) vem com os 10 bits. |
| A referência em **C++** da conversão vive no núcleo, e o teste do render compara o shader com ela. | Os valores conhecidos das normas (PQ 0,5807, HLG 0,75, vermelho em 2020) são testados sem GPU, e o shader fica preso a eles. | Uma matemática em dois sítios; o teste é que a mantém igual. |
| **Sem avisos do motor para HDR a 8 bits**; o Studio mostra uma nota na secção da placa SDI. | O motor não sabe se o misturador do outro lado precisa mesmo disto; recusar seria decidir por quem opera. | Quem usa só a API não é avisado: está em [`COR.md`](COR.md). |
| **8 bits por canal e sem metadados HDR** na placa. | A Duo 2 (a única placa disponível) não os faz com keyer; não se escreve o que não se pode ensaiar. | HDR em PQ/HLG por SDI pode mostrar degraus em degradés. |
| Os formatos **2160p** estão na tabela e nos modos 4K do DeckLink, **por validar**. | Só aparecem nas placas que os fazem; as constantes do SDK compilam, mas nunca correram numa placa. | O UHD fica "feito, por validar", como a saída SDI esteve até ser validada. |
| Os **osciloscópios medem o programa a compor**, não a saída com norma. | Mostram o que o operador desenhou, independentemente de cada saída ter a sua norma; uma só imagem serve para as várias saídas. | Não se vê num osciloscópio o efeito da norma de uma saída: para isso, o monitor de forma de onda do misturador. |
| Os osciloscópios são calculados **no motor, no processador, a 480 px de largura**, sobre o frame que já se lê para o monitor. | Fora do fio do ar e sem GPU a mais. | Resolução baixa: chega para níveis e cor, não para ver um pixel. |

## Limites conhecidos

- O HDR e o UHD não foram ensaiados numa placa. A conversão de cor está testada contra valores da norma; a saída UHD e os modos 4K só se confirmam com uma placa que os faça.
- O Studio pede o osciloscópio duas vezes por segundo enquanto a página das saídas está à vista; um motor muito ocupado pode saltar frames dos instrumentos (nunca do ar).
- Uma saída que se grava com norma ou gama fora do normal e é lida por uma versão anterior perde esses dois campos (as versões anteriores ignoram o que não conhecem).
