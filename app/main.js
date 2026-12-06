// Smart Overlay — processo principal.
// Junta as três partes: o motor (controlador + playout, em /engine), o editor
// (em /editor) e as saídas (janelas de vídeo). A janela principal tem uma
// barra lateral nossa e, ao lado, a vista do controlador ou a do editor.

const { app, BrowserWindow, WebContentsView, ipcMain, screen, shell, clipboard, Menu } = require('electron')
const http = require('http')
const os = require('os')
const path = require('path')
const { Engine, findFreePort } = require('./engine')
const { prepareWorkspace, readConfig, templatesDir, eventResolution } = require('./workspace')
const { TemplateStore } = require('./templates')
const { MAX_LAYERS } = require('../engine/utils/so_limits.js')

const RAIL_WIDTH = 84
const DEFAULT_PORT = 5656
const PREVIEW_WIDTH = 960

const appDir = path.join(__dirname, '..')
const appIcon = path.join(__dirname, 'assets', process.platform === 'win32' ? 'icon.ico' : 'icon.png')
const engineDir = path.join(appDir, 'engine')
// Em desenvolvimento a pasta de trabalho fica ao lado do código; instalada, fica nos dados
// do utilizador. SMART_OVERLAY_WORKSPACE aponta para outra (é o que os testes usam).
const workspaceDir =
  process.env.SMART_OVERLAY_WORKSPACE ||
  (app.isPackaged ? path.join(app.getPath('userData'), 'workspace') : path.join(appDir, 'workspace'))

let mainWindow = null
let controllerView = null
let editorView = null
let outputWindow = null
let outputDisplayId = null
let engine = null
let engineConfig = null
let store = null
let section = 'operar'
let quitting = false

function lanAddress() {
  for (const list of Object.values(os.networkInterfaces())) {
    for (const net of list || []) {
      if (net.family === 'IPv4' && !net.internal) return net.address
    }
  }
  return '127.0.0.1'
}

// A resolução muda-se nas definições do motor, por isso lê-se sempre do disco.
function refreshConfig() {
  try {
    engineConfig = readConfig(workspaceDir)
  } catch {
    // fica a última configuração válida
  }
}

function currentState() {
  const primaryId = screen.getPrimaryDisplay().id
  return {
    section,
    version: app.getVersion(),
    engine: { state: engine.state, detail: engine.lastError, port: engine.port },
    rendererUrl: `http://${lanAddress()}:${engine.port}/renderer`,
    resolution: eventResolution(engineConfig),
    workspaceDir,
    templatesDir: templatesDir(workspaceDir),
    displays: screen.getAllDisplays().map((d, index) => ({
      id: d.id,
      label: d.label || `Ecrã ${index + 1}`,
      width: Math.round(d.size.width * d.scaleFactor),
      height: Math.round(d.size.height * d.scaleFactor),
      primary: d.id === primaryId,
    })),
    output: { open: Boolean(outputWindow), displayId: outputDisplayId },
  }
}

function pushState() {
  if (mainWindow && !mainWindow.isDestroyed()) {
    mainWindow.webContents.send('shell:state', currentState())
  }
}

// ---------------------------------------------------------------- janela principal

function layoutViews() {
  if (!mainWindow || mainWindow.isDestroyed()) return
  const [width, height] = mainWindow.getContentSize()
  const bounds = { x: RAIL_WIDTH, y: 0, width: Math.max(0, width - RAIL_WIDTH), height }
  controllerView.setBounds(bounds)
  editorView.setBounds(bounds)
  controllerView.setVisible(section === 'operar' && engine.state === 'running')
  editorView.setVisible(section === 'editor')
}

function isEngineUrl(url) {
  try {
    const { hostname, port } = new URL(url)
    return ['127.0.0.1', 'localhost'].includes(hostname) && Number(port) === engine.port
  } catch {
    return false
  }
}

// Ligações do motor abrem em janela nossa; tudo o resto vai para o browser do sistema.
function guardNavigation(contents) {
  contents.setWindowOpenHandler(({ url }) => {
    if (isEngineUrl(url)) {
      return {
        action: 'allow',
        overrideBrowserWindowOptions: { autoHideMenuBar: true, backgroundColor: '#000000', icon: appIcon },
      }
    }
    if (/^https?:/.test(url)) shell.openExternal(url)
    return { action: 'deny' }
  })
}

