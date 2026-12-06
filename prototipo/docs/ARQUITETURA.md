# Arquitetura

## As três partes

```
┌──────────────────────── Smart Overlay (Electron) ────────────────────────┐
│  app/      janela principal, barra lateral, janelas de saída             │
│     │                                                                    │
│     ├── arranca e vigia ──►  engine/   motor: controlador, rundowns,     │
│     │                        playout, saída web, API                     │
│     │                                                                    │
│     └── mostra ──────────►  editor/    editor de grafismos               │
└──────────────────────────────────────────────────────────────────────────┘
                 tudo o que é do evento vive em  workspace/
```

- **app/** — a aplicação Windows. Arranca o motor como processo separado,
  mostra o controlador e o editor lado a lado com a barra lateral, e abre as
  janelas de saída.
- **engine/** — o nosso motor, que parte do SPX-GC (ver
  `engine/SMART_OVERLAY.md`). É um servidor web local: o controlador é uma
  página, a saída é outra (`/renderer`), e é por isso que o OBS, o vMix ou o
  Resolume a conseguem receber como fonte de browser. Também serve a API
  (`/so/api`) para controlo externo.
- **editor/** — páginas nossas. Não tocam no disco: pedem tudo à app.

## Porquê assim

- **Electron**, porque o motor é Node.js e o controlador e os grafismos são
  HTML. A app traz o seu próprio Node: na máquina do evento não se instala nada.
- **Motor em processo separado**, para que uma falha no controlador não feche a
  app nem as saídas, e vice-versa. Se o motor cair, a app volta a arrancá-lo
  (até 5 vezes por minuto) e recarrega o controlador e a saída.
- **Compatível com templates SPX**: o motor mantém o contrato dos templates
  (`SPXGCTemplateDefinition`, `update/play/stop/next`), por isso grafismos
  feitos noutras ferramentas para SPX ou CasparCG continuam a servir.
- **O que é nosso no motor está à parte** (`routes-smartoverlay.js`,
  `utils/so_*.js`) e o resto está marcado com `[Smart Overlay]`.
- **workspace/ separado do código**, para o código poder ser atualizado sem
  tocar em projetos, grafismos e configuração.

## Pasta de trabalho

Em desenvolvimento é `workspace/` dentro do projeto; numa instalação será a
pasta de dados do utilizador do Windows.

```
workspace/
  config.json                      configuração do motor (porta, resolução…)
  ASSETS/templates/smartoverlay/   grafismos feitos no editor
  DATAROOT/                        projetos e rundowns do controlador
  LOG/                             registos (motor-consola.log é o primeiro a ver)
  locales/                         traduções do motor (copiadas em cada arranque)
```

## Um grafismo do editor

```
ASSETS/templates/smartoverlay/<id>/
  project.json   a fonte editável (resolução, camadas, animação)
  index.html     o template que vai para o ar — gerado, não se edita à mão
  assets/        os PNG/SVG importados
```

O `index.html` segue o contrato dos templates SPX/CasparCG: declara os campos
em `window.SPXGCTemplateDefinition` e responde a `update(dados)`, `play()`,
`stop()` e `next()`. Quem o gera é `app/template-builder.js`.

## Como as partes falam

| De → para | Como |
|---|---|
| Barra lateral → app | `window.shellApi` (`app/preload-shell.js`) |
| Editor → app | `window.overlayApi` (`app/preload-editor.js`) |
| App → motor | HTTP local, API `/so/api` (`docs/API.md`) |
| Programas externos → motor | A mesma API `/so/api` |
| Motor → saídas | socket.io |

## Saídas

- **Ecrã externo**: janela sem moldura em ecrã inteiro nesse ecrã.
- **Sem ecrã externo**: janela de pré-visualização, para a saída nunca tapar o
  ecrã do operador.
- **Outros programas**: o endereço `http://<ip>:<porta>/renderer`.

A saída tem 20 camadas e desenha na resolução do evento (HD, 4K ou
personalizada, escolhida em Saídas); a app ajusta o zoom da janela para a
encaixar inteira no ecrã.
