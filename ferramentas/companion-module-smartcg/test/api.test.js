import assert from 'node:assert/strict'
import { test } from 'node:test'
import { EngineError, SmartCgClient } from '../src/api.js'
import { ITEMS, MockEngine, until } from './mock_engine.js'


async function setup() {
	const engine = await new MockEngine().listen()
	engine.push({ revision: 2, items: ITEMS, cursor: 'i2', lastTaken: 'i1', onAir: [] })
	return { engine, client: new SmartCgClient({ host: '127.0.0.1', port: engine.port }) }
}

test('liga-se, fica ligado e recebe o alinhamento pelo WebSocket', async () => {
	const { engine, client } = await setup()
	const statuses = []
	client.on('status', (status) => statuses.push(status.connected))
	client.start()
	await until(() => client.rundown?.revision === 2)
	assert.equal(client.connected, true)
	assert.deepEqual(statuses, [true])
	assert.equal(client.rundown.items.length, 3)
	client.stop()
	await engine.close()
})

test('um comando vai para /api/rundown tal como veio', async () => {
	const { engine, client } = await setup()
	await client.command({ command: 'take', item: 'i2' })
	const sent = engine.requests.at(-1)
	assert.equal(sent.method, 'POST')
	assert.equal(sent.url, '/api/rundown')
	assert.deepEqual(sent.body, { command: 'take', item: 'i2' })
	await client.playout({ command: 'stop', layer: 10 })
	assert.equal(engine.requests.at(-1).url, '/api/playout')
	await engine.close()
})

test('um erro do motor chega com o código e o texto que ele deu', async () => {
	const { engine, client } = await setup()
	engine.failWith = { status: 409, error: 'não há nada na antevisão' }
	await assert.rejects(client.command({ command: 'take' }), (error) => error instanceof EngineError && error.status === 409 && error.message === 'não há nada na antevisão')
	await engine.close()
})

test('com o motor desligado o pedido falha sem rebentar', async () => {
	const { engine, client } = await setup()
	await engine.close()
	await assert.rejects(client.command({ command: 'take' }), (error) => error instanceof EngineError && error.status === 0)
})

test('se o WebSocket cai, volta a ligar-se sozinho', async () => {
	const { engine, client } = await setup()
	const statuses = []
	client.on('status', (status) => statuses.push(status.connected))
	client.start()
	await until(() => client.connected)
	engine.dropSockets()
	await until(() => statuses.includes(false))
	await until(() => client.connected && statuses.at(-1) === true)
	assert.deepEqual(statuses.slice(0, 3), [true, false, true])
	client.stop()
	await engine.close()
})

test('uma resposta mais antiga que a que já se tem deita-se fora', async () => {
	const { engine, client } = await setup()
	client.start()
	await until(() => client.rundown?.revision === 2)
	client.acceptRundown({ event: 'rundown', revision: 1, items: [], cursor: '' })
	assert.equal(client.rundown.revision, 2)
	client.stop()
	await engine.close()
})

test('parar fecha tudo e não volta a ligar', async () => {
	const { engine, client } = await setup()
	client.start()
	await until(() => client.connected)
	client.stop()
	assert.equal(client.connected, false)
	await new Promise((resolve) => setTimeout(resolve, 700))
	assert.equal(engine.sockets.size, 0)
	await engine.close()
})

test('lê as cenas do motor', async () => {
	const { engine, client } = await setup()
	assert.deepEqual((await client.scenes()).map((scene) => scene.id), ['oraculo'])
	await engine.close()
})
