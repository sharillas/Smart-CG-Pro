import assert from 'node:assert/strict'
import { test } from 'node:test'
import { buildActions } from '../src/actions.js'
import { buildFeedbacks } from '../src/feedbacks.js'
import { ITEMS } from './mock_engine.js'

function recorder() {
	const calls = []
	return {
		calls,
		client: {
			command: async (body) => calls.push(['rundown', body]),
			playout: async (body) => calls.push(['playout', body]),
		},
	}
}

const rundown = { items: ITEMS, cursor: 'i2', lastTaken: 'i1' }
const context = (extra = {}) => ({ rundown, scenes: [{ id: 'oraculo', name: 'Oráculo' }], log: () => {}, ...extra })

test('Take sem item põe no ar a antevisão; com item, esse', async () => {
	const { client, calls } = recorder()
	const actions = buildActions(client, context())
	await actions.take.callback({ options: { item: '' } })
	await actions.take.callback({ options: { item: 'i3' } })
	assert.deepEqual(calls, [['rundown', { command: 'take' }], ['rundown', { command: 'take', item: 'i3' }]])
})

test('cada ação diz ao motor o comando certo', async () => {
	const { client, calls } = recorder()
	const actions = buildActions(client, context())
	await actions.out.callback({ options: { item: '' } })
	await actions.toggle.callback({ options: { item: 'i1' } })
	await actions.update.callback({ options: { item: 'i1' } })
	await actions.next.callback({ options: {} })
	await actions.previous.callback({ options: {} })
	await actions.cursor.callback({ options: { item: 'i2' } })
	await actions.key.callback({ options: { key: 'F4' } })
	await actions.clear.callback({ options: {} })
	assert.deepEqual(
		calls.map(([, body]) => body),
		[
			{ command: 'out' },
			{ command: 'toggle', item: 'i1' },
			{ command: 'update', item: 'i1' },
			{ command: 'next' },
			{ command: 'previous' },
			{ command: 'cursor', item: 'i2' },
			{ command: 'key', key: 'F4' },
			{ command: 'clear' },
		],
	)
})

test('pôr uma cena no ar usa o playout, com os campos e a camada pedida', async () => {
	const { client, calls } = recorder()
	const actions = buildActions(client, context())
	await actions.play_scene.callback({ options: { scene: 'oraculo', fields: 'Ana|Diretora', layer: 12 } })
	await actions.play_scene.callback({ options: { scene: 'oraculo', fields: '', layer: 0 } })
	await actions.stop_layer.callback({ options: { layer: 12 } })
	assert.deepEqual(calls, [
		['playout', { command: 'play', scene: 'oraculo', fields: { f0: 'Ana', f1: 'Diretora' }, layer: 12 }],
		['playout', { command: 'play', scene: 'oraculo', fields: {} }],
		['playout', { command: 'stop', layer: 12 }],
	])
})

test('um erro do motor é registado e volta a subir, para o Companion o mostrar', async () => {
	const logged = []
	const client = { command: async () => Promise.reject(new Error('não há nada na antevisão')) }
	const actions = buildActions(client, context({ log: (level, text) => logged.push([level, text]) }))
	await assert.rejects(actions.take.callback({ options: { item: '' } }), /nada na antevisão/)
	assert.deepEqual(logged, [['warn', 'não há nada na antevisão']])
})

test('os menus de itens trazem os itens e a opção "o da antevisão"', () => {
	const actions = buildActions(recorder().client, context())
	const choices = actions.take.options[0].choices
	assert.deepEqual(choices[0], { id: '', label: '(o da antevisão)' })
	assert.equal(choices.length, 4)
	assert.equal(actions.toggle.options[0].choices.length, 3)
	assert.equal(buildActions(recorder().client, context({ rundown: null })).toggle.options[0].choices.length, 0)
})

test('os feedbacks seguem o alinhamento e o estado da ligação', () => {
	const state = { rundown, connected: true }
	const feedbacks = buildFeedbacks(state)
	const check = (id, options) => feedbacks[id].callback({ options })
	assert.equal(check('item_on_air', { item: 'i1' }), true)
	assert.equal(check('item_on_air', { item: 'i2' }), false)
	assert.equal(check('item_in_preview', { item: 'i2' }), true)
	assert.equal(check('key_on_air', { key: 'F3' }), true)
	assert.equal(check('key_on_air', { key: 'F2' }), false)
	assert.equal(check('anything_on_air', {}), true)
	assert.equal(check('engine_connected', {}), true)
	state.rundown = { items: [], cursor: '' }
	state.connected = false
	assert.equal(check('anything_on_air', {}), false)
	assert.equal(check('engine_connected', {}), false)
})
