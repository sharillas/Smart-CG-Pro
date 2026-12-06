# Motor do Smart Overlay

Este motor parte do SPX-GC (`sharillas/SPX-GC`, fork de `TuomoKu/SPX-GC`),
versão 1.4.1, commit `8bb7ec4` de 2026-06-16, © 2020– Tuomo Kulomaa, licença
MIT. O `LICENSE.txt` desta pasta é o aviso original e tem de acompanhar
sempre o código.

Já não é uma cópia intacta: é o nosso motor. Os nomes técnicos que os
templates e as integrações usam ficaram como estavam, para manter a
compatibilidade com templates feitos para SPX (Loopic, Ferryman, CasparCG):
`window.SPXGCTemplateDefinition`, as mensagens `SPXMessage2Client` do
socket.io, os ficheiros `spx_*.js` e a API `/api/v1`.

## O que é nosso

| Ficheiro | O que faz |
|---|---|
| `routes/routes-smartoverlay.js` | API própria em `/so/api` (ver `docs/API.md`) |
| `utils/so_limits.js` | Número de camadas e leitura da resolução |
| `utils/so_state.js` | Regista o que está no ar em cada camada |
| `static/ajuda.html` | Ajuda local, sem internet |
| `static/img/so-*` | Logótipo e ícones |
| `ASSETS/templates/smartoverlay/`, `DATAROOT/Exemplo/` | Conteúdo de exemplo (gerado por `scripts/gerar-exemplo.js`) |

## O que mudou no código original

- **Sem ligações para fora.** Saíram o pedido de avisos a `smartpx.fi`, o
  envio de estatísticas de utilização e o registo no SPX. O motor não fala
  com nenhum servidor externo.
- **Sem marca SPX** na interface, nas traduções, na consola e nos ficheiros
  gravados. Saíram as lojas, as promoções, a marca d'água e as saudações
  sazonais.
- **20 camadas** na saída web (eram 5). O limite está em `utils/so_limits.js`.
- **Resolução personalizada** (`LARGURAxALTURA`), além de HD, 4K e AUTO.
- **`/gc/playout` e `addTemplateToProfile` exportados** em
  `routes-application.js`, para a API os reutilizar.
- Alterações pontuais estão marcadas no código com `[Smart Overlay]`.

## O que saiu

- O pack de templates de demonstração `softpix` (trazia marca SPX e um tipo
  de letra de uma empresa terceira), o projeto `MyFirstProject`, os plugins
  `spxLinks` e `welcomeOverlay`.
- README, notas de versão e capturas de ecrã do SPX-GC.

## Por fazer

- A API `/api/v1` herdada continua com 22 endpoints a responder 501.
- A tradução portuguesa tem expressões do português do Brasil.
- O texto da interface mistura português e inglês.
