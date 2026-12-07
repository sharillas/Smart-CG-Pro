# Do Illustrator para o Smart CG Pro

O script `Exportar para Smart CG Pro.jsx` exporta o documento aberto no Illustrator para uma cena. Vem no instalador
em `ferramentas\illustrator\`; no código está em `ferramentas/illustrator/`.

## Instalar e usar

1. Copia o `.jsx` para a pasta de scripts do Illustrator (`Presets\pt_PT\Scripts`, dentro da pasta do programa), ou corre-o
   sem copiar: **Ficheiro › Scripts › Outro script…**
2. Desenha o grafismo na prancheta com o tamanho do evento (1920 × 1080, por exemplo). A **prancheta ativa** dá a
   resolução da cena.
3. Arruma o desenho em **camadas de topo**:
   - uma camada normal (`Fundo`, `Logo`…) vira uma **imagem**, na posição que tem na prancheta;
   - uma camada cujo nome comece por `#` (`#Nome`, `#Cargo`) vira um **campo de texto**: o nome sem o `#` é o título do
     campo, e o primeiro texto da camada dá o tipo de letra, o tamanho, a cor, o alinhamento e a posição;
   - as camadas escondidas ficam de fora. A ordem das camadas é a ordem de desenho (a de baixo desenha-se primeiro).
4. Corre o script, escolhe o formato das imagens e a pasta de trabalho do Smart CG Pro (por omissão
   `Documentos\Smart CG Pro`). A cena fica em `cenas\<nome do documento>\`.
5. Abre o Studio, vai a **Editor**: a cena está na lista (se o Studio já estava aberto, muda de página e volta).

## O que o script faz

| Escolha | Resultado |
|---|---|
| **SVG** (recomendado) | Cada camada vira um SVG do tamanho exato do seu conteúdo, com o texto em contornos. O motor desenha-o ao tamanho a que a cena sai: nítido em HD e em UHD |
| **PNG 1×** ou **2×** | Cada camada vira um PNG; a 2× tem o dobro dos píxeis e o motor reduz, para UHD |

A cena escrita tem uma entrada e uma saída em fade de 0,4 s, que se mudam no Editor.

## Limites

- Só se lê o **primeiro** texto de uma camada `#`; os outros ficam de fora (o aviso no fim diz o que foi saltado).
- O texto de uma camada normal passa a contornos: já não se pode mudar. Para um texto que mude, usa uma camada `#`.
- O texto de um campo é posicionado pela caixa do Illustrator, que não é a da linha do motor: ajusta no Editor se ficar
  uns píxeis fora.
- Só o texto da camada de topo conta: texto dentro de grupos ou sublayers não é lido.
- Os efeitos vivos do Illustrator (sombras, desfoques) exportam-se em SVG como filtros, que o motor lê, mas convém
  confirmar no Editor.
- **Este script nunca correu num Illustrator real**: o PC de desenvolvimento não tem nenhum. As contas (posições nos dois
  sentidos do eixo y, nomes, o JSON escrito) têm testes, e a cena que ele escreve é posta no ar pelo motor num teste de
  ponta a ponta; a parte que fala com o Illustrator fica para validares, com a lista em
  [`VALIDACAO-EDITOR.md`](VALIDACAO-EDITOR.md).
