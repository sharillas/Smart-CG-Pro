const test = require('node:test')
const assert = require('node:assert/strict')
const { parseResolution, MAX_LAYERS } = require('../engine/utils/so_limits.js')

test('resoluções predefinidas', () => {
  assert.deepEqual(parseResolution('HD'), { mode: 'HD', width: 1920, height: 1080 })
  assert.deepEqual(parseResolution('4k'), { mode: '4K', width: 3840, height: 2160 })
  assert.deepEqual(parseResolution('AUTO'), { mode: 'AUTO', width: null, height: null })
})

test('resolução personalizada para LED walls e formatos fora de 16:9', () => {
  assert.deepEqual(parseResolution('3840x1080'), { mode: '3840x1080', width: 3840, height: 1080 })
  assert.deepEqual(parseResolution(' 1080 X 1920 '), { mode: '1080x1920', width: 1080, height: 1920 })
})

test('uma personalizada igual a uma predefinida fica com o nome da predefinida', () => {
  assert.equal(parseResolution('1920x1080').mode, 'HD')
})

test('recusa o que não é resolução ou está fora dos limites', () => {
  for (const bad of ['', null, undefined, 'grande', '1920', '1920x', '0x1080', '8x8', '99999x1080', '1920x1080x3', '-1920x1080']) {
    assert.equal(parseResolution(bad), null, String(bad))
  }
})

test('a saída tem 20 camadas', () => {
  assert.equal(MAX_LAYERS, 20)
})
