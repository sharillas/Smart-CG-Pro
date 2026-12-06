const test = require('node:test')
const assert = require('node:assert/strict')
const state = require('../engine/utils/so_state.js')

const play = (layer, relpath, fields = []) => ({ spxcmd: 'playTemplate', webplayout: String(layer), relpath, fields })

test.beforeEach(() => state.reset())

test('play regista a camada com template, campos e id do item', () => {
  state.track(play(7, '/smartoverlay/oraculo/index.html', [{ f0: 'Ana' }, { f1: 'Diretora' }, { epochID: '1700' }]))
  const [entry] = state.snapshot()
  assert.equal(entry.layer, 7)
  assert.equal(entry.relpath, '/smartoverlay/oraculo/index.html')
  assert.equal(entry.itemId, '1700')
  assert.deepEqual(entry.fields, { f0: 'Ana', f1: 'Diretora' })
  assert.ok(!Number.isNaN(Date.parse(entry.since)))
})

test('aceita os campos no formato da API ({ field, value })', () => {
  state.track(play(2, '/a.html', [{ field: 'f0', value: 'Olá' }]))
  assert.deepEqual(state.snapshot()[0].fields, { f0: 'Olá' })
  assert.equal(state.snapshot()[0].itemId, null)
})

test('stop e clearLayer libertam a camada; clearAllLayers liberta todas', () => {
  state.track(play(1, '/a.html'))
  state.track(play(2, '/b.html'))
  state.track(play(3, '/c.html'))
  state.track({ spxcmd: 'stopTemplate', webplayout: '1' })
  state.track({ spxcmd: 'clearLayer', layerno: 2 })
  assert.deepEqual(state.snapshot().map((e) => e.layer), [3])
  state.track({ spxcmd: 'clearAllLayers' })
  assert.deepEqual(state.snapshot(), [])
})

test('um novo play na mesma camada substitui o anterior; update só muda campos', () => {
  state.track(play(4, '/a.html', [{ f0: 'um' }]))
  state.track(play(4, '/b.html', [{ f0: 'dois' }, { f1: 'x' }]))
  state.track({ spxcmd: 'updateTemplate', webplayout: '4', fields: [{ f0: 'três' }] })
  assert.equal(state.snapshot().length, 1)
  assert.equal(state.snapshot()[0].relpath, '/b.html')
  assert.deepEqual(state.snapshot()[0].fields, { f0: 'três', f1: 'x' })
})

test('ignora pré-visualização, camadas inválidas e mensagens estranhas', () => {
  state.track({ ...play(1, '/a.html'), playmode: 'preview' })
  state.track(play('-', '/a.html'))
  state.track({ spxcmd: 'updateTemplate', webplayout: '9', fields: [{ f0: 'x' }] })
  state.track(null)
  state.track({ spxcmd: 'outraCoisa' })
  assert.deepEqual(state.snapshot(), [])
})

test('acima do máximo conta como a última camada, como no renderer', () => {
  state.track(play(99, '/a.html'))
  assert.equal(state.snapshot()[0].layer, 20)
})

test('attach escuta o que vai para os renderers sem alterar o envio', () => {
  const sent = []
  const io = { emit: (...args) => sent.push(args) }
  state.attach(io)
  io.emit('SPXMessage2Client', play(5, '/a.html'))
  io.emit('SPXMessage2Controller', { APIcmd: 'ItemPlay' })
  assert.equal(sent.length, 2)
  assert.deepEqual(sent[0][1], play(5, '/a.html'))
  assert.deepEqual(state.snapshot().map((e) => e.layer), [5])
})
