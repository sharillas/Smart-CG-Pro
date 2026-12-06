// Teste de fumo: arranca a app a sério, numa pasta de trabalho temporária, e faz
// o percurso completo — motor, controlador, saída, editor, API — antes de a fechar.
// Não toca na pasta de trabalho verdadeira.
// Uso: npm run smoke

const { spawn } = require('child_process')
const fs = require('fs')
const http = require('http')
const os = require('os')
const path = require('path')

const DEBUG_PORT = 9333
const root = path.join(__dirname, '..', '..')
const tempDir = fs.mkdtempSync(path.join(os.tmpdir(), 'smart-overlay-smoke-'))
const workspace = path.join(tempDir, 'workspace')
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))

function getJson(url) {
  return new Promise((resolve, reject) => {
    http
      .get(url, (res) => {
        let text = ''
        res.on('data', (chunk) => (text += chunk))
        res.on('end', () => {
          try {
            resolve(JSON.parse(text))
          } catch (error) {
            reject(error)
          }
        })
      })
      .on('error', reject)
  })
}

function connect(url) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(url)
    const pending = new Map()
    let lastId = 0
    ws.onerror = () => reject(new Error('Sem ligação à janela'))
    ws.onmessage = (message) => {
      const data = JSON.parse(message.data)
      const waiter = pending.get(data.id)
      if (!waiter) return
      pending.delete(data.id)
      data.error ? waiter.reject(new Error(data.error.message)) : waiter.resolve(data.result)
    }
    ws.onopen = () =>
      resolve({
        async eval(expression) {
          const id = ++lastId
          const result = await new Promise((res, rej) => {
            pending.set(id, { resolve: res, reject: rej })
            ws.send(JSON.stringify({ id, method: 'Runtime.evaluate', params: { expression, awaitPromise: true, returnByValue: true } }))
          })
          if (result.exceptionDetails) {
            throw new Error(result.exceptionDetails.exception?.description || result.exceptionDetails.text)
          }
          return result.result.value
        },
      })
  })
}

// Espera pela janela cujo endereço satisfaz `match` e liga-se a ela.
async function waitTarget(match, timeout = 30000) {
  const deadline = Date.now() + timeout
  while (Date.now() < deadline) {
    try {
      const target = (await getJson(`http://127.0.0.1:${DEBUG_PORT}/json`)).find((t) => match(t.url))
      if (target) return connect(target.webSocketDebuggerUrl)
    } catch {
      // a app ainda está a abrir
    }
    await sleep(300)
  }
  throw new Error('A janela esperada não apareceu')
}

// Repete `read` até `done(valor)` ser verdade (ou passar o tempo) e devolve o último valor.
async function waitFor(read, done, timeout = 10000) {
  const deadline = Date.now() + timeout
  let last
  do {
    last = await read()
    if (done(last)) break
    await sleep(250)
  } while (Date.now() < deadline)
  return last
}

function check(label, ok, detail = '') {
  console.log(`${ok ? 'OK  ' : 'FALHA'} ${label}${detail ? ' — ' + detail : ''}`)
  if (!ok) throw new Error(label)
}

const TEST_SVG =
  '<svg xmlns="http://www.w3.org/2000/svg" width="900" height="140" viewBox="0 0 900 140">' +
  '<rect width="900" height="140" rx="14" fill="#5b1235"/></svg>'

