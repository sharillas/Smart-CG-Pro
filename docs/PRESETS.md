# Presets

Um preset é uma cena já desenhada, pronta a servir de ponto de partida. Em **Editor**, "Nova" abre uma janela com as
categorias à esquerda, as miniaturas ao centro e, em baixo, a descrição, os campos e o nome da cena. Escolhe-se um
preset (ou "Cena em branco"), dá-se o nome e carrega-se em "Criar cena": a cena fica na pasta `cenas\` como qualquer
outra, para mudar as cores, o texto, os tamanhos e as animações no Editor. O preset original não muda.

## A biblioteca que vem com o programa

São desenhos originais deste projeto, feitos só com formas e texto (sem imagens nem tipos de letra que o Windows não
traga: usam "Segoe UI"). Estão em `biblioteca\`, ao lado do programa, e geram-se com
[`ferramentas/presets/gerar_biblioteca.py`](../ferramentas/presets/gerar_biblioteca.py). Todos têm 1920×1080 e entram
com a animação de que o género precisa; no Editor muda-se.

### Marcadores

| Preset | O que é | Campos |
|---|---|---|
| Marcador clássico | Canto superior esquerdo: equipas, golos e tempo de jogo. | Equipa da casa, Golos da casa, Golos do visitante, Equipa visitante, Tempo |
| Marcador central | Pílula ao centro, em cima, com o tempo numa etiqueta por baixo. | Equipa da casa, Golos da casa, Golos do visitante, Equipa visitante, Tempo |
| Marcador inferior | Barra larga em baixo, com os golos em blocos amarelos e o tempo ao meio. | Equipa da casa, Golos da casa, Tempo, Golos do visitante, Equipa visitante |
| Marcador de sets | Duas linhas com três sets: ténis, voleibol, padel. | Jogador 1, Jogador 2, Set 1 · jogador 1, Set 1 · jogador 2, Set 2 · jogador 1, Set 2 · jogador 2, Set 3 · jogador 1, Set 3 · jogador 2 |

### Oráculos

| Preset | O que é | Campos |
|---|---|---|
| Barra clássica | Barra azul com uma risca ciano, o nome e o cargo. | Nome, Cargo |
| Faixa limpa | Faixa branca com sublinhado laranja; revela-se da esquerda. | Nome, Cargo |
| Duas linhas | Só texto sobre um fundo escuro suave, com uma linha entre o nome e o cargo. | Nome, Cargo |
| Cartão redondo | Cartão de cantos redondos com um círculo para as iniciais. | Iniciais, Nome, Cargo |
| Banda larga | Banda escura a toda a largura, com o local à direita. | Nome, Cargo, Local |
| Etiqueta lateral | Um bloco de cor com uma etiqueta (ENTREVISTA, DIRETO…) ao lado do nome. | Etiqueta, Nome, Cargo |

### Títulos e avisos

| Preset | O que é | Campos |
|---|---|---|
| Título central | Título grande ao centro, com subtítulo e um traço de cor. | Título, Subtítulo |
| AO VIVO | Selo vermelho no canto superior direito, com um ponto. | Texto |
| Hora e local | Pequeno cartão no canto superior direito com a cidade e a hora. | Local, Hora |
| Última hora | Rótulo vermelho e uma barra branca com a notícia, numa só linha. | Rótulo, Notícia |
| Citação | Cartão claro com aspas grandes, a frase numa só linha e o autor. | Frase, Autor |
| Patrocinador | Cartão branco no canto inferior direito: «Oferecido por…». | Rótulo, Patrocinador |
| Local e data | Legenda no canto inferior esquerdo com o local e a data. | Local, Data |
| Lista de quatro | Quadro à direita com um título e quatro linhas de nome e valor. | Título, Linha 1 · nome, Linha 1 · valor, Linha 2 · nome, Linha 2 · valor, Linha 3 · nome, Linha 3 · valor, Linha 4 · nome, Linha 4 · valor |

### Animados

Estes entram e saem elemento a elemento: cada peça tem o seu atraso, por isso as linhas abrem, os blocos deslizam em
cascata e os textos sobem de dentro de uma linha. A saída é a entrada ao contrário, pela ordem inversa: o último a
entrar é o primeiro a sair. Todos os campos são editáveis.

| Preset | O que é | Campos |
|---|---|---|
| Barra que abre | Uma linha abre, o painel sobe a partir dela e o nome e o cargo entram a seguir. | Nome, Cargo |
| Blocos em cascata | Dois blocos deslizam da esquerda, um atrás do outro: branco para o nome, laranja para o cargo. | Nome, Cargo |
| Linha e texto | Só texto sobre um véu escuro: o nome sobe de dentro de uma linha que se desenha. | Nome, Cargo |
| Pílula expansiva | Um círculo com as iniciais aparece e a pílula abre a partir dele. | Iniciais, Nome, Cargo |
| Duas barras | A barra escura do nome vem da esquerda e a laranja do cargo vem da direita. | Nome, Cargo |
| Listras de cor | Três listras de cor abrem uma a seguir à outra e o painel escuro desce por baixo delas. | Nome, Cargo |
| Terço central | Nome e cargo centrados, com duas linhas que se abrem do meio para os lados. | Nome, Cargo |
| Nome grande | Nome em letras grandes sobre um bloco de cor que se abre, com uma etiqueta branca por baixo. | Nome, Cargo |
| Marcador de ténis | Duas linhas com o serviço (●), três sets e os pontos do jogo em curso: ténis e padel. | Jogador 1, Jogador 2, Serviço · jogador 1 e 2, Set 1 a 3 · jogador 1 e 2, Jogo · jogador 1 e 2 |
| Marcador com compensação | O marcador clássico com uma etiqueta amarela por baixo do tempo para o tempo de compensação. | Equipa da casa, Golos da casa, Golos do visitante, Equipa visitante, Tempo, Compensação |
| Marcador em cascata | O marcador clássico com cada peça a entrar por si: o fundo abre, as equipas deslizam e o tempo cai. | Equipa da casa, Golos da casa, Golos do visitante, Equipa visitante, Tempo |
| Marcador lateral | Quadro vertical à esquerda, uma linha por equipa, com o tempo numa etiqueta por cima. | Tempo, Equipa da casa, Golos da casa, Equipa visitante, Golos do visitante |
| Marcador de cantos | Uma equipa em cada canto de cima e o tempo ao meio; cada bloco vem do seu lado. | Equipa da casa, Golos da casa, Tempo, Equipa visitante, Golos do visitante |
| Título com régua | Título e subtítulo com uma régua vertical de cor que se desenha primeiro. | Título, Subtítulo |
| Faixa de notícias | Rótulo vermelho, barra branca com a manchete e uma linha de apoio, e um filete por baixo. | Rótulo, Manchete, Apoio |
| Capítulo | Um número grande, uma linha e o título do capítulo. | Número, Título, Subtítulo |
| Classificação animada | Quadro à direita com cinco linhas que entram em cascata. | Título e, por linha, nome e valor |
| Estatística | Um número enorme que sobe, uma legenda e um traço que se desenha por baixo. | Valor, Legenda |
| Créditos | Dois pares de função e nome, centrados, que entram um a um. | Função 1, Nome 1, Função 2, Nome 2 |
| Redes sociais | Pílula no canto inferior esquerdo com a rede e o utilizador; abre a partir de um círculo. | Rede, Utilizador |
| Contagem decrescente | Quatro blocos (dias, horas, minutos, segundos) sob um título, que entram em cascata. | Título, Dias, Horas, Minutos, Segundos |
| Rodapé de notícias | Rótulo, manchete numa só linha e a hora, numa barra a toda a largura em baixo. | Rótulo, Manchete, Hora |
| Redes em linha | Três pílulas lado a lado em baixo, cada uma com uma rede e um utilizador; abrem uma a seguir à outra. | Rede e Utilizador, por pílula (1 a 3) |
| Pontos de conversa | Quadro à esquerda com um título e quatro pontos que entram um a um. | Título, Ponto 1 a 4 |
| Rodapé deslizante | Rótulo, hora e uma faixa de manchetes que corre sem parar da direita para a esquerda. | Rótulo, Manchetes, Hora |
| Redes em rotação | Uma pílula em baixo que muda sozinha de rede de quatro em quatro segundos: três redes, cada uma com o seu utilizador. | Rede e Utilizador, por rede (1 a 3) |

**A contagem decrescente não tem relógio.** Os blocos mostram o que os campos dizem: o operador escreve os valores, ou
ligam-se a uma fonte de dados com `{{fonte.caminho}}` (um ficheiro ou endereço que se atualiza, ver [`FONTES.md`](FONTES.md)).
O texto do «Rodapé de notícias» também não corre; para uma faixa que corre, há o «Rodapé deslizante» (texto que corre,
`marquee`) e, para uma pílula que vai trocando de rede sozinha, as «Redes em rotação» (animação em ciclo, `segments.loop`):
ver [`CENAS.md`](CENAS.md).

Os textos de exemplo são genéricos (CASA, VISITANTE, "Nome do local"): trocam-se pelos campos, no Operar.

## Porque não há presets do vMix, do SPX-GC ou do Loopic

Os títulos do vMix e os modelos do Loopic são conteúdo de terceiros, com direitos próprios, e os modelos do SPX-GC são
páginas HTML, que este projeto não usa. Por isso a biblioteca não os copia nem os converte: desenham-se de raiz,
nos mesmos géneros (oráculos, marcadores, avisos). O que é teu, e que podes usar, entra pela pasta dos presets do
utilizador, descrita a seguir.

## Os teus presets

O motor lê também a pasta `presets\` da pasta de trabalho (`Documentos\Smart CG Pro\presets`). Cada preset é uma pasta
com o mesmo conteúdo de uma cena: um `scene.json` ([formato](CENAS.md)) e, se tiver imagens, uma pasta `assets\`.

Para fazer um preset a partir de uma cena tua:

1. Copia a pasta da cena, de `cenas\<nome>\`, para `presets\`.
2. Se quiseres, junta um `preset.json` ao lado do `scene.json`:

```json
{ "category": "Os meus oráculos", "description": "A barra do meu canal, com o logótipo.", "order": 10 }
```

`category` agrupa-o na janela (sem ele, fica em "Os meus presets"); `description` aparece por baixo das miniaturas;
`order` ordena dentro da categoria (por omissão 1000; depois, por nome). O preset aparece na janela "Nova" da próxima
vez que a abrires: não é preciso reiniciar. Uma pasta que o motor não consiga ler é ignorada, sem estragar as outras.

Os presets de quem usa `preset` na API (`POST /api/scenes`) têm o id `meus/<pasta>`; os da biblioteca, `biblioteca/<pasta>`.
A miniatura é uma aproximação desenhada pelo Studio: o motor é que desenha a cena a valer, e as imagens não aparecem nela.
