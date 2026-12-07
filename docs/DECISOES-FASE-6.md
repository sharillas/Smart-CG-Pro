# Fase 6: decisões e limites

O que ficou decidido ao fechar a fase 6 (versão 0.6.0), e o que ainda não está provado.

## Decisões

- **Tudo desligado até o operador pedir.** OSC, RossTalk e tally só abrem a porta se `ligacoes.json` os ligar, e só em `127.0.0.1`. Uma porta ocupada não derruba o motor: aparece em `problems` e na página Sistema do Studio.
- **Uma ligação errada não desliga as outras.** Se `ligacoes.json` ou `fontes.json` tiverem um erro ao recarregar, fica a configuração anterior e o erro é mostrado.
- **O tally só dispara quando muda.** Um pacote repetido não repete a ação.
- **Uma fonte que falha mantém o último valor bom.** O ar nunca fica com um campo vazio por a folha estar bloqueada ou o servidor ter caído; o erro vê-se no estado da fonte.
- **O ar acompanha a folha sem repetir a animação.** A atualização de uma fonte muda o texto do que está no ar, não volta a entrar.
- **O módulo do Companion é nosso**, em Node, e só fala com o motor da própria máquina (a API só escuta em `127.0.0.1`).

## Limites conhecidos

- Os modelos `{{fonte.caminho}}` aplicam-se aos itens do alinhamento (pôr no ar, antevisão, atualizar), não a pedidos diretos a `/api/playout`.
- Os ficheiros de dados são lidos no fio principal do motor, e só quando a data ou o tamanho mudam. Ficheiros muito grandes têm o limite de 2 MB.
- Uma folha aberta no Excel pode ficar bloqueada: a fonte mostra o erro e mantém o último valor até o ficheiro voltar a abrir.
- Os GPI físicos (contactos) não estão cobertos: só RossTalk e tally por rede.
- XML, SQL, RSS e WebSocket como fonte de dados ficam para depois.

## Por validar com equipamento e programas verdadeiros

- OSC, RossTalk e tally com um misturador real (os testes usam sockets na própria máquina).
- O módulo do Companion num Companion verdadeiro e com um Stream Deck (os testes usam um motor simulado).
- Fontes em endereços http(s) de terceiros, incluindo uma folha do Google publicada como CSV.