async function run() {
  const shell = await waitTarget((url) => url.includes('/app/ui/index.html'))
  const state = await waitFor(() => shell.eval('window.shellApi.getState()'), (s) => s.engine.state !== 'starting', 60000)
  check('motor arranca', state.engine.state === 'running', `porta ${state.engine.port} ${state.engine.detail}`)
  const base = `http://127.0.0.1:${state.engine.port}`

  // Pedidos à API do motor, feitos a partir da página do controlador.
  const controller = await waitTarget((url) => url.startsWith(base) && !url.includes('renderer'))
  const api = (method, route, body) =>
    controller.eval(`fetch(${JSON.stringify('/so/api' + route)}, {
      method: ${JSON.stringify(method)},
      headers: { 'Content-Type': 'application/json' },
      body: ${body === undefined ? 'undefined' : JSON.stringify(JSON.stringify(body))},
    }).then(async (r) => ({ status: r.status, data: await r.json() }))`)

  const homeText = await waitFor(() => controller.eval(`document.body ? document.body.innerText : ''`), (t) => t.length > 20)
  check('controlador abre sem marca SPX', homeText.includes('Smart Overlay') && !/\bSPX\b/.test(homeText))

  const projects = (await api('GET', '/projects')).data.projects
  check('projeto de exemplo com rundown', projects.some((p) => p.name === 'Exemplo' && p.rundowns.includes('Alinhamento')))

  // ---------- resolução personalizada e saída
  await shell.eval(`window.shellApi.setResolution('3840x1080')`)
  await shell.eval('window.shellApi.openOutput(null)')
  let output = await waitTarget((url) => url.includes('/renderer'))
  const rootSize = await waitFor(
    () => output.eval(`(() => { const r = document.getElementById('root'); return r ? r.offsetWidth + 'x' + r.offsetHeight : '' })()`),
    (size) => size === '3840x1080'
  )
  check('saída desenha na resolução personalizada', rootSize === '3840x1080', rootSize)
  await shell.eval(`window.shellApi.setResolution('HD')`)
  await sleep(500)
  output = await waitTarget((url) => url.includes('/renderer'))
  const live = await waitFor(() => api('GET', '/state'), (r) => r.data.renderers >= 1)
  check('API vê a saída ligada e 20 camadas', live.data.renderers >= 1 && live.data.maxLayers === 20 && live.data.resolution.mode === 'HD')

  // O que está numa camada da saída, ou o motivo de não estar lá nada nosso.
  const layerState = (layer) =>
    output.eval(`(() => {
      const frame = document.getElementById('layer${layer}')
      const doc = frame && frame.contentDocument
      const anim = doc && doc.getElementById('so-anim')
      if (!anim) return { loaded: false, src: frame ? frame.getAttribute('src') : 'sem camada' }
      return {
        loaded: true,
        texts: [...doc.querySelectorAll('[data-field]')].map((el) => el.textContent),
        opacity: getComputedStyle(anim).opacity,
        image: doc.querySelector('img').naturalWidth > 0,
      }
    })()`)
  const onAir = (layer) => waitFor(() => layerState(layer), (s) => s.loaded && s.opacity === '1' && s.image)
  const offAir = (layer) => waitFor(() => layerState(layer), (s) => s.loaded && s.opacity === '0')

  // ---------- editor: criar, guardar, testar no ar
  const editor = await waitTarget((url) => url.includes('/editor/index.html'))
  await editor.eval(`(async () => {
    await importFiles([new File([${JSON.stringify(TEST_SVG)}], 'Barra de Teste.svg', { type: 'image/svg+xml' })])
    addText(); Object.assign(selected(), { name: 'Título', text: 'Teste de fumo', x: 200, y: 500 })
    project.name = 'Teste de fumo'
    project.playLayer = 20
    renderAll()
  })()`)
  check('editor guarda o grafismo', (await editor.eval('save()')) === true, await editor.eval('project.id'))

  await editor.eval(`playout('play')`)
  const editorStatus = await editor.eval(`document.getElementById('status').textContent`)
  const played = await onAir(20)
  check(
    'grafismo do editor vai para o ar na camada 20',
    played.loaded && played.opacity === '1' && played.image && played.texts[0] === 'Teste de fumo',
    played.loaded ? played.texts.join(' / ') : `editor: "${editorStatus}" · saída: ${JSON.stringify(played)}`
  )
  const during = (await api('GET', '/state')).data.layers
  check(
    'API mostra a camada 20 ocupada',
    during.length === 1 && during[0].layer === 20 && during[0].relpath === '/smartoverlay/teste-de-fumo/index.html' && during[0].fields.f0 === 'Teste de fumo'
  )
  await editor.eval(`playout('stop')`)
  check('grafismo sai do ar', (await offAir(20)).opacity === '0')
  check('API mostra tudo livre', (await api('GET', '/state')).data.layers.length === 0)

  // ---------- editor → projeto do controlador
  await editor.eval(`sendToProject('Exemplo')`)
  const profile = JSON.parse(fs.readFileSync(path.join(workspace, 'DATAROOT', 'Exemplo', 'profile.json'), 'utf8'))
  const sent = profile.templates.find((t) => t.relpath === '/smartoverlay/teste-de-fumo/index.html')
  check('grafismo enviado para o projeto', Boolean(sent) && sent.webplayout === '20' && sent.DataFields[0].title === 'Título')
  await editor.eval(`sendToProject('Exemplo')`)
  const again = JSON.parse(fs.readFileSync(path.join(workspace, 'DATAROOT', 'Exemplo', 'profile.json'), 'utf8'))
  check('enviar outra vez atualiza em vez de duplicar', again.templates.length === profile.templates.length)

  // ---------- API: item do rundown por id
  const rundown = (await api('GET', '/projects/Exemplo/rundowns/Alinhamento')).data
  const item = rundown.items[1]
  check('API lista os itens do rundown', rundown.items.length === 2 && item.fields[0].value === 'João Ferreira' && item.layer === 10)

  const itemRoute = `/projects/Exemplo/rundowns/Alinhamento/items/${item.id}`
  check('API põe um item no ar', (await api('POST', itemRoute + '/play')).status === 200)
  const itemOn = await onAir(10)
  check('item do rundown está na saída', itemOn.loaded && itemOn.texts.join(' / ') === 'João Ferreira / Realizador', JSON.stringify(itemOn.texts))
  const tracked = (await api('GET', '/state')).data.layers[0]
  check('API sabe que item está no ar', tracked && tracked.layer === 10 && tracked.itemId === item.id)
  const listed = (await api('GET', '/projects/Exemplo/rundowns/Alinhamento')).data.items[1]
  check('rundown marca o item como no ar', listed.onAir === true)

  check('API limpa tudo', (await api('POST', '/clear')).status === 200)
  const cleared = await waitFor(() => api('GET', '/state'), (r) => r.data.layers.length === 0)
  check('depois de limpar não fica nada no ar', cleared.data.layers.length === 0)

  check('API recusa pedidos inválidos', (await api('POST', '/playout', { command: 'play', relpath: '/x.html', layer: 21 })).status === 400)
  check('API recusa sair da pasta de dados', (await api('GET', '/projects/..%2F..%2Fx/rundowns/y')).status !== 200)

  // ---------- reabrir no editor
  await editor.eval(`window.overlayApi.load('teste-de-fumo').then(loadProject)`)
  const reopened = await waitFor(() => editor.eval(`(document.querySelector('#stage img') || {}).naturalWidth || 0`), (w) => w > 0)
  check('grafismo reabre com a imagem', reopened > 0)

  await shell.eval('window.shellApi.closeOutput()')
  shell.eval('window.close()').catch(() => {})
}

const args = ['.', `--remote-debugging-port=${DEBUG_PORT}`, `--user-data-dir=${path.join(tempDir, 'dados')}`]
if (process.getuid && process.getuid() === 0) args.push('--no-sandbox')
const app = spawn(require('electron'), args, {
  cwd: root,
  stdio: 'ignore',
  env: { ...process.env, SMART_OVERLAY_WORKSPACE: workspace },
})
const closed = new Promise((resolve) => app.once('exit', resolve))

function cleanUp() {
  try {
    fs.rmSync(tempDir, { recursive: true, force: true })
  } catch {
    // o sistema limpa a pasta temporária mais tarde
  }
}

run()
  .then(async () => {
    const exited = await Promise.race([closed.then(() => true), sleep(10000).then(() => false)])
    check('a app fecha e leva o motor com ela', exited)
    cleanUp()
    console.log('\nTudo certo.')
    process.exit(0)
  })
  .catch(async (error) => {
    console.error('\n' + error.message)
    console.error('Registo do motor: ' + path.join(workspace, 'LOG', 'motor-consola.log'))
    app.kill()
    process.exit(1)
  })
