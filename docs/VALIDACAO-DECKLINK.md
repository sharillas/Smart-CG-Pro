# Validar a saída SDI com a placa montada

A saída DeckLink foi escrita e testada contra uma **placa simulada**. Nenhuma
linha que fala com o controlador da Blackmagic correu ainda numa placa
verdadeira. Esta lista é o que falta confirmar, pela ordem em que convém
fazê-lo. Anota o que vires de diferente: cada ponto diz o que anotar.

## Antes de começar

1. Monta a DeckLink Duo 2 e instala o **Desktop Video** da Blackmagic
   (versão 16 ou mais recente). Reinicia o computador.
2. No **Desktop Video Setup**, confirma que a placa aparece e que o firmware
   está atualizado.
3. Liga os cabos do primeiro par:

   | Conector da placa | Vai para |
   |---|---|
   | **SDI 1** | Entrada de **key** do misturador |
   | **SDI 2** | Entrada de **fill** do misturador |
   | **REF** | A referência da régie (black burst ou tri-level), se houver |

4. No misturador, cria um keyer (DSK ou upstream) com essas duas entradas, em
   modo **pre-multiplied** (no ATEM: "Pre Multiplied Key" ligado).
5. Abre uma linha de comandos na pasta do programa e corre:

   ```
   smartcg-engine.exe --list-sdi
   ```

   Deve aparecer uma linha por saída com keyer, por exemplo
   `1: DeckLink Duo 2 (1) [externo interno] 1080p50 1080i50 …`.

   Se aparecer "o controlador Desktop Video da Blackmagic não está
   instalado", o passo 1 falhou. Se aparecer "nenhuma placa DeckLink com
   keyer encontrada", **anota** o que o Desktop Video Setup mostra em
   "Connector Mapping".

## Os oito pontos

### 1. A mudança de perfil

No Desktop Video Setup, põe o "Connector Mapping" da primeira saída em
**SDI 1** (um conector só). Fecha o Desktop Video Setup. No Studio, em
**Saídas → Placa SDI**, escolhe a placa, `1080p50`, keyer **Externo**, e
carrega em "Aplicar saídas".

- **Deve acontecer:** a saída abre em poucos segundos e o Desktop Video Setup
  passa a mostrar "SDI 1 & SDI 2".
- **Anotar se falhar:** a mensagem que o Studio mostra, e quanto tempo demorou.
  O programa espera 3 segundos pela mudança. Anota também se falhar à primeira
  e funcionar à segunda: é sinal de que a placa ainda não tinha acabado de mudar.
- **Ver também:** a lista de placas (`--list-sdi`) deve mostrar uma linha por
  par de conectores (duas na Duo 2), não quatro.

### 2. Os conectores do fill e do key

Põe um oráculo no ar e olha para as duas entradas do misturador em separado.

- **Deve acontecer:** SDI 2 mostra o grafismo a cores sobre preto (fill);
  SDI 1 mostra o mesmo recorte a branco sobre preto (key).
- **Anotar se falhar:** se estiverem trocados (fill no SDI 1), basta saber:
  corrige-se o texto do Studio e esta lista.

### 3. Fill e key alinhados

Com o keyer do misturador ligado sobre um vídeo em movimento, põe o oráculo no
ar e tira-o várias vezes, a olhar para as margens durante a animação.

- **Deve acontecer:** nenhuma franja preta nem clara a acompanhar o grafismo
  quando entra e sai. Repete em `1080p50` e em `1080i50`.
- **Anotar se falhar:** em que formato, e se a franja aparece do lado para onde
  o grafismo se move (key atrasado) ou do lado contrário (fill atrasado).

### 4. A ordem dos campos em 1080i

Em `1080i50`, põe o oráculo no ar e tira-o, a ver a animação num monitor
entrelaçado ou na saída do misturador.

- **Deve acontecer:** movimento fluido, como 50 imagens por segundo.
- **Anotar se falhar:** se o movimento tremer para trás e para a frente (um
  "pente" a vibrar), os campos estão trocados. É uma correção de uma linha.

### 5. Pre-multiplied e straight

Usa uma cena com uma zona meio transparente (ou baixa a opacidade de um
retângulo no `scene.json`).

- **Deve acontecer:** com alfa **Pre-multiplied** no Studio e "Pre Multiplied
  Key" ligado no misturador, as zonas meio transparentes ficam limpas. Com
  **Straight** no Studio e o key do misturador em modo linear (não
  pre-multiplied), também.
- **Anotar se falhar:** halos escuros ou claros à volta das letras, e com que
  combinação.

### 6. O keyer interno

Liga um sinal de vídeo ao **SDI 1** e um monitor ao **SDI 2**. No Studio,
escolhe keyer **Interno** e o formato do sinal que entra.

- **Deve acontecer:** o monitor mostra o vídeo que entra com o oráculo por
  cima, sem misturador.
- **Anotar se falhar:** se o vídeo passa mas o grafismo não aparece, se o
  grafismo aparece sobre preto, ou se as zonas meio transparentes ficam
  escuras demais (sinal de que a placa espera a cor por multiplicar).

### 7. Os frames atrasados e perdidos

Deixa a saída a correr 10 minutos em `1080p50`, com um oráculo a entrar e a
sair de vez em quando. Olha para **Saídas → Placa SDI**.

- **Deve acontecer:** "Atrasados: 0 · Perdidos: 0", ou um número muito pequeno
  logo ao arrancar que depois não sobe.
- **Anotar se falhar:** os dois números ao fim de 10 minutos, a fila escolhida
  e a carga da máquina. Se subirem, experimenta a fila em 4 ou 5.

### 8. A referência

Com o cabo de referência ligado, a secção deve dizer "Referência: presa".
Tira o cabo.

- **Deve acontecer:** passa a "Referência: livre" em menos de um segundo, e
  volta a "presa" ao ligar o cabo.
- **Anotar se falhar:** o que aparece em cada caso. Sem referência ligada,
  a placa usa o seu relógio interno e a saída funciona na mesma.

## Mais duas coisas, se houver tempo

- **A placa ocupada.** Com a saída SDI ativa, abre o Media Express da
  Blackmagic e tenta reproduzir para a mesma placa (ou o contrário: abre
  primeiro o Media Express e depois aplica a saída no Studio). O Studio deve
  dizer que a placa pode estar a ser usada por outro programa, sem cair.
- **O motor relançado.** Com um oráculo no ar por SDI, termina o processo
  `smartcg-engine.exe` no Gestor de Tarefas. A guarda relança-o e o oráculo
  deve voltar ao ar sem animação de entrada. **Anota** quanto tempo a saída
  ficou sem grafismo.

- **A saída perdida.** Com um oráculo no ar, desativa a placa no Gestor de
  Dispositivos (tirar um cabo não chega: a placa continua a pedir frames).
  O Studio deve dizer "Saída SDI PERDIDA" em cerca de um segundo, e o misturador
  deve deixar de receber o grafismo (não pode ficar parado no ar). **Anota** o
  que o misturador mostra nesse momento: preto, sem sinal, ou a última imagem.
- **Mexer num monitor com o SDI no ar.** Com a saída SDI ativa, muda o sinal de
  um ecrã na página Saídas e aplica. O fill e o key no misturador não podem
  falhar nem um instante, e os contadores não devem subir.

## O que fazer com o que anotares

Traz as notas tal como estão. Os pontos 2, 4 e 6 corrigem-se depressa quando
se sabe o que a placa faz de facto. Os pontos 3 e 7 dizem se o desenho aguenta
ou se é preciso mexer na forma como os frames chegam à placa.
