# Smart CG Pro

Gerador de caracteres para emissões ao vivo: oráculos, marcadores e outros grafismos, com saída em fill e key.

É um programa nativo para Windows (C++, Direct3D 11 e Qt). Não usa HTML nem tecnologia web.

## Estado

Em construção. Esta fase põe o primeiro oráculo no ar pela placa gráfica, com fill e key, comandado pelo Studio e pela API. As saídas SDI (Blackmagic DeckLink e AJA) vêm a seguir.

## Os três programas

| Programa | O que faz |
|---|---|
| `smartcg.exe` | Studio: a janela do operador |
| `smartcg-engine.exe` | Motor: camadas, composição, saídas e API |
| `smartcg-guard.exe` | Guarda: relança o motor se ele cair |

## Compilar

Precisa do Visual Studio 2022 Build Tools (C++), do Windows SDK e do Qt 6.8 (com `qtwebsockets` e `qthttpserver`). Os caminhos estão em `scripts\env.bat`.

```
scripts\build.bat
scripts\test.bat
```

A biblioteca `core` não depende do Windows e compila em Linux:

```
cmake -S . -B build-core -DSMARTCG_CORE_ONLY=ON
cmake --build build-core
ctest --test-dir build-core
```

## Pastas

| Pasta | Conteúdo |
|---|---|
| `core/` | Cenas, camadas, comandos e protocolo (sem Windows nem Qt) |
| `docs/` | Requisitos e desenho do motor |
| `prototipo/` | A versão 0.2.0 em Electron, guardada como referência |

## Licença

MIT. Ver `LICENSE`.