function createMainWindow() {
  mainWindow = new BrowserWindow({
    width: 1500,
    height: 920,
    minWidth: 1100,
    minHeight: 680,
    backgroundColor: '#1b1c1f',
    title: 'Smart Overlay',
    icon: appIcon,
    webPreferences: { preload: path.join(__dirname, 'preload-shell.js') },
  })
  mainWindow.loadFile(path.join(__dirname, 'ui', 'index.html'))

  controllerView = new WebContentsView()
  guardNavigation(controllerView.webContents)
  controllerView.webContents.on('will-navigate', (event, url) => {
    if (!isEngineUrl(url)) {
      event.preventDefault()
      if (/^https?:/.test(url)) shell.openExternal(url)
    }
  })

  editorView = new WebContentsView({
    webPreferences: { preload: path.join(__dirname, 'preload-editor.js') },
  })
  guardNavigation(editorView.webContents)
  editorView.webContents.loadFile(path.join(appDir, 'editor', 'index.html'))

  mainWindow.contentView.addChildView(controllerView)
  mainWindow.contentView.addChildView(editorView)
  layoutViews()
  mainWindow.on('resize', layoutViews)
  mainWindow.on('closed', () => {
    mainWindow = null
    app.quit()
  })
}

// ---------------------------------------------------------------- saída

function closeOutput() {
  if (outputWindow && !outputWindow.isDestroyed()) outputWindow.close()
}

// Num ecrã externo abre em ecrã inteiro; sem ecrã externo abre numa janela pequena
// de pré-visualização, para o ecrã do operador nunca ficar tapado pela saída.
function openOutput(displayId) {
  closeOutput()
  refreshConfig()
  const primary = screen.getPrimaryDisplay()
  const display = screen.getAllDisplays().find((d) => d.id === displayId && d.id !== primary.id)

  const size = eventResolution(engineConfig)
  const ratio = size.width ? size.width / size.height : 16 / 9

  const common = {
    backgroundColor: '#000000',
    title: 'Smart Overlay — Saída',
    icon: appIcon,
    autoHideMenuBar: true,
    show: false,
    // Sessão própria: o zoom da saída não pode mexer no zoom do controlador.
    webPreferences: { partition: 'smart-overlay-output', backgroundThrottling: false },
  }
  const win = display
    ? new BrowserWindow({ ...common, ...display.bounds, frame: false, fullscreen: true })
    : new BrowserWindow({ ...common, width: PREVIEW_WIDTH, height: Math.round(PREVIEW_WIDTH / ratio), useContentSize: true })
  if (!display) win.setAspectRatio(ratio)

  outputWindow = win
  outputDisplayId = display ? display.id : null

  // O renderer desenha na resolução do evento, em píxeis fixos; o zoom encaixa-o
  // inteiro na janela. Em AUTO o renderer já enche a janela sozinho.
  const fit = () => {
    if (win.isDestroyed()) return
    const current = eventResolution(engineConfig)
    if (!current.width) return win.webContents.setZoomFactor(1)
    const [width, height] = win.getContentSize()
    const zoom = Math.min(width / current.width, height / current.height)
    win.webContents.setZoomFactor(Math.min(5, Math.max(0.25, zoom)))
  }
  win.webContents.on('did-finish-load', fit)
  win.on('resize', fit)
  win.once('ready-to-show', () => win.show())
  win.on('closed', () => {
    if (outputWindow === win) {
      outputWindow = null
      outputDisplayId = null
    }
    if (!quitting) pushState()
  })
  win.loadURL(`${engine.url}/renderer`)
  pushState()
}

// ---------------------------------------------------------------- motor

// Pedido à API do motor (/so/api). Devolve o JSON da resposta ou lança o erro do motor.
function engineRequest(method, route, body) {
  return new Promise((resolve, reject) => {
    const payload = body === undefined ? null : JSON.stringify(body)
    const headers = { 'x-api-key': engineConfig?.general?.apikey || '' }
    if (payload) {
      headers['Content-Type'] = 'application/json'
      headers['Content-Length'] = Buffer.byteLength(payload)
    }
    const req = http.request(`${engine.url}${route}`, { method, headers }, (res) => {
      let text = ''
      res.on('data', (chunk) => (text += chunk))
      res.on('end', () => {
        let data = null
        try {
          data = JSON.parse(text)
        } catch {
          // resposta sem JSON: fica o texto no erro
        }
        if (res.statusCode === 200 && data) return resolve(data)
        reject(new Error((data && data.error) || `o motor respondeu ${res.statusCode}`))
      })
    })
    req.on('error', reject)
    req.end(payload || undefined)
  })
}

