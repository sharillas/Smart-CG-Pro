# Ligação ao Adobe Illustrator

Ainda não há código aqui. Esta pasta guarda o plano.

## Objetivo

No Illustrator, escolher pranchetas ou camadas e enviá-las para o Smart Overlay
na resolução do evento, como SVG (vetor, serve qualquer resolução) ou PNG com
transparência, para aparecerem logo no editor.

## Caminhos possíveis

1. **Script + pasta vigiada.** Um script do Illustrator (`.jsx`, menu Ficheiro →
   Scripts) exporta as pranchetas para uma pasta que o Smart Overlay vigia.
   Funciona em qualquer versão do Illustrator e não depende de painéis.
   É o primeiro a fazer.
2. **Painel CEP.** Painel dentro do Illustrator com botão "Enviar para o Smart
   Overlay". É a tecnologia de painéis que o Illustrator suporta hoje, mas a
   Adobe está a retirá-la a favor do UXP.
3. **Plugin UXP.** O sucessor do CEP. À data (dezembro de 2026) não está aberto
   a programadores externos no Illustrator; passa a ser o caminho quando estiver.

## Do lado do Smart Overlay

Falta uma entrada de importação (pasta vigiada e/ou `POST /so/api/import`) que
receba os ficheiros e os ofereça no editor. Ver `docs/ROADMAP.md`, fase 3.
