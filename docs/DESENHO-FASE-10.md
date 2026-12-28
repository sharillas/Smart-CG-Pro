# Fase 10: animação em ciclo e texto que corre

Versão 0.10.0. O formato das cenas está em [`CENAS.md`](CENAS.md).

## Para quê

Uma cena tinha só entrada e saída: faixas de manchetes que correm e pílulas que trocam de rede sozinhas não se faziam. Esta fase acrescenta duas coisas, ambas no formato da cena, sem mudar nada do que já existe.

- **`segments.loop`**: um terceiro segmento, que se repete enquanto o grafismo está no ar.
- **`marquee`** num texto: o texto corre dentro da sua largura máxima.

## Decisões

| Decisão | Porquê | O que custa |
|---|---|---|
| O relógio do ciclo é a **idade da camada** (`age`), que já existia para o vídeo. | Não há estado novo no motor nem na API: a camada já a conta desde a entrada, em todos os estados. | O ciclo não recomeça quando a entrada acaba; as cenas desenham-se a contar com isso. |
| As pistas do ciclo **combinam-se** com as de entrada e saída. | Uma pílula pode aparecer (entrada) e trocar de rede (ciclo) com as mesmas regras. | Quem escreve à mão tem de saber que as opacidades se multiplicam. |
| O ciclo **corre também durante a saída**. | O grafismo sai tal como estava, sem salto. | — |
| `marquee` **exige `maxWidth`**; a cena é recusada sem ele. | O texto precisa de uma janela por onde passar; sem ela não há "fora". | Um erro claro em vez de um texto que foge do ecrã. |
| O texto que corre **não se aperta** e pinta-se **alinhado à esquerda** na textura; a posição vem do alinhamento da janela. | O aperto e o deslize não se misturam. | `align` define a janela, não o texto. |
| Desenham-se **duas cópias** do texto, com 120 px de intervalo (`kMarqueeGap`). | O texto sai por um lado e volta a entrar pelo outro sem buracos. | Intervalo fixo; não é uma propriedade da cena. |
| O recorte da janela é o mesmo mecanismo dos `clip*`. | Reaproveita o caminho já testado; os `clip*` da entrada continuam a funcionar sobre a janela. | — |
| O editor guarda o `loop` **como está** e só edita `marquee` (campo «Rolar», ativo quando há largura máxima). | Editar pistas de ciclo no editor é outro trabalho; a biblioteca já traz exemplos. | Não há editor visual de ciclos. |

## Limites conhecidos

- A **pré-visualização do editor** só avança o tempo do segmento, não a idade da camada: o ciclo e o texto que corre vêem-se no Operar e nas saídas, não no editor.
- Um texto que corre é rasterizado **inteiro** numa textura; um texto muito longo tem o limite de tamanho de textura da placa.
- Sem pausa nem sincronização de vários textos que correm: cada um conta desde a entrada da camada.
