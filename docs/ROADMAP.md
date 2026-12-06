# Plano

## Feito

### v0.1.0 — estrutura base
- App Windows que arranca o motor, mostra o controlador e fecha tudo ao sair.
- Saída em ecrã inteiro num ecrã externo, em janela, ou por endereço para
  OBS/vMix/Resolume.
- Editor mínimo: palco na resolução do evento, importar PNG/SVG, campos de
  texto, animação de entrada/saída, guardar como template, testar no ar.

### v0.2.0 — motor próprio
- Sem ligações a servidores externos e sem marca SPX; licença MIT.
- 20 camadas na saída (eram 5).
- Resolução personalizada para LED walls e formatos fora de 16:9.
- API própria em `/so/api`: estado das camadas, projetos, rundowns, play/stop
  por item, playout direto, pânico. Ver `docs/API.md`.
- Enviar um grafismo do editor para um projeto do controlador com um clique.
- Projeto e grafismo de exemplo próprios.

## A seguir

O destino é um CG profissional para broadcast com saída SDI Fill & Key: a
lista completa, com o ponto em que estamos, está em `docs/REQUISITOS.md`.
Ficou decidido fazer um motor de render nativo, de raiz, com o nome
**Smart CG Pro**: a versão 0.2.0 passa a protótipo. As fases do produto novo
estão em `docs/DESENHO-MOTOR-NATIVO.md`; as secções abaixo eram o plano do
protótipo e ficam só como registo.

### Módulo do Bitfocus Companion
- Módulo próprio sobre a API `/so/api`: botões por item do rundown com
  feedback de "no ar", play/stop/seguinte, pânico.

### Editor a sério
- Linha de tempo com keyframes (posição, escala, opacidade, máscara) e
  animações separadas de entrada, saída e passos intermédios.
- Formas, grupos, guias, margens de segurança, alinhar e distribuir.
- Fontes do evento embutidas no grafismo.
- Campos de imagem (logótipos, fotos) e dados dinâmicos (marcadores,
  cronómetros, folhas de cálculo).
- Modelos prontos: oráculo, marcador, relógio, ticker.
- Atualizar os itens já existentes nos rundowns quando o grafismo muda.

### Illustrator
- Ver `plugins/illustrator/README.md`.

### Interface
- Logótipo A em ciano: aplicado. Janela do operador com o design 3
  (Antevisão e programa), em ciano: por fazer.
- Controlador todo em português de Portugal.
- Reescrever a interface do operador com o nosso design.

### Produto
- Instalador Windows e atualizações automáticas.
- Saídas profissionais: key/fill, NDI, placas de vídeo.
