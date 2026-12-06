// Gestor do motor (SPX-GC em /engine): arranca-o como processo separado,
// vigia-o e volta a arrancá-lo se cair. A app e o motor não partilham memória,
// por isso um problema num lado não leva o outro atrás.

const { EventEmitter } = require('events')
const { fork } = require('child_process')
const fs = require('fs')
const http = require('http')
const net = require('net')
const path = require('path')

const READY_TIMEOUT_MS = 30000
const MAX_RESTARTS = 5
const RESTART_WINDOW_MS = 60000

function isPortFree(port) {
  return new Promise((resolve) => {
    const probe = net.createServer()
    probe.once('error', () => resolve(false))
    probe.once('listening', () => probe.close(() => resolve(true)))
    probe.listen(port)
  })
}

async function findFreePort(preferred, attempts = 20) {
  for (let port = preferred; port < preferred + attempts; port++) {
    if (await isPortFree(port)) return port
  }
  throw new Error(`Sem porta livre entre ${preferred} e ${preferred + attempts - 1}`)
}

function ping(url) {
  return new Promise((resolve) => {
    const req = http.get(url, { timeout: 1500 }, (res) => {
      res.resume()
      resolve(true)
    })
    req.on('error', () => resolve(false))
    req.on('timeout', () => {
      req.destroy()
      resolve(false)
    })
  })
}

class Engine extends EventEmitter {
  constructor({ engineDir, workspaceDir, port }) {
    super()
    this.engineDir = engineDir
    this.workspaceDir = workspaceDir
    this.port = port
    this.child = null
    this.state = 'stopped' // stopped | starting | running | failed
    this.stopping = false
    this.restarts = []
    this.lastError = ''
  }

  get url() {
    return `http://127.0.0.1:${this.port}`
  }

  setState(state, detail = '') {
    this.state = state
    this.lastError = state === 'failed' ? detail : ''
    this.emit('state', { state, detail, url: this.url, port: this.port })
  }

  async start() {
    if (this.child) return
    this.stopping = false
    this.setState('starting')

    const logFile = path.join(this.workspaceDir, 'LOG', 'motor-consola.log')
    const log = fs.createWriteStream(logFile, { flags: 'a' })
    log.write(`\n--- arranque ${new Date().toISOString()} ---\n`)

    // ELECTRON_RUN_AS_NODE faz o executável da app comportar-se como Node puro,
    // por isso não é preciso ter o Node instalado na máquina do evento.
    const child = fork(path.join(this.engineDir, 'server.js'), [], {
      cwd: this.workspaceDir,
      execPath: process.execPath,
      env: { ...process.env, ELECTRON_RUN_AS_NODE: '1' },
      stdio: ['ignore', 'pipe', 'pipe', 'ipc'],
    })
    this.child = child
    child.stdout.pipe(log, { end: false })
    child.stderr.pipe(log, { end: false })

    child.once('exit', (code) => {
      log.end(`--- motor terminou (código ${code}) ---\n`)
      this.child = null
      if (this.stopping) return this.setState('stopped')
      this.handleCrash(code)
    })

    const deadline = Date.now() + READY_TIMEOUT_MS
    while (this.child === child && Date.now() < deadline) {
      if (await ping(`${this.url}/api/v1/version`)) {
        if (this.child === child) this.setState('running')
        return
      }
      await new Promise((r) => setTimeout(r, 250))
    }
    if (this.child === child) {
      this.setState('failed', 'O motor não respondeu a tempo. Ver LOG/motor-consola.log.')
    }
  }

  handleCrash(code) {
    const now = Date.now()
    this.restarts = this.restarts.filter((t) => now - t < RESTART_WINDOW_MS)
    if (this.restarts.length >= MAX_RESTARTS) {
      return this.setState(
        'failed',
        `O motor caiu ${MAX_RESTARTS} vezes num minuto (código ${code}). Ver LOG/motor-consola.log.`
      )
    }
    this.restarts.push(now)
    this.setState('starting', `O motor caiu (código ${code}), a reiniciar…`)
    setTimeout(() => {
      if (!this.stopping) this.start()
    }, 1000)
  }

  stop() {
    this.stopping = true
    if (!this.child) return Promise.resolve()
    return new Promise((resolve) => {
      this.child.once('exit', resolve)
      this.child.kill()
    })
  }

  async restart() {
    await this.stop()
    this.restarts = []
    await this.start()
  }
}

module.exports = { Engine, findFreePort }
