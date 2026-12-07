# Smart CG Pro

Controla o motor do Smart CG Pro pela sua API (REST e WebSocket, só na própria máquina por omissão).

## Ligação

- **Servidor**: o endereço do motor. `127.0.0.1` se o Companion corre no mesmo computador.
- **Porta**: a da API do motor (5700 por omissão). O WebSocket usa a porta seguinte.

O motor só aceita ligações da própria máquina. Para o Companion correr noutro computador, é preciso um túnel
(por exemplo SSH); o motor não abre a API à rede.

## Ações

Pôr no ar o seguinte (ou um item), tirar do ar, anterior, seguinte, alternar um item, carregar numa tecla F,
atualizar o que está no ar, limpar tudo, escolher o item da antevisão e pôr uma cena no ar diretamente.

## Feedbacks

Item no ar, item na antevisão, tecla F no ar, motor ligado, alguma coisa no ar.

## Variáveis

`preview`, `last_taken`, `on_air_count`, `on_air_titles`, `rundown`, `project`, `items`, `engine_version`.

## Presets

Take, Out, Seguinte, Anterior, Atualizar, Limpar tudo e um botão por tecla F1 a F12.
