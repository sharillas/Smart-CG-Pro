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
        self.entradas, self.saidas = {}, {}  # animação por elemento: id -> [(tipo, atraso, duração, distância)]
        self.ciclo = None  # (duração, pistas): o que se repete enquanto o grafismo está no ar

    def campo(self, titulo, valor):
        identificador = "f%d" % len(self.campos)
        self.campos.append({"id": identificador, "title": titulo, "type": "text", "default": valor})
        return identificador

    def _no(self, tipo, nome, extra):
        no = {"id": "n%d" % len(self.nos), "kind": tipo, "name": nome}
        no.update(extra)
        self.nos.append(no)
        return no["id"]

    def rect(self, nome, x, y, w, h, cor, raio=None, opacidade=None):
        extra = {"x": x, "y": y, "width": w, "height": h, "fill": cor}
        if raio:
            extra["radius"] = raio
        if opacidade is not None:
            extra["opacity"] = opacidade
        return self._no("rect", nome, extra)

    def elipse(self, nome, x, y, w, h, cor):
        return self._no("ellipse", nome, {"x": x, "y": y, "width": w, "height": h, "fill": cor})

    def texto(self, nome, x, y, valor, tamanho, peso, cor, titulo=None, alinhar=None, largura=None, corre=None):
        """Um texto. Com `titulo` é um campo que o operador preenche; sem ele, é texto fixo."""
        extra = {"x": x, "y": y, "text": valor, "fontFamily": FONTE, "fontSize": tamanho, "fontWeight": peso, "color": cor}
        if titulo:
            extra["field"] = self.campo(titulo, valor)
        if alinhar:
            extra["align"] = alinhar
        if largura:
            extra["maxWidth"] = largura
        if corre:
            extra["marquee"] = corre  # píxeis por segundo; precisa da largura máxima, que é a janela por onde o texto passa
        return self._no("text", nome, extra)

    def animar(self, entrada, saida=None, duracao=0.4):
        self.entrada = (entrada, duracao)
        self.saida = (saida or entrada, duracao)

    def repetir(self, duracao, pistas):
        """O ciclo da cena: `pistas` é uma lista de (nó, propriedade, [(t, valor), ...]). A primeira e a última chave de cada pista têm
        de ter o mesmo valor, senão o ciclo dá um salto quando recomeça."""
        self.ciclo = (duracao, [{"node": no, "property": prop, "keys": [{"t": t, "v": v} for t, v in teclas]} for no, prop, teclas in pistas])

    # --- Animação elemento a elemento -------------------------------------------------------------------------
    # Cada elemento entra e sai por si, com o seu atraso: é o que dá o efeito de cascata. Tipos:
    #   fade; da-esquerda, da-direita, de-baixo, de-cima (deslizam e aparecem);
    #   revela-direita (abre da esquerda para a direita), revela-esquerda, revela-cima (abre de baixo para cima),
    #   revela-baixo (abre de cima para baixo); sobe (revela-cima mais um pequeno deslize, para textos).
    def entra(self, ids, tipo, atraso=0.0, duracao=0.4, passo=0.0, distancia=None):
        for i, no in enumerate([ids] if isinstance(ids, str) else ids):
            self.entradas.setdefault(no, []).append((tipo, round(atraso + i * passo, 3), duracao, distancia))

    def sai(self, ids, tipo, atraso=0.0, duracao=0.3, passo=0.0, distancia=None):
        for i, no in enumerate([ids] if isinstance(ids, str) else ids):
            self.saidas.setdefault(no, []).append((tipo, round(atraso + i * passo, 3), duracao, distancia))

    def espelhar(self, duracao=0.3):
        """A saída de cada elemento é a sua entrada ao contrário, pela ordem inversa: o último a entrar é o primeiro a sair."""
        fim = max(a + d for lista in self.entradas.values() for (_, a, d, _) in lista)
        for no, lista in self.entradas.items():
            if no in self.saidas:
                continue
            for tipo, atraso, dur, dist in lista:
                self.saidas.setdefault(no, []).append((tipo, round((fim - atraso - dur) * 0.6, 3), duracao, dist))

    @staticmethod
    def _faixas_no(no, tipo, atraso, dur, dist, entrando):
        """As pistas de um elemento para um tipo de animação. Entrar vai do escondido ao repouso; sair, ao contrário."""
        suave = "easeOut" if entrando else "easeIn"

        def pista(prop, escondido, repouso):
            de, para = (escondido, repouso) if entrando else (repouso, escondido)
            teclas = [{"t": 0, "v": de}]
            if atraso > 0:
                teclas.append({"t": atraso, "v": de})
            teclas.append({"t": round(atraso + dur, 3), "v": para, "ease": suave})
            return {"node": no, "property": prop, "keys": teclas}

        deslocamentos = {"da-esquerda": ("offsetX", -(dist or 260)), "da-direita": ("offsetX", dist or 260),
                         "de-baixo": ("offsetY", dist or 90), "de-cima": ("offsetY", -(dist or 90))}
        cortes = {"revela-direita": "clipRight", "revela-esquerda": "clipLeft", "revela-cima": "clipTop", "revela-baixo": "clipBottom"}
        if tipo == "fade":
            return [pista("opacity", 0, 1)]
        if tipo in deslocamentos:
            prop, valor = deslocamentos[tipo]
            return [pista("opacity", 0, 1), pista(prop, valor, 0)]
        if tipo in cortes:
            return [pista(cortes[tipo], 1, 0)]
        if tipo == "sobe":
            return [pista("clipTop", 1, 0), pista("offsetY", dist or 46, 0)]
        raise ValueError(tipo)

    def _segmento_por_no(self, entrando):
        animacoes = self.entradas if entrando else self.saidas
        faixas, fim = [], 0.0
        for no in self.nos:
            for tipo, atraso, dur, dist in animacoes.get(no["id"]) or [("fade", 0.0, 0.3, None)]:
                faixas.extend(self._faixas_no(no["id"], tipo, atraso, dur, dist, entrando))
                fim = max(fim, atraso + dur)
        return {"duration": round(fim, 3), "tracks": faixas}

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
            "segments": ({"in": self._segmento_por_no(True), "out": self._segmento_por_no(False)} if self.entradas else
                         {"in": self._segmento(self.entrada[0], self.entrada[1], True),
                          "out": self._segmento(self.saida[0], self.saida[1], False)}),
        }
        if self.ciclo:
            cena["segments"]["loop"] = {"duration": self.ciclo[0], "tracks": self.ciclo[1]}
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
    c.texto("Aspas", 392, 700, "“", 180, 800, "#E4572E")
    c.texto("Frase", 510, 775, "Aqui vai a frase que quer pôr em destaque.", 44, 600, "#222222", "Frase", None, 980)
    c.texto("Autor", 512, 884, "— Nome do autor", 32, 400, "#6B6B6B", "Autor", None, 980)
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


