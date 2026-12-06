# Smart Overlay

> **Protótipo.** O produto passa a chamar-se **Smart CG Pro** e vai ter um
> motor de render nativo, sem HTML. Esta versão (0.2.0) fica como referência.
> Ver [docs/DESENHO-MOTOR-NATIVO.md](docs/DESENHO-MOTOR-NATIVO.md).

Grafismo ao vivo para eventos — oráculos, marcadores e afins — numa só
aplicação Windows: **operar**, **editar** e **saídas**.

Código aberto, licença MIT.

## Arrancar

É preciso o [Node.js](https://nodejs.org) 22 ou mais recente.

Duplo clique em `Iniciar Smart Overlay.bat`, ou numa linha de comandos:

```
npm install
npm start
```

O primeiro arranque descarrega o Electron.

## O que faz

- **Operar** — projetos, rundowns e play/stop dos grafismos, com atalhos de
  teclado.
- **Editor** — monta um grafismo com PNG/SVG e campos de texto na resolução do
  evento, testa-o no ar e envia-o para um projeto.
- **Saídas** — ecrã inteiro num ecrã externo, janela de pré-visualização, ou
  um endereço para OBS, vMix, Resolume e CasparCG. 20 camadas, em HD, 4K ou
  numa resolução personalizada (LED walls).
- **API** — controlo externo para Stream Deck, Bitfocus Companion e automação.
  Ver [docs/API.md](docs/API.md).
- **Sem internet** — não liga a nenhum servidor externo; funciona numa régie isolada.

## Pastas

| Pasta | O que é |
|---|---|
| `app/` | A aplicação (Electron): janelas, saídas, gestão do motor |
| `editor/` | O editor de grafismos |
| `engine/` | O motor: controlador, playout, saída web e API |
| `plugins/illustrator/` | Plano da ligação ao Illustrator |
| `docs/` | Arquitetura, API e plano |
| `scripts/` | Gerador do conteúdo de exemplo |
| `tests/` | Testes: `npm test` e `npm run smoke` |
| `workspace/` | Criada ao arrancar: configuração, grafismos, projetos, registos |

## Saber mais

- [Arquitetura](docs/ARQUITETURA.md)
- [API](docs/API.md)
- [Plano](docs/ROADMAP.md)
- [Requisitos de broadcast](docs/REQUISITOS.md)

## Licença e créditos

[MIT](LICENSE).

O motor parte do [SPX-GC](https://github.com/TuomoKu/SPX-GC), © 2020– Tuomo
Kulomaa, também sob licença MIT. Os templates feitos para SPX ou CasparCG são
compatíveis.
