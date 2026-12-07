import assert from 'node:assert/strict'
import { test } from 'node:test'
import { ITEMS } from './mock_engine.js'
import { isOnAir, isPreview, itemChoices, itemLabel, itemsSignature, keyIsOnAir, onAirItems, parseFieldLines, summarize } from '../src/model.js'

const rundown = { items: ITEMS, cursor: 'i2', lastTaken: 'i1', rundown: { name: 'Sábado' }, project: { name: 'Evento' } }

test('o nome dado ao item ganha ao título, e o título ao id', () => {
	assert.equal(itemLabel(ITEMS[1]), 'Entrevistado')
	assert.equal(itemLabel(ITEMS[0]), 'Ana')
	assert.equal(itemLabel({ id: 'i9' }), 'i9')
	assert.equal(itemLabel(undefined), '')
})

test('o que sai ainda conta como no ar até a camada ficar vazia', () => {
	assert.deepEqual(onAirItems(rundown).map((item) => item.id), ['i1', 'i3'])
	assert.equal(isOnAir(rundown, 'i3'), true)
	assert.equal(isOnAir(rundown, 'i2'), false)
	assert.equal(isOnAir(rundown, 'nao-existe'), false)
	assert.equal(isOnAir(null, 'i1'), false)
})

test('a antevisão e as teclas F', () => {
	assert.equal(isPreview(rundown, 'i2'), true)
	assert.equal(isPreview(rundown, ''), false)
	assert.equal(keyIsOnAir(rundown, 'F1'), true)
	assert.equal(keyIsOnAir(rundown, 'F3'), true)
	assert.equal(keyIsOnAir(rundown, 'F2'), false)
})

test('as variáveis resumem o alinhamento', () => {
	assert.deepEqual(summarize(rundown, { version: '0.6.0' }), {
		preview: 'Entrevistado',
		last_taken: 'Ana',
		on_air_count: 2,
		on_air_titles: 'Ana, Carla',
		rundown: 'Sábado',
		project: 'Evento',
		items: 3,
		engine_version: '0.6.0',
	})
	assert.equal(summarize(null, null).on_air_count, 0)
})

test('os menus numeram os itens e a assinatura muda só quando a lista muda', () => {
	assert.deepEqual(itemChoices(rundown)[1], { id: 'i2', label: '2. Entrevistado' })
	const before = itemsSignature(rundown)
	assert.equal(itemsSignature({ ...rundown, cursor: 'i1' }), before)
	assert.notEqual(itemsSignature({ items: [{ ...ITEMS[0], title: 'Outra' }, ITEMS[1], ITEMS[2]] }), before)
})

test('os campos de uma cena vêm por linhas ou separados por barras', () => {
	assert.deepEqual(parseFieldLines('Ana|Diretora'), { f0: 'Ana', f1: 'Diretora' })
	assert.deepEqual(parseFieldLines('Ana\r\nDiretora\n'), { f0: 'Ana', f1: 'Diretora', f2: '' })
	assert.deepEqual(parseFieldLines(''), {})
})