# ---------------------------------------------------------------------------------------------------------------
# Animados: cada elemento entra e sai por si, em cascata (ver Cena.entra e Cena.espelhar).
# ---------------------------------------------------------------------------------------------------------------

def oraculos_animados():
    c = Cena("barra-que-abre", "Barra que abre", ORACULOS, "Uma linha abre, o painel sobe a partir dela e o nome e o cargo entram a seguir.", 110)
    linha = c.rect("Linha", 120, 902, 1200, 6, "#3FC1F2")
    painel = c.rect("Painel", 120, 806, 1200, 96, "#0F2238")
    nome = c.texto("Nome", 156, 818, "Maria Antónia Lopes", 56, 700, "#FFFFFF", "Nome", largura=1120)
    faixa = c.rect("Faixa do cargo", 120, 908, 760, 62, "#3FC1F2")
    cargo = c.texto("Cargo", 156, 917, "Diretora de Produção", 34, 600, "#0F2238", "Cargo", largura=700)
    c.entra(linha, "revela-direita", 0, 0.35)
    c.entra(painel, "revela-cima", 0.15, 0.35)
    c.entra(nome, "da-esquerda", 0.4, 0.4, distancia=120)
    c.entra(faixa, "revela-direita", 0.35, 0.3)
    c.entra(cargo, "fade", 0.55, 0.3)
    c.espelhar()
    yield c

    c = Cena("blocos-em-cascata", "Blocos em cascata", ORACULOS, "Dois blocos deslizam da esquerda, um atrás do outro: branco para o nome, laranja para o cargo.", 120)
    risca = c.rect("Risca", 100, 800, 14, 170, "#E4572E")
    bloco = c.rect("Bloco do nome", 114, 800, 940, 100, "#FFFFFF")
    nome = c.texto("Nome", 150, 810, "Ricardo Santos", 60, 700, "#14181F", "Nome", largura=860)
    bloco2 = c.rect("Bloco do cargo", 114, 900, 700, 70, "#E4572E")
    cargo = c.texto("Cargo", 150, 912, "Repórter no local", 36, 600, "#FFFFFF", "Cargo", largura=640)
    c.entra(risca, "revela-baixo", 0, 0.3)
    c.entra(bloco, "da-esquerda", 0.1, 0.4, distancia=420)
    c.entra(nome, "da-esquerda", 0.28, 0.4, distancia=200)
    c.entra(bloco2, "da-esquerda", 0.22, 0.4, distancia=420)
    c.entra(cargo, "da-esquerda", 0.4, 0.4, distancia=200)
    c.espelhar()
    yield c

    c = Cena("linha-e-texto", "Linha e texto", ORACULOS, "Só texto sobre um véu escuro: o nome sobe de dentro de uma linha que se desenha.", 130)
    veu = c.rect("Véu", 100, 806, 1000, 190, "#000000", None, 0.38)
    nome = c.texto("Nome", 140, 820, "Teresa Almeida", 66, 700, "#FFFFFF", "Nome", largura=920)
    linha = c.rect("Linha", 140, 912, 760, 4, "#FFFFFF")
    cargo = c.texto("Cargo", 140, 928, "Presidente da Câmara Municipal", 32, 400, "#E4E4E4", "Cargo", largura=920)
    c.entra(veu, "fade", 0, 0.35)
    c.entra(linha, "revela-direita", 0.1, 0.45)
    c.entra(nome, "sobe", 0.3, 0.4)
    c.entra(cargo, "sobe", 0.5, 0.4, distancia=30)
    c.espelhar()
    yield c

    c = Cena("pilula-expansiva", "Pílula expansiva", ORACULOS, "Um círculo com as iniciais aparece e a pílula abre a partir dele, com o nome e o cargo.", 140)
    pilula = c.rect("Pílula", 120, 850, 1000, 120, "#7C5CFF", 60)
    circulo = c.elipse("Círculo", 120, 850, 120, 120, "#FFFFFF")
    iniciais = c.texto("Iniciais", 180, 880, "JM", 52, 800, "#7C5CFF", "Iniciais", "center", 100)
    nome = c.texto("Nome", 272, 860, "João Martins", 50, 700, "#FFFFFF", "Nome", largura=800)
    cargo = c.texto("Cargo", 274, 920, "Treinador principal", 30, 400, "#E6E0FF", "Cargo", largura=800)
    c.entra([circulo, iniciais], "fade", 0, 0.25)
    c.entra(pilula, "revela-direita", 0.15, 0.5)
    c.entra(nome, "da-esquerda", 0.4, 0.35, distancia=80)
    c.entra(cargo, "da-esquerda", 0.5, 0.35, distancia=80)
    c.espelhar()
    yield c

    c = Cena("duas-barras", "Duas barras", ORACULOS, "Duas barras de lados opostos: a escura do nome vem da esquerda e a laranja do cargo vem da direita.", 150)
    barra = c.rect("Barra do nome", 120, 800, 900, 96, "#14181F")
    nome = c.texto("Nome", 156, 810, "Pedro Carvalho", 58, 700, "#FFFFFF", "Nome", largura=830)
    barra2 = c.rect("Barra do cargo", 220, 896, 900, 70, "#E4572E")
    cargo = c.texto("Cargo", 256, 907, "Selecionador nacional", 34, 600, "#FFFFFF", "Cargo", largura=830)
    c.entra(barra, "da-esquerda", 0, 0.4, distancia=500)
    c.entra(nome, "fade", 0.3, 0.3)
    c.entra(barra2, "da-direita", 0.12, 0.4, distancia=500)
    c.entra(cargo, "fade", 0.42, 0.3)
    c.espelhar()
    yield c

    c = Cena("listras-de-cor", "Listras de cor", ORACULOS, "Três listras de cor abrem uma a seguir à outra e o painel escuro desce por baixo delas.", 160)
    listras = [c.rect("Listra %d" % (i + 1), 120, 790 + i * 12, 1100, 8, cor) for i, cor in enumerate(("#E4572E", "#F2B705", "#3FC1F2"))]
    painel = c.rect("Painel", 120, 830, 1100, 150, "#0B0F1A", None, 0.95)
    nome = c.texto("Nome", 160, 846, "Dra. Helena Faria", 58, 700, "#FFFFFF", "Nome", largura=1020)
    cargo = c.texto("Cargo", 162, 920, "Investigadora principal", 34, 400, "#F2B705", "Cargo", largura=1020)
    c.entra(listras, "revela-direita", 0, 0.3, passo=0.08)
    c.entra(painel, "revela-baixo", 0.2, 0.35)
    c.entra(nome, "de-baixo", 0.45, 0.35, distancia=40)
    c.entra(cargo, "de-baixo", 0.55, 0.35, distancia=40)
    c.espelhar()
    yield c

    c = Cena("terco-central", "Terço central", ORACULOS, "Nome e cargo centrados, com duas linhas que se abrem do meio para os lados.", 170)
    veu = c.rect("Véu", 460, 800, 1000, 200, "#000000", None, 0.42)
    nome = c.texto("Nome", 960, 818, "Ana Rodrigues", 66, 700, "#FFFFFF", "Nome", "center", 900)
    esquerda = c.rect("Linha esquerda", 560, 916, 400, 4, "#F2B705")
    direita = c.rect("Linha direita", 960, 916, 400, 4, "#F2B705")
    cargo = c.texto("Cargo", 960, 932, "Chefe de redação", 34, 400, "#EDEDED", "Cargo", "center", 900)
    c.entra(veu, "fade", 0, 0.3)
    c.entra(esquerda, "revela-esquerda", 0.1, 0.4)
    c.entra(direita, "revela-direita", 0.1, 0.4)
    c.entra(nome, "sobe", 0.3, 0.4)
    c.entra(cargo, "sobe", 0.5, 0.4, distancia=30)
    c.espelhar()
    yield c

    c = Cena("nome-grande", "Nome grande", ORACULOS, "Nome em letras grandes sobre um bloco de cor que se abre, com uma etiqueta branca por baixo.", 180)
    bloco = c.rect("Bloco", 120, 770, 1500, 150, "#E4572E")
    nome = c.texto("Nome", 160, 778, "Joana Pereira", 104, 800, "#FFFFFF", "Nome", largura=1420)
    etiqueta = c.rect("Etiqueta", 120, 920, 640, 60, "#FFFFFF")
    cargo = c.texto("Cargo", 150, 927, "REALIZADORA", 32, 800, "#14181F", "Cargo", largura=580)
    c.entra(bloco, "revela-direita", 0, 0.45)
    c.entra(nome, "da-esquerda", 0.2, 0.45, distancia=160)
    c.entra(etiqueta, "revela-direita", 0.4, 0.3)
    c.entra(cargo, "fade", 0.55, 0.25)
    c.espelhar()
    yield c


