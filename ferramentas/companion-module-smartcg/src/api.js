// O cliente do motor: pedidos REST e o WebSocket, com religação sozinha. Sem dependências do Companion.

const RECONNECT_MIN_MS = 500
const RECONNECT_MAX_MS = 5000
const REQUEST_TIMEOUT_MS = 5000

export class EngineError extends Error {
	constructor(status, message) {
		super(message)
		this.status = status
	}
}

export class SmartCgClient {
	/**
	 * @param {{host: string, port: number, fetchImpl?: typeof fetch, WebSocketImpl?: typeof WebSocket,
	 *   setTimeoutImpl?: typeof setTimeout, clearTimeoutImpl?: typeof clearTimeout}} options
	 */
	constructor(options) {
		this.host = options.host
		this.port = options.port
		this.fetchImpl = options.fetchImpl ?? globalThis.fetch
		this.WebSocketImpl = options.WebSocketImpl ?? globalThis.WebSocket
		this.setTimeoutImpl = options.setTimeoutImpl ?? setTimeout
		this.clearTimeoutImpl = options.clearTimeoutImpl ?? clearTimeout
		this.rundown = null
		this.state = null
		this.connected = false
		this.listeners = { status: [], rundown: [], state: [] }
		this.socket = null
		this.timer = null
		this.attempts = 0
		this.stopped = true
		this.lastRevision = -1
	}

	on(event, callback) {
		this.listeners[event].push(callback)
	}

	emit(event, value) {
		for (const callback of this.listeners[event]) callback(value)
	}

	get baseUrl() {
		return `http://${this.host}:${this.port}`
	}

	start() {
		this.stopped = false
		this.open()
	}

	stop() {
		this.stopped = true
		if (this.timer) this.clearTimeoutImpl(this.timer)
		this.timer = null
		const socket = this.socket
		this.socket = null
		if (socket) {
			socket.onopen = socket.onmessage = socket.onclose = socket.onerror = null
			try {
				socket.close()
			} catch {
				// já estava fechado
			}
		}
		this.setConnected(false)
	}

	setConnected(value, reason = '') {
		if (this.connected === value && !reason) return
		this.connected = value
		this.emit('status', { connected: value, reason })
	}

	open() {
		if (this.stopped) return
		let socket
		try {
			socket = new this.WebSocketImpl(`ws://${this.host}:${this.port + 1}`)
		} catch (error) {
			this.setConnected(false, String(error.message ?? error))
			this.scheduleReconnect()
			return
		}
		this.socket = socket
		socket.onopen = () => {
			if (this.socket !== socket) return
			this.attempts = 0
			this.setConnected(true)
			// O WebSocket traz o alinhamento ao ligar; o pedido é só para não depender disso.
			this.refresh().catch(() => {})
		}
		socket.onmessage = (message) => {
			if (this.socket !== socket) return
			this.handleMessage(message.data)
		}
		const lost = () => {
			if (this.socket !== socket) return
			this.socket = null
			this.setConnected(false, 'o motor não responde')
			this.scheduleReconnect()
		}
		socket.onclose = lost
		socket.onerror = lost
	}

	scheduleReconnect() {
		if (this.stopped || this.timer) return
		const wait = Math.min(RECONNECT_MAX_MS, RECONNECT_MIN_MS * 2 ** this.attempts)
		this.attempts += 1
		this.timer = this.setTimeoutImpl(() => {
			this.timer = null
			this.open()
		}, wait)
	}

	handleMessage(data) {
		let message
		try {
			message = JSON.parse(typeof data === 'string' ? data : String(data))
		} catch {
			return
		}
		if (message?.event === 'rundown') this.acceptRundown(message)
		else if (message?.event === 'state') {
			this.state = message
			this.emit('state', message)
		}
	}

	acceptRundown(rundown) {
		// Uma resposta que chega depois de outra mais recente deita-se fora.
		if (typeof rundown.revision === 'number' && rundown.revision < this.lastRevision && this.rundown) return
		this.lastRevision = rundown.revision ?? this.lastRevision
		this.rundown = rundown
		this.emit('rundown', rundown)
	}

	async refresh() {
		this.acceptRundown(await this.get('/api/rundown'))
	}

	async request(method, path, body) {
		const controller = new AbortController()
		const timer = this.setTimeoutImpl(() => controller.abort(), REQUEST_TIMEOUT_MS)
		let response
		try {
			response = await this.fetchImpl(this.baseUrl + path, {
				method,
				headers: body === undefined ? undefined : { 'Content-Type': 'application/json' },
				body: body === undefined ? undefined : JSON.stringify(body),
				signal: controller.signal,
			})
		} catch (error) {
			throw new EngineError(0, error?.name === 'AbortError' ? 'o motor não respondeu a tempo' : 'não consegui falar com o motor')
		} finally {
			this.clearTimeoutImpl(timer)
		}
		let json = {}
		try {
			json = await response.json()
		} catch {
			// resposta sem corpo JSON
		}
		if (!response.ok) throw new EngineError(response.status, json?.error ?? `o motor respondeu ${response.status}`)
		return json
	}

	get(path) {
		return this.request('GET', path)
	}

	/** Um comando ao alinhamento (POST /api/rundown). */
	command(body) {
		return this.request('POST', '/api/rundown', body)
	}

	/** Um pedido ao playout direto (POST /api/playout). */
	playout(body) {
		return this.request('POST', '/api/playout', body)
	}

	async scenes() {
		return (await this.get('/api/scenes')).scenes ?? []
	}
}