// O erro que chega às páginas é só a mensagem, sem o prefixo técnico do Electron.
function requireEngine() {
  if (engine.state !== 'running') throw new Error('O motor não está a correr')
}

async function setResolution(value) {
  requireEngine()
  await engineRequest('POST', '/so/api/resolution', { resolution: value })
  refreshConfig()
  // A saída aberta passa a desenhar na nova resolução.
  if (outputWindow && !outputWindow.isDestroyed()) {
    const reopen = outputDisplayId
    openOutput(reopen)
  }
  pushState()
}

function onEngineState({ state }) {
  if (quitting) return
  if (state === 'running') {
    refreshConfig()
    controllerView.webContents.loadURL(engine.url)
    if (outputWindow && !outputWindow.isDestroyed()) outputWindow.loadURL(`${engine.url}/renderer`)
  }
  layoutViews()
  pushState()
}

// ---------------------------------------------------------------- IPC

function registerIpc() {
  ipcMain.handle('shell:get-state', () => currentState())
  ipcMain.handle('shell:navigate', (event, target) => {
    if (['operar', 'editor', 'saidas', 'sistema'].includes(target)) section = target
    layoutViews()
    pushState()
  })
  ipcMain.handle('shell:open-output', (event, displayId) => openOutput(displayId))
  ipcMain.handle('shell:close-output', () => closeOutput())
  ipcMain.handle('shell:restart-engine', () => engine.restart())
  ipcMain.handle('shell:copy', (event, text) => clipboard.writeText(String(text)))
  ipcMain.handle('shell:open-folder', (event, which) => {
    const folders = { workspace: workspaceDir, templates: templatesDir(workspaceDir), logs: path.join(workspaceDir, 'LOG') }
    if (folders[which]) return shell.openPath(folders[which])
  })

  ipcMain.handle('editor:list', () => store.list())
  ipcMain.handle('editor:load', (event, id) => store.load(id))
  ipcMain.handle('editor:save', (event, { project, newAssets }) => store.save(project, newAssets))
  ipcMain.handle('shell:set-resolution', (event, value) => setResolution(value))

  ipcMain.handle('editor:info', () => ({ resolution: eventResolution(engineConfig), maxLayers: MAX_LAYERS }))
  ipcMain.handle('editor:playout', (event, { command, id, layer, fields }) => {
    requireEngine()
    return engineRequest('POST', '/so/api/playout', {
      command,
      layer,
      fields,
      relpath: `/smartoverlay/${id}/index.html`,
    })
  })
  ipcMain.handle('editor:projects', async () => {
    requireEngine()
    return (await engineRequest('GET', '/so/api/projects')).projects
  })
  ipcMain.handle('editor:send-to-project', (event, { id, project }) => {
    requireEngine()
    return engineRequest('POST', `/so/api/projects/${encodeURIComponent(project)}/templates`, {
      relpath: `/smartoverlay/${id}/index.html`,
    })
  })
}

// ---------------------------------------------------------------- arranque

async function boot() {
  const port = await findFreePort(DEFAULT_PORT)
  engineConfig = prepareWorkspace({ workspaceDir, engineDir, port })
  store = new TemplateStore(templatesDir(workspaceDir))
  engine = new Engine({ engineDir, workspaceDir, port })
  engine.on('state', onEngineState)

  registerIpc()
  Menu.setApplicationMenu(null)
  createMainWindow()
  for (const event of ['display-added', 'display-removed', 'display-metrics-changed']) {
    screen.on(event, pushState)
  }
  engine.start()
}

if (!app.requestSingleInstanceLock()) {
  app.quit()
} else {
  app.on('second-instance', () => {
    if (!mainWindow) return
    if (mainWindow.isMinimized()) mainWindow.restore()
    mainWindow.focus()
  })
  app.whenReady().then(boot)
  app.on('window-all-closed', () => app.quit())
  // Fechar a app fecha sempre o motor: nunca fica um processo órfão a segurar a porta.
  app.on('before-quit', (event) => {
    if (quitting || !engine) return
    quitting = true
    event.preventDefault()
    closeOutput()
    engine.stop().finally(() => app.quit())
  })
}