def marcadores_animados():
    c = Cena("marcador-cascata", "Marcador em cascata", MARCADORES, "Como o marcador clássico, mas cada peça entra por si: o fundo abre, as equipas deslizam e o tempo cai.", 110)
    fundo = c.rect("Fundo", 80, 60, 800, 96, "#101626", 12)
    casa = c.texto("Equipa da casa", 350, 85, "CASA", 40, 700, "#FFFFFF", "Equipa da casa", "right", 240)
    caixa1 = c.rect("Caixa golos casa", 370, 70, 70, 76, "#FFFFFF", 8)
    golos1 = c.texto("Golos da casa", 405, 76, "0", 52, 800, "#101626", "Golos da casa", "center", 60)
    caixa2 = c.rect("Caixa golos visitante", 460, 70, 70, 76, "#FFFFFF", 8)
    golos2 = c.texto("Golos do visitante", 495, 76, "0", 52, 800, "#101626", "Golos do visitante", "center", 60)
    fora = c.texto("Equipa visitante", 550, 85, "VISITANTE", 40, 700, "#FFFFFF", "Equipa visitante", None, 210)
    tempo = c.rect("Caixa tempo", 770, 70, 100, 76, "#E4572E", 8)
    texto = c.texto("Tempo", 820, 90, "00:00", 34, 800, "#FFFFFF", "Tempo", "center", 90)
    c.entra(fundo, "revela-direita", 0, 0.4)
    c.entra(casa, "da-esquerda", 0.25, 0.3, distancia=120)
    c.entra([caixa1, golos1, caixa2, golos2], "fade", 0.4, 0.25)
    c.entra(fora, "da-direita", 0.3, 0.3, distancia=120)
    c.entra([tempo, texto], "de-cima", 0.5, 0.3, distancia=100)
    c.espelhar()
    yield c

    c = Cena("marcador-lateral", "Marcador lateral", MARCADORES, "Quadro vertical no lado esquerdo, com uma linha por equipa e o tempo numa etiqueta por cima.", 120)
    etiqueta = c.rect("Etiqueta do tempo", 80, 372, 200, 48, "#E4572E", 8)
    tempo = c.texto("Tempo", 180, 380, "00:00", 30, 800, "#FFFFFF", "Tempo", "center", 180)
    ids = []
    for i, (campo, nome, golos) in enumerate((("Equipa da casa", "CASA", "Golos da casa"), ("Equipa visitante", "VISITANTE", "Golos do visitante"))):
        y = 424 + i * 84
        fundo = c.rect("Linha %d" % (i + 1), 80, y, 480, 80, "#101626", 8)
        listra = c.rect("Cor %d" % (i + 1), 80, y, 12, 80, "#3FC1F2" if i == 0 else "#F2B705")
        equipa = c.texto(campo, 112, y + 18, nome, 38, 700, "#FFFFFF", campo, None, 330)
        caixa = c.rect("Caixa %d" % (i + 1), 480, y, 80, 80, "#FFFFFF", 8)
        valor = c.texto(golos, 520, y + 12, "0", 52, 800, "#101626", golos, "center", 70)
        ids.append((fundo, listra, equipa, caixa, valor))
    c.entra([etiqueta, tempo], "de-cima", 0, 0.3, distancia=60)
    for i, grupo in enumerate(ids):
        c.entra(grupo[:2], "da-esquerda", 0.15 + i * 0.12, 0.4, distancia=300)
        c.entra(grupo[2], "da-esquerda", 0.3 + i * 0.12, 0.35, distancia=140)
        c.entra(grupo[3:], "fade", 0.5 + i * 0.12, 0.25)
    c.espelhar()
    yield c

    c = Cena("marcador-de-cantos", "Marcador de cantos", MARCADORES, "Uma equipa em cada canto de cima e o tempo ao meio; cada bloco vem do seu lado.", 130)
    esquerda = c.rect("Bloco da casa", 80, 60, 480, 90, "#101626", 10)
    cor1 = c.rect("Cor da casa", 80, 60, 12, 90, "#3FC1F2")
    casa = c.texto("Equipa da casa", 112, 80, "CASA", 40, 700, "#FFFFFF", "Equipa da casa", None, 290)
    caixa1 = c.rect("Caixa golos casa", 470, 60, 90, 90, "#FFFFFF", 10)
    golos1 = c.texto("Golos da casa", 515, 74, "0", 58, 800, "#101626", "Golos da casa", "center", 80)
    centro = c.rect("Tempo", 860, 60, 200, 90, "#E4572E", 10)
    tempo = c.texto("Hora do jogo", 960, 82, "00:00", 44, 800, "#FFFFFF", "Tempo", "center", 180)
    direita = c.rect("Bloco do visitante", 1360, 60, 480, 90, "#101626", 10)
    cor2 = c.rect("Cor do visitante", 1828, 60, 12, 90, "#F2B705")
    fora = c.texto("Equipa visitante", 1808, 80, "VISITANTE", 40, 700, "#FFFFFF", "Equipa visitante", "right", 290)
    caixa2 = c.rect("Caixa golos visitante", 1360, 60, 90, 90, "#FFFFFF", 10)
    golos2 = c.texto("Golos do visitante", 1405, 74, "0", 58, 800, "#101626", "Golos do visitante", "center", 80)
    c.entra([esquerda, cor1, casa, caixa1, golos1], "da-esquerda", 0.1, 0.45, passo=0.04, distancia=600)
    c.entra([direita, cor2, fora, caixa2, golos2], "da-direita", 0.1, 0.45, passo=0.04, distancia=600)
    c.entra([centro, tempo], "de-cima", 0, 0.35, distancia=140)
    c.espelhar()
    yield c

    c = Cena("marcador-de-tenis", "Marcador de ténis", MARCADORES, "Duas linhas com o serviço, três sets e os pontos do jogo em curso: ténis e padel.", 140)
    fundo = c.rect("Fundo", 80, 60, 700, 160, "#0C1B2E", 12)
    divisoria = c.rect("Divisória", 80, 140, 700, 2, "#2A3F5F")
    nomes, servicos, sets, pontos = [], [], [], []
    for jogador, y in ((1, 70), (2, 150)):
        servicos.append(c.texto("Serviço %d" % jogador, 112, y + 6, "●" if jogador == 1 else "", 30, 800, "#F2B705", "Serviço · jogador %d" % jogador, "center", 40))
        nomes.append(c.texto("Jogador %d" % jogador, 140, y + 2, "JOGADOR %d" % jogador, 38, 700, "#FFFFFF", "Jogador %d" % jogador, None, 300))
        for numero, x in ((1, 470), (2, 530), (3, 590)):
            sets.append(c.texto("Set %d jogador %d" % (numero, jogador), x, y + 2, "0", 40, 700, "#3FC1F2", "Set %d · jogador %d" % (numero, jogador), "center", 56))
    caixas = [c.rect("Caixa do jogo %d" % jogador, 645, y, 110, 66, "#F2B705", 8) for jogador, y in ((1, 70), (2, 150))]
    for jogador, y in ((1, 70), (2, 150)):
        pontos.append(c.texto("Jogo jogador %d" % jogador, 700, y + 6, "0", 42, 800, "#0C1B2E", "Jogo · jogador %d" % jogador, "center", 100))
    c.entra(fundo, "revela-direita", 0, 0.4)
    c.entra(divisoria, "revela-direita", 0.2, 0.3)
    c.entra(nomes, "da-esquerda", 0.25, 0.35, passo=0.08, distancia=90)
    c.entra(servicos, "fade", 0.4, 0.25, passo=0.05)
    c.entra(sets, "fade", 0.45, 0.25, passo=0.04)
    c.entra(caixas + pontos, "de-cima", 0.7, 0.3, passo=0.04, distancia=40)
    c.espelhar()
    yield c

    c = Cena("marcador-com-compensacao", "Marcador com compensação", MARCADORES, "O marcador clássico com uma etiqueta amarela por baixo do tempo para o tempo de compensação (+3).", 150)
    fundo = c.rect("Fundo", 80, 60, 800, 96, "#101626", 12)
    casa = c.texto("Equipa da casa", 350, 85, "CASA", 40, 700, "#FFFFFF", "Equipa da casa", "right", 240)
    caixa1 = c.rect("Caixa golos casa", 370, 70, 70, 76, "#FFFFFF", 8)
    golos1 = c.texto("Golos da casa", 405, 76, "0", 52, 800, "#101626", "Golos da casa", "center", 60)
    caixa2 = c.rect("Caixa golos visitante", 460, 70, 70, 76, "#FFFFFF", 8)
    golos2 = c.texto("Golos do visitante", 495, 76, "0", 52, 800, "#101626", "Golos do visitante", "center", 60)
    fora = c.texto("Equipa visitante", 550, 85, "VISITANTE", 40, 700, "#FFFFFF", "Equipa visitante", None, 210)
    tempo_caixa = c.rect("Caixa tempo", 770, 70, 100, 76, "#E4572E", 8)
    tempo = c.texto("Tempo", 820, 90, "90:00", 34, 800, "#FFFFFF", "Tempo", "center", 90)
    etiqueta = c.rect("Etiqueta de compensação", 770, 158, 100, 46, "#FFD23F", 8)
    extra = c.texto("Compensação", 820, 163, "+3", 32, 800, "#101626", "Compensação", "center", 90)
    c.entra(fundo, "revela-direita", 0, 0.45)
    c.entra([casa, caixa1, golos1], "da-esquerda", 0.2, 0.35, passo=0.05, distancia=120)
    c.entra([caixa2, golos2, fora], "da-direita", 0.2, 0.35, passo=0.05, distancia=120)
    c.entra([tempo_caixa, tempo], "de-cima", 0.45, 0.3, passo=0.04, distancia=60)
    c.entra([etiqueta, extra], "de-cima", 0.75, 0.3, passo=0.04, distancia=50)
    c.espelhar()
    yield c


