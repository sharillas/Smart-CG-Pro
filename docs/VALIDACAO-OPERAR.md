# Ensaiar a janela de operação

A janela Operar foi testada por programas: os testes carregam nas teclas e
conferem o que o motor recebe, e um guião opera um alinhamento de ponta a
ponta e mata o motor a meio. O que nenhum teste confirma é se **dá jeito a
quem opera**. Esta lista é esse ensaio. Demora uns vinte minutos e faz-se com
um segundo monitor (ou com a placa SDI, quando estiver montada).

Anota o que te atrapalhar, mesmo que funcione: é para isso que serve.

## Antes de começar

1. Instala a versão 0.3.0 e abre o Studio.
2. Em **Saídas**, põe o segundo monitor em Fill e carrega em "Aplicar saídas".
3. Em **Operar**, o canto superior esquerdo deve dizer "Evento › Alinhamento"
   e a lista deve estar vazia.

## 1. Preparar um alinhamento

| Passo | O que deve acontecer |
|---|---|
| "Adicionar item" → Oráculo de exemplo | Aparece a linha 1, a Antevisão mostra o oráculo e o cursor fica no campo Nome |
| Escrever um nome, Enter, um cargo, Enter | A Antevisão acompanha o que escreves; no fim o teclado volta ao alinhamento |
| Ctrl+D, escrever outro nome, Enter, Enter | Linha 2, pronta em poucos segundos. Repete até teres cinco |
| Numa das linhas, pôr Tecla = F5 e Camada = 12 | A linha mostra "F5" e "C12" |
| Noutra, pôr Tempo no ar = 5 s | A linha mostra "5 s" |
| Arrastar uma linha para outro sítio; Alt+↑ e Alt+↓ | A ordem muda e os números acompanham |
| Delete numa linha, depois Ctrl+Z | A linha sai e volta ao mesmo sítio |

**Anota:** quanto tempo levaste a fazer cinco oráculos, e onde hesitaste.

## 2. Operar

| Passo | O que deve acontecer |
|---|---|
| Escolher a linha 1 e carregar em Espaço | O oráculo entra no monitor e no Programa; a linha fica "NO AR"; a Antevisão passa à linha 2 |
| Espaço outra vez | A linha 2 substitui a 1 na mesma camada |
| Shift+Espaço | O que está no ar sai, com a animação |
| F5 | O item da F5 entra na camada 12, sem mexer na Antevisão. F5 outra vez tira-o |
| Pôr no ar o item com 5 s | "No ar agora" mostra a contagem e o item sai sozinho |
| Com um item no ar, corrigir-lhe o nome | A linha fica "ALTERADO" e nada muda no ar. Ctrl+Enter troca o texto sem repetir a animação |
| Esc com o cursor num campo | Só sai do campo. Nada sai do ar |
| Esc com o cursor no alinhamento | Tudo sai do ar de imediato |
| Escrever um espaço num campo | Escreve um espaço. Nada vai para o ar |

**Anota:** se alguma tecla fez uma coisa que não esperavas.

## 3. Ver

| Passo | O que deve acontecer |
|---|---|
| Ligar "Margens" nos dois monitores | Duas linhas: a de fora a 3,5 % (ação), a de dentro a 5 % (grafismo) |
| Desligar "Xadrez" no Programa | O fundo fica preto |
| Fechar e abrir o Studio | As margens e o xadrez ficam como os deixaste |
| Ctrl+F, escrever parte de um nome | A lista fica só com os que têm esse texto; Enter escolhe o primeiro |

**Anota:** se os monitores parecem fluidos e se a imagem do Programa é a
mesma que sai no segundo monitor.

## 4. Quando corre mal

| Passo | O que deve acontecer |
|---|---|
| Com um item no ar, matar `smartcg-engine.exe` no Gestor de Tarefas | Em poucos segundos o grafismo volta ao monitor, sem animação de entrada; o alinhamento está igual, na mesma posição, e o item continua "NO AR" |
| Com um item no ar, matar `smartcg.exe` (o Studio) | O grafismo fica no ar. Ao abrir o Studio outra vez, está tudo como estava |
| Apagar a pasta de uma cena usada por um item | O item fica com "cena em falta" e o Espaço não o põe no ar |

## 5. Projetos

| Passo | O que deve acontecer |
|---|---|
| Clicar em "Evento › Alinhamento" | Abre a lista de projetos, com o alinhamento aberto marcado |
| "Novo projeto…" com o nome de um evento | Cria-o e passa a operar o seu alinhamento, vazio. O que estava no ar não sai |
| Voltar a abrir o projeto anterior | Os itens estão lá |
| Apagar um alinhamento que não esteja aberto | Pede confirmação com o nome; a pasta `lixo` da pasta de trabalho fica com ele |

## O que anotar se falhar

- O que fizeste, por ordem.
- O que esperavas e o que aconteceu.
- O ficheiro do dia em `Documentos\Smart CG Pro\registos\` (há um do motor e um da guarda).
