// Um motor de brincar: o suficiente da API REST e do WebSocket para testar o cliente, sem dependências.
import { createHash } from 'node:crypto'
import { createServer } from 'node:http'

function frame(text) {
	const payload = Buffer.from(text)
	const head = payload.length < 126 ? Buffer.from([0x81, payload.length]) : Buffer.from([0x81, 126, payload.length >> 8, payload.length & 255])
	return Buffer.concat([head, payload])
}

export class MockEngine {
	constructor() {
		this.requests = []
		this.sockets = new Set()
		this.rundown = { event: 'rundown', revision: 1, items: [], cursor: '', lastTaken: '', onAir: [] }
		this.scenes = [{ id: 'oraculo', name: 'Oráculo', fields: [] }]
		this.failWith = null // { status, error }
		this.server = createServer((request, response) => {
			let text = ''
			request.on('data', (chunk) => (text += chunk))
			request.on('end', () => this.handle(request, response, text))
		})
		this.wsServer = createServer((request, response) => response.writeHead(426).end())
		this.wsServer.on('upgrade', (request, socket) => {
			const key = request.headers['sec-websocket-key']
			const accept = createHash('sha1').update(`${key}258EAFA5-E914-47DA-95CA-C5AB0DC85B11`).digest('base64')
			socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${accept}\r\n\r\n`)
			this.sockets.add(socket)
			socket.on('close', () => this.sockets.delete(socket))
			socket.on('error', () => {})
			// Um pedido de fecho do cliente (opcode 8) responde-se com o fecho e termina-se a ligação.
			socket.on('data', (data) => {
				if ((data[0] & 0x0f) === 8) socket.end(Buffer.from([0x88, 0]))
			})
			socket.write(frame(JSON.stringify(this.rundown)))
		})
	}

	handle(request, response, text) {
		this.requests.push({ method: request.method, url: request.url, body: text ? JSON.parse(text) : undefined })
		const reply = (status, json) => {
			response.writeHead(status, { 'Content-Type': 'application/json' })
			response.end(JSON.stringify(json))
		}
		if (this.failWith && request.method === 'POST') return reply(this.failWith.status, { error: this.failWith.error })
		if (request.url === '/api/rundown' && request.method === 'GET') return reply(200, this.rundown)
		if (request.url === '/api/scenes') return reply(200, { scenes: this.scenes })
		reply(200, { ok: true })
	}

	// A API numa porta e o WebSocket na seguinte, como o motor.
	async listen() {
		for (let attempt = 0; attempt < 50; attempt++) {
			await new Promise((resolve) => this.server.listen(0, '127.0.0.1', resolve))
			const port = this.server.address().port
			const free = await new Promise((resolve) => {
				this.wsServer.once('error', () => resolve(false))
				this.wsServer.listen(port + 1, '127.0.0.1', () => resolve(true))
			})
			if (free) {
				this.port = port
				return this
			}
			await new Promise((resolve) => this.server.close(resolve))
		}
		throw new Error('não encontrei duas portas seguidas livres')
	}

	push(rundown) {
		this.rundown = { event: 'rundown', ...rundown }
		for (const socket of this.sockets) socket.write(frame(JSON.stringify(this.rundown)))
	}

	dropSockets() {
		for (const socket of this.sockets) socket.destroy()
		this.sockets.clear()
	}

	async close() {
		this.dropSockets()
		this.server.closeAllConnections()
		this.wsServer.closeAllConnections()
		await Promise.all([new Promise((resolve) => this.server.close(resolve)), new Promise((resolve) => this.wsServer.close(resolve))])
	}
}

export async function until(condition, ms = 3000) {
	const end = Date.now() + ms
	while (!condition()) {
		if (Date.now() > end) throw new Error('a condição não se cumpriu a tempo')
		await new Promise((resolve) => setTimeout(resolve, 10))
	}
}

export const ITEMS = [
	{ id: 'i1', title: 'Ana', name: '', key: 'F1', status: 'onair', fields: {} },
	{ id: 'i2', title: 'Bruno', name: 'Entrevistado', key: '', status: '', fields: {} },
	{ id: 'i3', title: 'Carla', name: '', key: 'F3', status: 'leaving', fields: {} },
]
