# Smart CG Pro

Gerador de caracteres para emissões ao vivo: oráculos, marcadores e outros grafismos, com saída em fill e key.

É um programa nativo para Windows (C++, Direct3D 11 e Qt). Não usa HTML nem tecnologia web.

## Estado

Versão 0.1.0. Põe oráculos e outros grafismos no ar pela placa gráfica, com fill e key, comandados pelo Studio ou pela API. As saídas SDI (Blackmagic DeckLink e AJA) vêm a seguir.

## Instalar

Corra `SmartCGPro-0.1.0-setup.exe`. Instala para o utilizador atual, sem pedir administrador, e traz tudo o que precisa (Qt e runtime de C++). Precisa do Windows 10 (22H2) ou 11, de 64 bits, e de uma placa gráfica com Direct3D 11.

Na primeira vez, o Studio cria a pasta de trabalho em `Documentos\Smart CG Pro` com uma cena de exemplo.

## Usar

1. Em **Saídas**, escolha o sinal de cada ecrã (Fill, Fill straight ou Key) e carregue em "Aplicar saídas". Num ecrã que não é o principal, a saída ocupa o ecrã inteiro.
2. Em **Operar**, escolha a cena, preencha os campos e carregue em "Pôr no ar" (ou Espaço). "Tirar do ar" faz a animação de saída; Esc limpa tudo de imediato.

Cada cena é uma pasta dentro de `cenas\`, com um `scene.json`. Veja `exemplos\cenas\oraculo-de-exemplo`.

Outros programas (o Companion, por exemplo) comandam o motor pela API: ver `docs/API.md`.

## Os três programas

| Programa | O que faz |
|---|---|
| `smartcg.exe` | Studio: a janela do operador |
| `smartcg-engine.exe` | Motor: camadas, composição, saídas e API |
| `smartcg-guard.exe` | Guarda: relança o motor se ele cair |

## Compilar

Precisa do Visual Studio 2022 Build Tools (C++), do Windows SDK e do Qt 6.8 (com `qtwebsockets` e `qthttpserver`). Os caminhos estão em `scripts\env.bat`.

```
scripts\build.bat      compila para build\
scripts\test.bat       compila e corre todos os testes
scripts\package.bat    faz o instalador em dist\ (precisa do Inno Setup 6)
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
| `render/` | Composição Direct3D 11, texto, imagens e o passo de fill e key |
| `outputs/` | Saídas: ecrã e relógio interno |
| `engine/` | O motor: ciclo de frames, API e diário do que está no ar |
| `guard/` | A guarda |
| `studio/` | O Studio |
| `exemplos/` | Cenas de exemplo |
| `tests/e2e/` | Testes de ponta a ponta |
| `installer/` | Instalador (Inno Setup) |
| `docs/` | Requisitos, desenho do motor e API |
| `prototipo/` | A versão 0.2.0 em Electron, guardada como referência |

## Licença

MIT. Ver `LICENSE`. As licenças do software de terceiros estão em `installer/LICENCAS-TERCEIROS.txt`.
