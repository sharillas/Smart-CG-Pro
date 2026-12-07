#!/usr/bin/env python3
"""Gera a pasta biblioteca\\ do repositório: os presets que se instalam com o Smart CG Pro.

Todos são desenhos originais deste projeto (formas e texto, sem imagens nem tipos de letra que não venham com o
Windows). Os ficheiros gerados estão no git: quem instala não precisa de Python. Para mudar um preset, muda-se
este ficheiro e corre-se:

    python ferramentas/presets/gerar_biblioteca.py

Cada preset é uma pasta com scene.json (o formato de docs/CENAS.md) e preset.json (categoria, descrição, ordem).
"""
import json
import shutil
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[2] / "biblioteca"
W, H = 1920, 1080
FONTE = "Segoe UI"

ORACULOS, MARCADORES, TITULOS = "Oráculos", "Marcadores", "Títulos e avisos"


class Cena:
    def __init__(self, pasta, nome, categoria, descricao, ordem):
        self.pasta, self.nome, self.categoria, self.descricao, self.ordem = pasta, nome, categoria, descricao, ordem
        self.campos, self.nos = [], []
        self.entrada, self.saida = ("subir", 0.4), ("subir", 0.4)

    def campo(self, titulo, valor):
        identificador = "f%d" % len(self.campos)
        self.campos.append({"id": identificador, "title": titulo, "type": "text", "default": valor})
        return identificador

    def _no(self, tipo, nome, extra):
        no = {"id": "n%d" % len(self.nos), "kind": tipo, "name": nome}
        no.update(extra)
        self.nos.append(no)

    def rect(self, nome, x, y, w, h, cor, raio=None, opacidade=None):
        extra = {"x": x, "y": y, "width": w, "height": h, "fill": cor}
        if raio:
            extra["radius"] = raio
        if opacidade is not None:
            extra["opacity"] = opacidade
        self._no("rect", nome, extra)

    def elipse(self, nome, x, y, w, h, cor):
        self._no("ellipse", nome, {"x": x, "y": y, "width": w, "height": h, "fill": cor})

    def texto(self, nome, x, y, valor, tamanho, peso, cor, titulo=None, alinhar=None, largura=None):
        """Um texto. Com `titulo` é um campo que o operador preenche; sem ele, é texto fixo."""
        extra = {"x": x, "y": y, "text": valor, "fontFamily": FONTE, "fontSize": tamanho, "fontWeight": peso, "color": cor}
        if titulo:
            extra["field"] = self.campo(titulo, valor)
        if alinhar:
            extra["align"] = alinhar
        if largura:
            extra["maxWidth"] = largura
        self._no("text", nome, extra)

    def animar(self, entrada, saida=None, duracao=0.4):
        self.entrada = (entrada, duracao)
        self.saida = (saida or entrada, duracao)

    def _segmento(self, tipo, duracao, entrando):
        def pista(prop, de, para, suave):
            teclas = [{"t": 0, "v": de}, {"t": duracao, "v": para, "ease": suave}]
            return {"node": "*", "property": prop, "keys": teclas}

        suave = "easeOut" if entrando else "easeIn"
        faixas = []
        sobe = {"subir": ("offsetY", 80), "descer": ("offsetY", -80), "esquerda": ("offsetX", -240)}
        if tipo in sobe:
            prop, distancia = sobe[tipo]
            faixas.append(pista("opacity", 0 if entrando else 1, 1 if entrando else 0, suave))
            faixas.append(pista(prop, distancia if entrando else 0, 0 if entrando else distancia, suave))
        elif tipo == "aparecer":
            faixas.append(pista("opacity", 0 if entrando else 1, 1 if entrando else 0, suave))
        elif tipo == "revelar":
            faixas.append(pista("clipRight", 1 if entrando else 0, 0 if entrando else 1, suave))
        else:
            raise ValueError(tipo)
        return {"duration": duracao, "tracks": faixas}

    def escrever(self):
        pasta = RAIZ / self.pasta
        pasta.mkdir(parents=True)
        cena = {
            "format": "smartcg.scene", "version": 1, "id": self.pasta, "name": self.nome, "width": W, "height": H,
            "defaultLayer": 10, "fields": self.campos, "nodes": self.nos,
            "segments": {"in": self._segmento(self.entrada[0], self.entrada[1], True),
                         "out": self._segmento(self.saida[0], self.saida[1], False)},
        }
        ficha = {"category": self.categoria, "description": self.descricao, "order": self.ordem}
        for nome, conteudo in (("scene.json", cena), ("preset.json", ficha)):
            (pasta / nome).write_text(json.dumps(conteudo, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def oraculos():
    c = Cena("barra-classica", "Barra clássica", ORACULOS, "Barra azul com uma risca ciano, o nome e o cargo.", 10)
    c.rect("Barra", 120, 820, 1100, 170, "#12355B", 18)
    c.rect("Risca", 120, 820, 16, 170, "#3FC1F2")
    c.texto("Nome", 170, 832, "Maria Antónia Lopes", 64, 700, "#FFFFFF", "Nome", largura=1000)
    c.texto("Cargo", 172, 918, "Diretora de Produção", 36, 400, "#CFE3F5", "Cargo", largura=1000)
    yield c

    c = Cena("faixa-limpa", "Faixa limpa", ORACULOS, "Faixa branca com sublinhado laranja; revela-se da esquerda.", 20)
    c.rect("Faixa", 120, 836, 1000, 154, "#FFFFFF", 8, 0.94)
    c.rect("Sublinhado", 120, 982, 1000, 8, "#E4572E")
    c.texto("Nome", 160, 850, "Ricardo Santos", 54, 700, "#1B1B1F", "Nome", largura=920)
    c.texto("Cargo", 162, 926, "Repórter no local", 32, 400, "#55565C", "Cargo", largura=920)
    c.animar("revelar")
    yield c

    c = Cena("duas-linhas", "Duas linhas", ORACULOS, "Só texto sobre um fundo escuro suave, com uma linha entre o nome e o cargo.", 30)
    c.rect("Fundo", 120, 800, 1000, 220, "#000000", None, 0.35)
    c.texto("Nome", 160, 830, "Teresa Almeida", 70, 600, "#FFFFFF", "Nome", largura=920)
    c.rect("Linha", 160, 948, 600, 4, "#FFFFFF")
    c.texto("Cargo", 160, 960, "Presidente da Câmara Municipal", 34, 400, "#E8E8E8", "Cargo", largura=920)
    c.animar("aparecer")
    yield c

    c = Cena("cartao-redondo", "Cartão redondo", ORACULOS, "Cartão de cantos redondos com um círculo para as iniciais.", 40)
    c.rect("Cartão", 100, 790, 980, 200, "#1F1B2E", 40)
    c.elipse("Círculo", 130, 820, 140, 140, "#7C5CFF")
    c.texto("Iniciais", 200, 856, "JM", 64, 800, "#FFFFFF", "Iniciais", "center", 110)
    c.texto("Nome", 310, 818, "João Martins", 58, 700, "#FFFFFF", "Nome", largura=740)
    c.texto("Cargo", 312, 896, "Treinador principal", 34, 400, "#BDB6D6", "Cargo", largura=740)
    yield c

    c = Cena("banda-larga", "Banda larga", ORACULOS, "Banda escura a toda a largura, com o local à direita.", 50)
    c.rect("Banda", 0, 840, 1920, 180, "#0B0F1A", None, 0.92)
    c.rect("Risca", 0, 840, 1920, 6, "#F2B705")
    c.texto("Nome", 140, 862, "Dra. Helena Faria", 62, 700, "#FFFFFF", "Nome", largura=1100)
    c.texto("Cargo", 142, 948, "Investigadora principal", 34, 400, "#F2B705", "Cargo", largura=1100)
    c.texto("Local", 1780, 950, "Lisboa", 34, 400, "#9AA3B5", "Local", "right", 400)
    yield c

    c = Cena("etiqueta-lateral", "Etiqueta lateral", ORACULOS, "Um bloco de cor com uma etiqueta (ENTREVISTA, DIRETO…) ao lado do nome.", 60)
    c.rect("Etiqueta", 120, 850, 260, 130, "#E4572E")
    c.texto("Rótulo", 250, 890, "ENTREVISTA", 34, 800, "#FFFFFF", "Etiqueta", "center", 230)
    c.rect("Bloco do nome", 380, 850, 840, 130, "#14181F")
    c.texto("Nome", 420, 860, "Pedro Carvalho", 54, 700, "#FFFFFF", "Nome", largura=760)
    c.texto("Cargo", 422, 926, "Selecionador nacional", 32, 400, "#A9B1C0", "Cargo", largura=760)
    c.animar("esquerda")
    yield c


def marcadores():
    c = Cena("marcador-classico", "Marcador clássico", MARCADORES, "Canto superior esquerdo: equipas, golos e tempo de jogo.", 10)
    c.rect("Fundo", 80, 60, 800, 96, "#101626", 12)
    c.texto("Equipa da casa", 350, 85, "CASA", 40, 700, "#FFFFFF", "Equipa da casa", "right", 240)
    c.rect("Caixa golos casa", 370, 70, 70, 76, "#FFFFFF", 8)
    c.texto("Golos da casa", 405, 76, "0", 52, 800, "#101626", "Golos da casa", "center", 60)
    c.rect("Caixa golos visitante", 460, 70, 70, 76, "#FFFFFF", 8)
    c.texto("Golos do visitante", 495, 76, "0", 52, 800, "#101626", "Golos do visitante", "center", 60)
    c.texto("Equipa visitante", 550, 85, "VISITANTE", 40, 700, "#FFFFFF", "Equipa visitante", None, 210)
    c.rect("Caixa tempo", 770, 70, 100, 76, "#E4572E", 8)
    c.texto("Tempo", 820, 90, "00:00", 34, 800, "#FFFFFF", "Tempo", "center", 90)
    c.animar("descer")
    yield c

    c = Cena("marcador-central", "Marcador central", MARCADORES, "Pílula ao centro, em cima, com o tempo numa etiqueta por baixo.", 20)
    c.rect("Pílula", 560, 50, 800, 90, "#0E1117", 45, 0.95)
    c.texto("Equipa da casa", 820, 70, "CASA", 36, 700, "#FFFFFF", "Equipa da casa", "right", 240)
    c.texto("Golos da casa", 900, 62, "0", 54, 800, "#FFD23F", "Golos da casa", "center", 70)
    c.texto("Separador", 960, 62, ":", 48, 700, "#FFFFFF", None, "center")
    c.texto("Golos do visitante", 1020, 62, "0", 54, 800, "#FFD23F", "Golos do visitante", "center", 70)
    c.texto("Equipa visitante", 1100, 70, "VISITANTE", 36, 700, "#FFFFFF", "Equipa visitante", None, 240)
    c.rect("Etiqueta do tempo", 860, 138, 200, 40, "#FFD23F", 10)
    c.texto("Tempo", 960, 142, "1.ª parte", 26, 800, "#0E1117", "Tempo", "center", 180)
    c.animar("descer")
    yield c

    c = Cena("marcador-inferior", "Marcador inferior", MARCADORES, "Barra larga em baixo, com os golos em blocos amarelos e o tempo ao meio.", 30)
    c.rect("Barra", 360, 900, 1200, 100, "#14213D", 14)
    c.texto("Equipa da casa", 400, 922, "CASA", 46, 700, "#FFFFFF", "Equipa da casa", None, 360)
    c.rect("Caixa golos casa", 780, 900, 110, 100, "#FCA311")
    c.texto("Golos da casa", 835, 913, "0", 62, 800, "#14213D", "Golos da casa", "center", 90)
    c.texto("Tempo", 960, 925, "00:00", 40, 700, "#FCA311", "Tempo", "center", 130)
    c.rect("Caixa golos visitante", 1030, 900, 110, 100, "#FCA311")
    c.texto("Golos do visitante", 1085, 913, "0", 62, 800, "#14213D", "Golos do visitante", "center", 90)
    c.texto("Equipa visitante", 1520, 922, "VISITANTE", 46, 700, "#FFFFFF", "Equipa visitante", "right", 360)
    yield c

    c = Cena("marcador-de-sets", "Marcador de sets", MARCADORES, "Duas linhas com três sets: ténis, voleibol, padel.", 40)
    c.rect("Fundo", 80, 60, 620, 150, "#0C1B2E", 12)
    c.rect("Divisória", 80, 134, 620, 2, "#2A3F5F")
    c.texto("Jogador 1", 110, 76, "JOGADOR 1", 40, 700, "#FFFFFF", "Jogador 1", None, 300)
    c.texto("Jogador 2", 110, 144, "JOGADOR 2", 40, 700, "#FFFFFF", "Jogador 2", None, 300)
    for numero, x in ((1, 430), (2, 510), (3, 590)):
        c.texto("Set %d jogador 1" % numero, x, 76, "0", 44, 700, "#3FC1F2", "Set %d · jogador 1" % numero, "center", 60)
        c.texto("Set %d jogador 2" % numero, x, 144, "0", 44, 700, "#3FC1F2", "Set %d · jogador 2" % numero, "center", 60)
    c.animar("esquerda")
    yield c


def titulos():
    c = Cena("titulo-central", "Título central", TITULOS, "Título grande ao centro, com subtítulo e um traço de cor.", 10)
    c.rect("Fundo", 360, 440, 1200, 220, "#000000", None, 0.55)
    c.texto("Título", 960, 458, "Gala de Entrega de Prémios", 84, 700, "#FFFFFF", "Título", "center", 1120)
    c.texto("Subtítulo", 960, 566, "Teatro Nacional · 7 de dezembro", 40, 400, "#E0E0E0", "Subtítulo", "center", 1120)
    c.rect("Traço", 880, 640, 160, 6, "#3FC1F2")
    c.animar("aparecer")
    yield c

    c = Cena("ao-vivo", "AO VIVO", TITULOS, "Selo vermelho no canto superior direito, com um ponto.", 20)
    c.rect("Selo", 1560, 60, 300, 70, "#D7263D", 8)
    c.elipse("Ponto", 1580, 83, 24, 24, "#FFFFFF")
    c.texto("Texto", 1620, 76, "AO VIVO", 36, 800, "#FFFFFF", "Texto", None, 220)
    c.animar("aparecer")
    yield c

    c = Cena("hora-e-local", "Hora e local", TITULOS, "Pequeno cartão no canto superior direito com a cidade e a hora.", 30)
    c.rect("Cartão", 1560, 60, 300, 110, "#101626", 10, 0.92)
    c.texto("Local", 1710, 72, "LISBOA", 28, 600, "#9AA3B5", "Local", "center", 260)
    c.texto("Hora", 1710, 104, "21:30", 52, 800, "#FFFFFF", "Hora", "center", 260)
    c.animar("aparecer")
    yield c

    c = Cena("ultima-hora", "Última hora", TITULOS, "Rótulo vermelho e uma barra branca com a notícia, numa só linha.", 40)
    c.rect("Rótulo", 120, 880, 280, 90, "#D7263D")
    c.texto("Rótulo do aviso", 260, 908, "ÚLTIMA HORA", 34, 800, "#FFFFFF", "Rótulo", "center", 250)
    c.rect("Barra", 400, 880, 1400, 90, "#FFFFFF", None, 0.96)
    c.texto("Notícia", 430, 905, "Governo anuncia novas medidas para a próxima semana", 40, 700, "#14181F", "Notícia", None, 1340)
    c.animar("revelar")
    yield c

    c = Cena("citacao", "Citação", TITULOS, "Cartão claro com aspas grandes, a frase numa só linha e o autor.", 50)
    c.rect("Cartão", 360, 720, 1200, 260, "#F4EFE6", 20)
    c.texto("Aspas", 392, 690, "“", 180, 800, "#E4572E")
    c.texto("Frase", 480, 770, "Aqui vai a frase que quer pôr em destaque.", 44, 600, "#222222", "Frase", None, 1010)
    c.texto("Autor", 482, 884, "— Nome do autor", 32, 400, "#6B6B6B", "Autor", None, 1010)
    c.animar("subir")
    yield c

    c = Cena("patrocinador", "Patrocinador", TITULOS, "Cartão branco no canto inferior direito: «Oferecido por…».", 60)
    c.rect("Cartão", 1420, 900, 400, 110, "#FFFFFF", 12, 0.95)
    c.texto("Rótulo", 1620, 912, "OFERECIDO POR", 24, 600, "#6B6F7A", "Rótulo", "center", 360)
    c.texto("Patrocinador", 1620, 944, "A sua marca", 44, 800, "#14181F", "Patrocinador", "center", 360)
    c.animar("aparecer")
    yield c

    c = Cena("local-e-data", "Local e data", TITULOS, "Legenda no canto inferior esquerdo com o local e a data.", 70)
    c.rect("Fundo", 120, 900, 640, 100, "#14181F", 6, 0.9)
    c.rect("Risca", 120, 900, 8, 100, "#F2B705")
    c.texto("Local", 150, 908, "Nome do local, Cidade", 34, 700, "#FFFFFF", "Local", None, 580)
    c.texto("Data", 150, 952, "Sábado, 7 de dezembro · 20:30", 26, 400, "#F2B705", "Data", None, 580)
    c.animar("esquerda")
    yield c

    c = Cena("lista-de-4", "Lista de quatro", TITULOS, "Quadro à direita com um título e quatro linhas de nome e valor.", 80)
    c.rect("Quadro", 1300, 240, 520, 350, "#101626", 14, 0.95)
    c.texto("Título", 1330, 256, "CLASSIFICAÇÃO", 30, 800, "#F2B705", "Título", None, 460)
    nomes = (("Equipa A", "42"), ("Equipa B", "40"), ("Equipa C", "38"), ("Equipa D", "33"))
    for i, (nome, valor) in enumerate(nomes):
        y = 316 + i * 70
        c.texto("Nome %d" % (i + 1), 1330, y, nome, 34, 600, "#FFFFFF", "Linha %d · nome" % (i + 1), None, 340)
        c.texto("Valor %d" % (i + 1), 1790, y, valor, 34, 800, "#3FC1F2", "Linha %d · valor" % (i + 1), "right", 100)
        if i < len(nomes) - 1:
            c.rect("Divisória %d" % (i + 1), 1330, y + 56, 460, 2, "#2A3F5F")
    c.animar("esquerda")
    yield c


def main():
    if RAIZ.exists():
        shutil.rmtree(RAIZ)
    total = 0
    for grupo in (oraculos, marcadores, titulos):
        for cena in grupo():
            cena.escrever()
            total += 1
    print("biblioteca: %d presets em %s" % (total, RAIZ))
    return 0


if __name__ == "__main__":
    sys.exit(main())