def titulos_animados():
    c = Cena("titulo-com-regua", "Título com régua", TITULOS, "Título e subtítulo à esquerda, com uma régua vertical de cor que se desenha primeiro.", 110)
    veu = c.rect("Véu", 100, 410, 1300, 250, "#000000", None, 0.45)
    regua = c.rect("Régua", 130, 430, 12, 210, "#3FC1F2")
    titulo = c.texto("Título", 172, 428, "Festival de Verão", 96, 800, "#FFFFFF", "Título", largura=1180)
    sub = c.texto("Subtítulo", 176, 556, "Parque da Cidade · 14 a 16 de julho", 42, 400, "#E4E4E4", "Subtítulo", largura=1180)
    c.entra(veu, "fade", 0, 0.3)
    c.entra(regua, "revela-baixo", 0.1, 0.4)
    c.entra(titulo, "revela-direita", 0.35, 0.45)
    c.entra(sub, "sobe", 0.6, 0.4, distancia=30)
    c.espelhar()
    yield c

    c = Cena("faixa-de-noticias", "Faixa de notícias", TITULOS, "Rótulo vermelho, barra branca com o título e uma linha de apoio, e um filete vermelho por baixo.", 120)
    rotulo = c.rect("Rótulo", 120, 860, 250, 120, "#D7263D")
    rtexto = c.texto("Rótulo do aviso", 245, 898, "DIRETO", 38, 800, "#FFFFFF", "Rótulo", "center", 220)
    barra = c.rect("Barra", 370, 860, 1430, 120, "#FFFFFF", None, 0.97)
    manchete = c.texto("Manchete", 404, 866, "Governo anuncia novas medidas", 46, 800, "#14181F", "Manchete", largura=1360)
    apoio = c.texto("Apoio", 406, 926, "Medidas entram em vigor na próxima segunda-feira", 30, 400, "#4A4D55", "Apoio", largura=1360)
    filete = c.rect("Filete", 120, 980, 1680, 6, "#D7263D")
    c.entra([rotulo, rtexto], "da-esquerda", 0, 0.35, distancia=300)
    c.entra(barra, "revela-direita", 0.15, 0.45)
    c.entra(manchete, "da-esquerda", 0.5, 0.35, distancia=120)
    c.entra(apoio, "fade", 0.7, 0.3)
    c.entra(filete, "revela-direita", 0.3, 0.5)
    c.espelhar()
    yield c

    c = Cena("capitulo", "Capítulo", TITULOS, "Um número grande, uma linha e o título do capítulo: o número entra da esquerda e o título abre-se.", 130)
    numero = c.texto("Número", 160, 380, "01", 260, 800, "#3FC1F2", "Número", largura=300)
    linha = c.rect("Linha", 470, 400, 6, 250, "#FFFFFF")
    titulo = c.texto("Título", 510, 420, "O começo", 96, 800, "#FFFFFF", "Título", largura=1200)
    sub = c.texto("Subtítulo", 514, 548, "Onde tudo começou", 44, 400, "#D9D9D9", "Subtítulo", largura=1200)
    c.entra(numero, "da-esquerda", 0, 0.5, distancia=300)
    c.entra(linha, "revela-baixo", 0.25, 0.4)
    c.entra(titulo, "revela-direita", 0.45, 0.45)
    c.entra(sub, "sobe", 0.7, 0.35, distancia=30)
    c.espelhar()
    yield c

    c = Cena("classificacao-animada", "Classificação animada", TITULOS, "Quadro à direita com cinco linhas que entram em cascata, cada uma com a sua posição, nome e valor.", 140)
    quadro = c.rect("Quadro", 1240, 180, 580, 560, "#101626", 14, 0.96)
    cabeca = c.texto("Título", 1274, 200, "CLASSIFICAÇÃO", 32, 800, "#F2B705", "Título", largura=500)
    linhas = []
    nomes = (("Equipa A", "42"), ("Equipa B", "40"), ("Equipa C", "38"), ("Equipa D", "33"), ("Equipa E", "30"))
    for i, (nome, valor) in enumerate(nomes):
        y = 260 + i * 86
        faixa = c.rect("Linha %d" % (i + 1), 1260, y, 540, 74, "#1B2540" if i % 2 == 0 else "#151D33", 8)
        pos = c.texto("Posição %d" % (i + 1), 1306, y + 14, str(i + 1), 40, 800, "#3FC1F2")
        equipa = c.texto("Nome %d" % (i + 1), 1360, y + 18, nome, 36, 600, "#FFFFFF", "Linha %d · nome" % (i + 1), None, 330)
        pontos = c.texto("Valor %d" % (i + 1), 1770, y + 14, valor, 40, 800, "#F2B705", "Linha %d · valor" % (i + 1), "right", 110)
        linhas.append((faixa, pos, equipa, pontos))
    c.entra([quadro, cabeca], "da-direita", 0, 0.4, distancia=200)
    for i, grupo in enumerate(linhas):
        c.entra(grupo, "da-direita", 0.25 + i * 0.09, 0.35, distancia=260)
    c.espelhar()
    yield c

    c = Cena("estatistica", "Estatística", TITULOS, "Um número enorme que sobe, uma legenda e um traço que se desenha por baixo.", 150)
    veu = c.rect("Véu", 100, 440, 940, 360, "#000000", None, 0.4)
    numero = c.texto("Valor", 150, 450, "78%", 220, 800, "#F2B705", "Valor", largura=860)
    legenda = c.texto("Legenda", 158, 700, "Taxa de ocupação", 46, 600, "#FFFFFF", "Legenda", largura=860)
    traco = c.rect("Traço", 158, 770, 700, 8, "#F2B705")
    c.entra(veu, "fade", 0, 0.3)
    c.entra(numero, "sobe", 0.15, 0.5, distancia=80)
    c.entra(legenda, "sobe", 0.4, 0.4, distancia=30)
    c.entra(traco, "revela-direita", 0.55, 0.4)
    c.espelhar()
    yield c

    c = Cena("creditos", "Créditos", TITULOS, "Dois pares de função e nome, centrados, que entram um a um.", 160)
    veu = c.rect("Véu", 460, 340, 1000, 400, "#000000", None, 0.45)
    f1 = c.texto("Função 1", 960, 372, "REALIZAÇÃO", 30, 700, "#F2B705", "Função 1", "center", 900)
    n1 = c.texto("Nome 1", 960, 416, "Maria Antónia Lopes", 70, 700, "#FFFFFF", "Nome 1", "center", 900)
    f2 = c.texto("Função 2", 960, 552, "PRODUÇÃO", 30, 700, "#F2B705", "Função 2", "center", 900)
    n2 = c.texto("Nome 2", 960, 596, "Ricardo Santos", 70, 700, "#FFFFFF", "Nome 2", "center", 900)
    c.entra(veu, "fade", 0, 0.3)
    c.entra([f1, n1, f2, n2], "sobe", 0.2, 0.4, passo=0.18, distancia=36)
    c.espelhar()
    yield c

    c = Cena("redes-sociais", "Redes sociais", TITULOS, "Pílula no canto inferior esquerdo com a rede e o utilizador; abre a partir de um círculo.", 170)
    pilula = c.rect("Pílula", 120, 900, 620, 96, "#101626", 48, 0.96)
    circulo = c.elipse("Círculo", 120, 900, 96, 96, "#1D9BF0")
    arroba = c.texto("Arroba", 168, 920, "@", 52, 800, "#FFFFFF", None, "center", 80)
    rede = c.texto("Rede", 244, 908, "INSTAGRAM", 22, 700, "#9AA3B5", "Rede", largura=460)
    utilizador = c.texto("Utilizador", 244, 934, "o_seu_utilizador", 40, 700, "#FFFFFF", "Utilizador", largura=470)
    c.entra([circulo, arroba], "fade", 0, 0.25)
    c.entra(pilula, "revela-direita", 0.12, 0.45)
    c.entra(rede, "de-baixo", 0.4, 0.3, distancia=24)
    c.entra(utilizador, "da-esquerda", 0.48, 0.3, distancia=80)
    c.espelhar()
    yield c

    c = Cena("contagem-decrescente", "Contagem decrescente", TITULOS, "Quatro blocos (dias, horas, minutos, segundos) sob um título; os valores vêm dos campos.", 180)
    veu = c.rect("Véu", 460, 370, 1000, 300, "#000000", None, 0.55)
    titulo = c.texto("Título", 960, 388, "FALTAM", 36, 700, "#F2B705", "Título", "center", 900)
    blocos = []
    for i, (rotulo, valor) in enumerate((("DIAS", "02"), ("HORAS", "14"), ("MINUTOS", "35"), ("SEGUNDOS", "09"))):
        x = 500 + i * 240
        caixa = c.rect("Bloco %s" % rotulo.lower(), x, 460, 200, 170, "#101626", 14)
        numero = c.texto("Valor %s" % rotulo.lower(), x + 100, 468, valor, 88, 800, "#FFFFFF", rotulo.capitalize(), "center", 180)
        legenda = c.texto("Rótulo %s" % rotulo.lower(), x + 100, 592, rotulo, 26, 600, "#9AA3B5", None, "center", 180)
        blocos.append((caixa, numero, legenda))
    c.entra(veu, "fade", 0, 0.3)
    c.entra(titulo, "sobe", 0.15, 0.4, distancia=30)
    for i, grupo in enumerate(blocos):
        c.entra(grupo, "de-baixo", 0.3 + i * 0.1, 0.35, distancia=50)
    c.espelhar()
    yield c

    c = Cena("rodape-de-noticias", "Rodapé de notícias", TITULOS, "Rótulo, manchete numa só linha e a hora, numa barra a toda a largura em baixo.", 190)
    rotulo_caixa = c.rect("Bloco do rótulo", 120, 900, 240, 90, "#D7263D")
    rotulo = c.texto("Rótulo", 240, 922, "NOTÍCIAS", 32, 800, "#FFFFFF", "Rótulo", "center", 220)
    barra = c.rect("Barra", 360, 900, 1200, 90, "#FFFFFF", None, 0.96)
    noticia = c.texto("Manchete", 390, 918, "Escreva aqui a manchete numa só linha", 38, 700, "#14181F", "Manchete", None, 1140)
    hora_caixa = c.rect("Bloco da hora", 1560, 900, 240, 90, "#14181F")
    hora = c.texto("Hora", 1680, 918, "21:30", 40, 800, "#FFFFFF", "Hora", "center", 200)
    c.entra(rotulo_caixa, "revela-direita", 0, 0.3)
    c.entra(rotulo, "fade", 0.15, 0.25)
    c.entra(barra, "revela-direita", 0.2, 0.45)
    c.entra(noticia, "da-esquerda", 0.45, 0.35, distancia=80)
    c.entra([hora_caixa, hora], "da-direita", 0.4, 0.35, passo=0.04, distancia=120)
    c.espelhar()
    yield c

    c = Cena("redes-em-linha", "Redes em linha", TITULOS, "Três pílulas lado a lado em baixo, cada uma com uma rede e um utilizador; abrem uma a seguir à outra.", 200)
    cores = ("#1D9BF0", "#E4572E", "#7C5CFF")
    for i, (rede, utilizador) in enumerate((("INSTAGRAM", "o_seu_utilizador"), ("TIKTOK", "o_seu_utilizador"), ("YOUTUBE", "o_seu_canal"))):
        x, atraso = 150 + i * 550, i * 0.2
        pilula = c.rect("Pílula %d" % (i + 1), x, 900, 520, 90, "#101626", 45, 0.96)
        circulo = c.elipse("Círculo %d" % (i + 1), x, 900, 90, 90, cores[i])
        arroba = c.texto("Arroba %d" % (i + 1), x + 45, 918, "@", 48, 800, "#FFFFFF", None, "center", 70)
        nome = c.texto("Rede %d" % (i + 1), x + 112, 910, rede, 20, 700, "#9AA3B5", "Rede %d" % (i + 1), None, 390)
        user = c.texto("Utilizador %d" % (i + 1), x + 112, 934, utilizador, 34, 700, "#FFFFFF", "Utilizador %d" % (i + 1), None, 390)
        c.entra([circulo, arroba], "fade", atraso, 0.25)
        c.entra(pilula, "revela-direita", atraso + 0.12, 0.4)
        c.entra(nome, "de-baixo", atraso + 0.4, 0.3, distancia=20)
        c.entra(user, "da-esquerda", atraso + 0.46, 0.3, distancia=60)
    c.espelhar()
    yield c

    c = Cena("pontos-de-conversa", "Pontos de conversa", TITULOS, "Quadro à esquerda com um título e quatro pontos que entram um a um.", 210)
    quadro = c.rect("Quadro", 120, 220, 760, 500, "#101626", 14, 0.95)
    cabeca = c.texto("Título", 160, 240, "PONTOS-CHAVE", 34, 800, "#F2B705", "Título", None, 680)
    linha = c.rect("Linha", 160, 292, 680, 3, "#F2B705")
    marcas, textos = [], []
    for i in range(4):
        y = 320 + i * 100
        marcas.append(c.elipse("Marca %d" % (i + 1), 160, y + 16, 20, 20, "#3FC1F2"))
        textos.append(c.texto("Ponto %d" % (i + 1), 200, y, "Ponto %d" % (i + 1), 38, 600, "#FFFFFF", "Ponto %d" % (i + 1), None, 640))
    c.entra(quadro, "da-esquerda", 0, 0.4, distancia=240)
    c.entra(cabeca, "sobe", 0.25, 0.35, distancia=30)
    c.entra(linha, "revela-direita", 0.35, 0.35)
    for i in range(4):
        c.entra(marcas[i], "fade", 0.5 + i * 0.15, 0.2)
        c.entra(textos[i], "da-esquerda", 0.5 + i * 0.15, 0.3, distancia=60)
    c.espelhar()
    yield c

    c = Cena("rodape-deslizante", "Rodapé deslizante", TITULOS, "Rótulo, hora e uma faixa de manchetes que corre sem parar da direita para a esquerda.", 220)
    rotulo_caixa = c.rect("Bloco do rótulo", 120, 900, 240, 90, "#D7263D")
    rotulo = c.texto("Rótulo", 240, 922, "ÚLTIMA HORA", 30, 800, "#FFFFFF", "Rótulo", "center", 220)
    barra = c.rect("Barra", 360, 900, 1200, 90, "#FFFFFF", None, 0.96)
    texto = ("Escreva aqui as manchetes, uma a seguir à outra, separadas por um sinal  +++  e o texto corre sozinho  +++  "
             "a velocidade acerta-se na propriedade «Rolar»")
    noticia = c.texto("Manchetes", 390, 918, texto, 38, 700, "#14181F", "Manchetes", None, 1140, corre=140)
    hora_caixa = c.rect("Bloco da hora", 1560, 900, 240, 90, "#14181F")
    hora = c.texto("Hora", 1680, 918, "21:30", 40, 800, "#FFFFFF", "Hora", "center", 200)
    c.entra(rotulo_caixa, "revela-direita", 0, 0.3)
    c.entra(rotulo, "fade", 0.15, 0.25)
    c.entra(barra, "revela-direita", 0.2, 0.45)
    c.entra(noticia, "revela-direita", 0.5, 0.5)
    c.entra([hora_caixa, hora], "da-direita", 0.4, 0.35, passo=0.04, distancia=120)
    c.espelhar()
    yield c

    c = Cena("redes-em-rotacao", "Redes em rotação", TITULOS, "Uma pílula em baixo que muda sozinha de rede de quatro em quatro segundos: três redes, cada uma com o seu utilizador.", 230)
    fundo = c.rect("Pílula", 150, 900, 560, 90, "#101626", 45, 0.96)
    ciclo = 12.0
    redes = (("INSTAGRAM", "o_seu_utilizador", "#1D9BF0"), ("TIKTOK", "o_seu_utilizador", "#E4572E"), ("YOUTUBE", "o_seu_canal", "#7C5CFF"))
    grupos, pistas = [], []
    for i, (rede, utilizador, cor) in enumerate(redes):
        circulo = c.elipse("Círculo %d" % (i + 1), 150, 900, 90, 90, cor)
        arroba = c.texto("Arroba %d" % (i + 1), 195, 918, "@", 48, 800, "#FFFFFF", None, "center", 70)
        nome = c.texto("Rede %d" % (i + 1), 262, 910, rede, 20, 700, "#9AA3B5", "Rede %d" % (i + 1), None, 420)
        user = c.texto("Utilizador %d" % (i + 1), 262, 934, utilizador, 34, 700, "#FFFFFF", "Utilizador %d" % (i + 1), None, 420)
        grupos.append((circulo, arroba, nome, user))
        # Cada rede está à vista 4 s: 3,6 s paradas e 0,4 s a trocar com a vizinha. Primeira e última chave iguais: o ciclo fecha sem salto.
        inicio, fim = i * 4.0, (i + 1) * 4.0
        teclas = [(0.0, 1 if i == 0 else 0)]
        if i == 0:
            teclas += [(fim - 0.4, 1), (fim, 0), (ciclo - 0.4, 0), (ciclo, 1)]
        else:
            teclas += [(inicio - 0.4, 0), (inicio, 1), (fim - 0.4, 1), (fim, 0)]
            if fim < ciclo:
                teclas.append((ciclo, 0))
        for no in grupos[-1]:
            pistas.append((no, "opacity", teclas))
    c.repetir(ciclo, pistas)
    c.entra(fundo, "revela-direita", 0, 0.45)
    for grupo in grupos:
        c.entra(grupo, "fade", 0.2, 0.3)
    c.espelhar()
    yield c


def main():
    if RAIZ.exists():
        shutil.rmtree(RAIZ)
    total = 0
    for grupo in (oraculos, marcadores, titulos, oraculos_animados, marcadores_animados, titulos_animados):
        for cena in grupo():
            cena.escrever()
            total += 1
    print("biblioteca: %d presets em %s" % (total, RAIZ))
    return 0


if __name__ == "__main__":
    sys.exit(main())
