const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const os = require('os')
const path = require('path')
const { TemplateStore, slugify, safeFileName } = require('../app/templates')

function tempStore() {
  return new TemplateStore(fs.mkdtempSync(path.join(os.tmpdir(), 'so-store-')))
}

function sampleProject() {
  return {
    id: null,
    name: 'Marcador Futebol',
    width: 1920,
    height: 1080,
    playLayer: 5,
    anim: { type: 'fade', duration: 400 },
    layers: [
      { id: 'img1', kind: 'image', name: 'Fundo', src: 'blob:xyz', x: 0, y: 0, w: 400, h: 100 },
      { id: 'txt1', kind: 'text', name: 'Casa', field: 'f0', text: 'SLB', x: 10, y: 10, fontSize: 40, fontFamily: 'Arial', fontWeight: 700, color: '#ffffff', align: 'left' },
    ],
  }
}

test('slugify tira acentos e símbolos', () => {
  assert.equal(slugify('Oráculo — Convidado nº 1'), 'oraculo-convidado-n-1')
  assert.equal(slugify('***'), 'grafismo')
})

test('safeFileName recusa extensões que não são imagem e caminhos', () => {
  assert.equal(safeFileName('..\\..\\Logo Final.SVG'), 'logo-final.svg')
  assert.throws(() => safeFileName('script.js'))
})

test('guardar escreve projeto, template e imagens; abrir devolve-o editável', () => {
  const store = tempStore()
  const bytes = new Uint8Array([137, 80, 78, 71])
  const saved = store.save(sampleProject(), [{ layerId: 'img1', name: 'Fundo Jogo.png', bytes }])

  assert.equal(saved.id, 'marcador-futebol')
  assert.equal(saved.relpath, '/smartoverlay/marcador-futebol/index.html')
  const dir = path.join(store.rootDir, 'marcador-futebol')
  assert.deepEqual([...fs.readFileSync(path.join(dir, 'assets', 'fundo-jogo.png'))], [...bytes])
  assert.match(fs.readFileSync(path.join(dir, 'index.html'), 'utf8'), /assets\/fundo-jogo\.png/)

  const onDisk = JSON.parse(fs.readFileSync(path.join(dir, 'project.json'), 'utf8'))
  assert.equal(onDisk.layers[0].src, undefined) // o URL de ecrã não vai para o disco

  const loaded = store.load('marcador-futebol')
  assert.match(loaded.layers[0].src, /^file:.*fundo-jogo\.png$/)
  assert.deepEqual(store.list().map((p) => p.id), ['marcador-futebol'])
})

test('voltar a guardar mantém o id e as imagens; um nome repetido ganha sufixo', () => {
  const store = tempStore()
  const first = store.save(sampleProject(), [{ layerId: 'img1', name: 'a.png', bytes: new Uint8Array([1]) }])
  first.project.name = 'Outro nome'
  const again = store.save(first.project, [])
  assert.equal(again.id, first.id)
  assert.equal(again.project.layers[0].file, 'a.png')

  const twin = store.save(sampleProject(), [{ layerId: 'img1', name: 'a.png', bytes: new Uint8Array([1]) }])
  assert.equal(twin.id, 'marcador-futebol-2')
})

test('recusa imagem sem ficheiro e ids com caminho', () => {
  const store = tempStore()
  assert.throws(() => store.save(sampleProject(), []), /não chegou a ser guardada/)
  assert.throws(() => store.load('../fora'), /inválido/)
})
