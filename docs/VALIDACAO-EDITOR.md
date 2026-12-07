# Ensaiar o editor de cenas

O editor foi testado por programas: os testes clicam, arrastam e escrevem, e
conferem a cena que daí sai; um guião cria uma cena pela API, grava-a e
põe-na no ar. O que nenhum teste confirma é se **dá jeito a quem desenha**.
Esta lista é esse ensaio. Demora uns vinte minutos.

Anota o que te atrapalhar, mesmo que funcione.

## Antes de começar

1. Instala a versão 0.5.0 e abre o Studio.
2. Em **Saídas**, põe o segundo monitor em Fill e carrega em "Aplicar saídas".
3. Vai a **Editor** (o segundo ícone da faixa da esquerda, ou Ctrl+2). Carrega em **Cenas** por cima do palco: o "Oráculo de exemplo" deve estar na lista.

## 1. Abrir e mexer

| Passo | O que deve acontecer |
|---|---|
| Em **Cenas**, clicar em "Oráculo de exemplo" | O palco mostra o oráculo, igual ao que sai no monitor quando está no ar |
| Clicar na barra, no palco | Fica com uma moldura e oito pegas; as propriedades mostram a posição, o tamanho e a cor |
| Arrastá-la | Anda com o rato. Ctrl+Z devolve-a ao sítio de uma vez |
| Puxar uma pega | A barra muda de tamanho |
| Clicar no nome | Fica escolhido o texto (sem pegas); as propriedades passam a ser as de um texto |
| Setas, e Shift+setas | O texto anda 1 px, e 10 px |
| Mudar a cor da barra em "Escolher…" | O palco acompanha |
| "Margens" | Aparecem as duas margens de segurança |

**Anota:** se a imagem do palco acompanha o rato sem atraso que incomode.

## 2. Uma cena nova

| Passo | O que deve acontecer |
|---|---|
| "Nova", "Cena em branco", nome "Marcador" | Palco vazio, com a resolução da saída |
| "+ Retângulo", arrastar e acertar o tamanho | Aparece ao centro, já escolhido |
| "+ Texto"; em Propriedades escrever "0 – 0" | O texto aparece por cima |
| Em "Cena e campos", "Juntar campo", título "Resultado" | Aparece o campo |
| Escolher o texto; em Propriedades, Campo = Resultado | Na lista de elementos o texto passa a chamar-se "Resultado" |
| "+ Imagem" e escolher um logótipo PNG | A imagem aparece; em `cenas\marcador\assets\` está uma cópia |
| "Descer" com a imagem escolhida | Passa para trás do texto |
| "Esconder" e "Mostrar" | Desaparece e volta, sem se perder |

## 3. Animação

| Passo | O que deve acontecer |
|---|---|
| Sem nada escolhido, em Animação: Entrada = "Deslizar de baixo" | "▶ Entrada" mostra a cena toda a subir |
| Escolher o texto: Entrada = "Revelar da esquerda", Atraso = 0,3 s | "▶ Entrada": a cena sobe e o texto revela-se a seguir |
| Saída = "Desaparecer", sem nada escolhido | "▶ Saída" mostra a cena a sair e o palco volta à permanência |

**Anota:** se a lista de animações chega para o que costumas fazer, e o que
lhe falta.

## 4. Texto comprido

| Passo | O que deve acontecer |
|---|---|
| No oráculo de exemplo, escolher o nome e pôr Largura máxima = 600 | Nada muda se o nome couber |
| Escrever um nome muito comprido na caixa Texto | O nome aperta-se e fica dentro dos 600 px |

## 5. Gravar e usar

| Passo | O que deve acontecer |
|---|---|
| Ctrl+S no marcador | O título perde o "por gravar" |
| Em **Operar**, "Adicionar item" → Marcador | O painel Item tem o campo "Resultado" |
| Escrever "2 – 1" e Espaço | Entra no monitor, com a animação escolhida |
| Voltar ao **Editor**, mudar a cor do retângulo, sem gravar | O palco muda; o monitor não |
| Ir a Operar e voltar | O ícone do Editor na faixa da esquerda ganha uma bolinha laranja; a cena continua aberta com a alteração |
| Gravar | O que está no ar não muda. Tirar e voltar a pôr: entra com a cor nova |
| Mudar outra coisa e clicar noutra cena | Pergunta: Gravar, Não gravar ou Continuar a editar |
| "Duplicar", depois "Apagar" na cópia (botões por cima do palco) | A cópia abre-se; apagada, vai para `lixo\` |

## 6. SVG

| Passo | O que deve acontecer |
|---|---|
| No Editor, "+ Imagem" e escolher um `.svg` | Entra no palco ao tamanho do SVG, nítido |
| Esticar a imagem para o dobro | Continua nítida (não fica pixelizada) |
| Pôr a cena no ar com a saída em 4K (se tiveres) | O SVG sai nítido, sem soluços |
| Escolher um SVG com texto (`<text>`) | A imagem não entra e o editor diz porquê (anota a mensagem que aparecer) |

## 7. Script do Illustrator (precisa do Illustrator)

| Passo | O que deve acontecer |
|---|---|
| Documento de 1920 × 1080 com camadas `Fundo`, `Logo` e `#Nome` (um texto) | |
| Correr o script em SVG, escolher `Documentos\Smart CG Pro` | Aparece "Cena exportada" sem avisos |
| No Studio, Editor | A cena está na lista; o palco mostra o `Fundo` e o `Logo` onde estavam na prancheta |
| Painel Cena e campos | Há um campo "Nome" com o texto do Illustrator; o texto no palco tem o tipo de letra, o tamanho e a cor certos |
| Pôr no ar em Operar, escrever outro nome | O nome muda, o resto fica |
| Correr o script outra vez | Pergunta se substitui a cena; as camadas escondidas não aparecem |
| Repetir com PNG 2× | As imagens são nítidas e do mesmo tamanho no palco |

Se as posições estiverem fora (principalmente de cima para baixo), anota o
sistema de coordenadas do documento (Ficheiro › Preferências › Unidades) e guarda o `.ai`.

## 8. Presets

| Passo | O que deve acontecer |
|---|---|
| "Nova" | Abre uma janela com "Todos" e as categorias à esquerda, e miniaturas de 18 presets; a primeira é "Cena em branco" |
| Escolher "Oráculos" | Ficam só os oráculos; a descrição e os campos aparecem por baixo |
| Escolher "Barra clássica" | O nome da cena sugerido é "Barra clássica"; mudá-lo e escolher outro preset não o perde |
| "Criar cena" | A cena abre no palco, com a barra, a risca e os textos; "Cenas" já a lista |
| Em Operar, pôr essa cena no ar com Nome e Cargo | Sai com a entrada de baixo; o resultado condiz com a miniatura (os tipos de letra podem variar um pouco) |
| Experimentar um marcador e a "Lista de quatro" | Os campos têm títulos que se percebem; um nome comprido aperta-se em vez de sair da caixa |
| Copiar uma pasta de `cenas\` para `presets\` e abrir "Nova" | O preset aparece em "Os meus presets", sem reiniciar |
| Duplo clique num preset | Cria a cena logo, com o nome sugerido |

## 9. O que não deve acontecer

- O palco mostrar uma coisa e o monitor outra, para a mesma cena gravada.
- Editar mexer no Programa ou na Antevisão de Operar.
- Fechar o Studio com alterações por gravar sem perguntar.
- Uma cena gravada pelo editor que depois não entra no ar.

Se alguma destas acontecer, guarda a pasta `registos\` da pasta de trabalho e
a cena em causa.
