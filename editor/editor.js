// Editor do Smart Overlay — base.
// Monta um grafismo com imagens (PNG/SVG) e campos de texto na resolução do
// evento e guarda-o como template que o controlador põe no ar.
// O disco e o motor ficam do outro lado de window.overlayApi (app/preload-editor.js).

const api = window.overlayApi
const $ = (id) => document.getElementById(id)

const FONTS = ['Arial', 'Segoe UI', 'Bahnschrift', 'Verdana', 'Tahoma', 'Georgia', 'Impact']
const TEXT_SHIFT = { left: '0', center: '-50%', right: '-100%' }

// O que a app sabe do evento: resolução da saída e número de camadas.
let eventInfo = { resolution: { width: 1920, height: 1080 }, maxLayers: 20 }

let project = blankProject()
let selectedId = null
let dirty = false
let scale = 1
const pendingAssets = new Map() // id da camada -> { name, bytes } ainda por guardar

function blankProject() {
  return {
    id: null,
    name: 'Novo grafismo',
    // Um grafismo novo nasce na resolução do evento (em AUTO não há uma: fica HD).
    width: eventInfo.resolution.width || 1920,
    height: eventInfo.resolution.height || 1080,
    playLayer: 10,
    anim: { type: 'fade', duration: 400 },
    layers: [],
  }
}

const layerById = (id) => project.layers.find((l) => l.id === id)
const selected = () => layerById(selectedId)
const newId = () => 'c' + Math.random().toString(36).slice(2, 10)

function nextField() {
  const used = new Set(project.layers.map((l) => l.field))
  let n = 0
  while (used.has('f' + n)) n++
  return 'f' + n
}

// As mensagens de erro da app chegam com um prefixo técnico; fica só a parte útil.
function errorText(error) {
  return String(error.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, '')
}

function setStatus(text, kind = '') {
  $('status').textContent = text
  $('status').className = 'status ' + kind
}

function markDirty() {
  dirty = true
  setStatus('Alterações por guardar')
}

// ---------------------------------------------------------------- palco

function applyLayerStyle(el, layer) {
  el.style.left = layer.x + 'px'
  el.style.top = layer.y + 'px'
  if (layer.kind === 'image') {
    el.style.width = layer.w + 'px'
    el.style.height = layer.h + 'px'
  } else {
    el.textContent = layer.text || ' '
    el.style.transform = `translateX(${TEXT_SHIFT[layer.align] || '0'})`
    el.style.fontSize = layer.fontSize + 'px'
    el.style.fontFamily = `${layer.fontFamily}, sans-serif`
    el.style.fontWeight = layer.fontWeight
    el.style.color = layer.color
    el.style.textAlign = layer.align
  }
}

function layerElement(layer) {
  const el = document.createElement(layer.kind === 'image' ? 'img' : 'div')
  el.className = 'layer ' + layer.kind
  el.dataset.id = layer.id
  if (layer.kind === 'image') {
    el.src = layer.src
    el.draggable = false
    el.alt = ''
  }
  applyLayerStyle(el, layer)
  el.addEventListener('pointerdown', (event) => startMove(event, layer))
  return el
}

function stageElement(id) {
  return $('stage').querySelector(`[data-id="${id}"]`)
}

function renderStage() {
  const stage = $('stage')
  stage.replaceChildren(...project.layers.map(layerElement))
  const handle = document.createElement('div')
  handle.className = 'handle'
  handle.id = 'handle'
  handle.addEventListener('pointerdown', startResize)
  stage.append(handle)
  fitStage()
  markSelection()
}

function fitStage() {
  const wrap = $('stageWrap')
  scale = Math.min((wrap.clientWidth - 48) / project.width, (wrap.clientHeight - 48) / project.height)
  scale = Math.max(scale, 0.02)
  const stage = $('stage')
  stage.style.width = project.width + 'px'
  stage.style.height = project.height + 'px'
  stage.style.transform = `scale(${scale})`
  stage.style.setProperty('--scale', scale)
  $('stageBox').style.width = project.width * scale + 'px'
  $('stageBox').style.height = project.height * scale + 'px'
}

function markSelection() {
  for (const el of $('stage').querySelectorAll('.layer')) {
    el.classList.toggle('selected', el.dataset.id === selectedId)
  }
  for (const item of $('layerList').children) {
    item.classList.toggle('selected', item.dataset.id === selectedId)
  }
  placeHandle()
}

function placeHandle() {
  const layer = selected()
  const handle = $('handle')
  if (!handle) return
  const show = layer && layer.kind === 'image'
  handle.hidden = !show
  if (show) {
    handle.style.left = layer.x + layer.w + 'px'
    handle.style.top = layer.y + layer.h + 'px'
  }
}

function select(id) {
  if (selectedId === id) return
  selectedId = id
  markSelection()
  renderProps()
}

// Arrastar: os ouvintes ficam na janela para o gesto não se perder se o
// ponteiro sair de cima da camada.
function trackPointer(event, onMove) {
  event.preventDefault()
  event.stopPropagation()
  const start = { x: event.clientX, y: event.clientY }
  const move = (e) => onMove((e.clientX - start.x) / scale, (e.clientY - start.y) / scale)
  const end = () => {
    window.removeEventListener('pointermove', move)
    window.removeEventListener('pointerup', end)
    renderProps()
  }
  window.addEventListener('pointermove', move)
  window.addEventListener('pointerup', end)
}

function startMove(event, layer) {
  select(layer.id)
  const origin = { x: layer.x, y: layer.y }
  trackPointer(event, (dx, dy) => {
    layer.x = Math.round(origin.x + dx)
    layer.y = Math.round(origin.y + dy)
    applyLayerStyle(stageElement(layer.id), layer)
    placeHandle()
    markDirty()
  })
}

function startResize(event) {
  const layer = selected()
  if (!layer || layer.kind !== 'image') return
  const origin = { w: layer.w, ratio: layer.w / layer.h }
  trackPointer(event, (dx) => {
    layer.w = Math.max(8, Math.round(origin.w + dx))
    layer.h = Math.max(1, Math.round(layer.w / origin.ratio))
    applyLayerStyle(stageElement(layer.id), layer)
    placeHandle()
    markDirty()
  })
}

// ---------------------------------------------------------------- camadas

function iconButton(label, title, onClick, disabled = false) {
  const button = document.createElement('button')
  button.className = 'btn icon'
  button.textContent = label
  button.title = title
  button.setAttribute('aria-label', title)
  button.disabled = disabled
  button.addEventListener('click', (event) => {
    event.stopPropagation()
    onClick()
  })
  return button
}

function renderLayerList() {
  const list = $('layerList')
  list.replaceChildren()
  // A lista mostra primeiro o que está mais à frente, como nos programas de desenho.
  const top = project.layers.length - 1
  for (let index = top; index >= 0; index--) {
    const layer = project.layers[index]
    const item = document.createElement('li')
    item.dataset.id = layer.id
    const name = document.createElement('span')
    name.className = 'name'
    name.textContent = layer.name
    const kind = document.createElement('span')
    kind.className = 'kind'
    kind.textContent = layer.kind === 'image' ? 'imagem' : layer.field
    item.append(
      name,
      kind,
      iconButton('↑', 'Trazer para a frente', () => moveLayer(index, 1), index === top),
      iconButton('↓', 'Enviar para trás', () => moveLayer(index, -1), index === 0),
      iconButton('✕', 'Apagar camada', () => removeLayer(layer.id))
    )
    item.addEventListener('click', () => select(layer.id))
    list.append(item)
  }
  $('layersEmpty').hidden = project.layers.length > 0
  markSelection()
}

function moveLayer(index, step) {
  const target = index + step
  if (target < 0 || target >= project.layers.length) return
  const [layer] = project.layers.splice(index, 1)
  project.layers.splice(target, 0, layer)
  markDirty()
  renderStage()
  renderLayerList()
}

function removeLayer(id) {
  project.layers = project.layers.filter((l) => l.id !== id)
  pendingAssets.delete(id)
  if (selectedId === id) selectedId = null
  markDirty()
  renderAll()
}

function addLayer(layer) {
  project.layers.push(layer)
  selectedId = layer.id
  markDirty()
  renderAll()
}

function addText() {
  const count = project.layers.filter((l) => l.kind === 'text').length + 1
  addLayer({
    id: newId(),
    kind: 'text',
    name: 'Texto ' + count,
    field: nextField(),
    text: 'Texto ' + count,
    x: Math.round(project.width * 0.1),
    y: Math.round(project.height * 0.8),
    fontSize: Math.round(project.height / 18),
    fontFamily: 'Arial',
    fontWeight: 700,
    color: '#ffffff',
    align: 'left',
  })
}

function imageSize(src) {
  return new Promise((resolve, reject) => {
    const img = new Image()
    img.onload = () => resolve({ w: img.naturalWidth || 300, h: img.naturalHeight || 150 })
    img.onerror = () => reject(new Error('Não foi possível ler a imagem'))
    img.src = src
  })
}

async function importFiles(files) {
  for (const file of files) {
    if (!/\.(png|svg|jpe?g|webp)$/i.test(file.name)) {
      setStatus(`"${file.name}" não é PNG, SVG, JPG ou WebP`, 'bad')
      continue
    }
    try {
      const bytes = new Uint8Array(await file.arrayBuffer())
      const src = URL.createObjectURL(file)
      let { w, h } = await imageSize(src)
      // Maior do que o palco: encolhe para caber. Nunca aumenta o original.
      const shrink = Math.min(1, project.width / w, project.height / h)
      w = Math.round(w * shrink)
      h = Math.round(h * shrink)
      const id = newId()
      pendingAssets.set(id, { name: file.name, bytes })
      addLayer({
        id,
        kind: 'image',
        name: file.name.replace(/\.[^.]+$/, ''),
        src,
        x: Math.round((project.width - w) / 2),
        y: Math.round((project.height - h) / 2),
        w,
        h,
      })
    } catch (error) {
      setStatus(`${file.name}: ${error.message}`, 'bad')
    }
  }
}

// ---------------------------------------------------------------- propriedades

function propRow(label, control, className = '') {
  const row = document.createElement('label')
  row.className = className
  const span = document.createElement('span')
  span.textContent = label
  row.append(span, control)
  return row
}

function onLayerEdited(layer) {
  applyLayerStyle(stageElement(layer.id), layer)
  placeHandle()
  markDirty()
}

function numberProp(layer, label, key, { min = -99999, after } = {}) {
  const input = document.createElement('input')
  input.type = 'number'
  input.value = layer[key]
  input.min = min
  input.dataset.key = key
  input.addEventListener('input', () => {
    if (input.value === '' || Number.isNaN(Number(input.value))) return
    layer[key] = Math.max(min, Math.round(Number(input.value)))
    if (after) after()
    onLayerEdited(layer)
  })
  return propRow(label, input)
}

function textProp(layer, label, key, onChange) {
  const input = document.createElement('input')
  input.type = 'text'
  input.value = layer[key]
  input.addEventListener('input', () => {
    layer[key] = input.value
    onLayerEdited(layer)
    if (onChange) onChange()
  })
  return propRow(label, input)
}

function selectProp(layer, label, key, options) {
  const select = document.createElement('select')
  for (const [value, text] of options) select.add(new Option(text, value))
  select.value = String(layer[key])
  select.addEventListener('change', () => {
    layer[key] = typeof layer[key] === 'number' ? Number(select.value) : select.value
    onLayerEdited(layer)
  })
  return propRow(label, select)
}

function renderProps() {
  const box = $('props')
  const layer = selected()
  if (!layer) {
    const hint = document.createElement('p')
    hint.className = 'hint'
    hint.textContent = 'Clica numa camada no palco ou na lista para a editar.'
    box.replaceChildren(hint)
    return
  }

  const refreshName = () => {
    const item = $('layerList').querySelector(`[data-id="${layer.id}"] .name`)
    if (item) item.textContent = layer.name
  }
  const rows = [
    textProp(layer, layer.kind === 'text' ? 'Nome do campo' : 'Nome', 'name', refreshName),
    numberProp(layer, 'X', 'x'),
    numberProp(layer, 'Y', 'y'),
  ]

  if (layer.kind === 'image') {
    const lock = document.createElement('input')
    lock.type = 'checkbox'
    lock.checked = true
    const ratio = layer.w / layer.h
    const setValue = (key) => (box.querySelector(`[data-key="${key}"]`).value = layer[key])
    rows.push(
      numberProp(layer, 'Largura', 'w', {
        min: 1,
        after: () => {
          if (!lock.checked) return
          layer.h = Math.max(1, Math.round(layer.w / ratio))
          setValue('h')
        },
      }),
      numberProp(layer, 'Altura', 'h', {
        min: 1,
        after: () => {
          if (!lock.checked) return
          layer.w = Math.max(1, Math.round(layer.h * ratio))
          setValue('w')
        },
      }),
      propRow('Manter proporção', lock, 'check')
    )
  } else {
    const color = document.createElement('input')
    color.type = 'color'
    color.value = layer.color
    color.addEventListener('input', () => {
      layer.color = color.value
      onLayerEdited(layer)
    })
    rows.push(
      textProp(layer, 'Texto de exemplo', 'text'),
      numberProp(layer, 'Tamanho', 'fontSize', { min: 4 }),
      selectProp(layer, 'Fonte', 'fontFamily', FONTS.map((f) => [f, f])),
      selectProp(layer, 'Peso', 'fontWeight', [[400, 'Normal'], [600, 'Semi-negro'], [700, 'Negro'], [800, 'Extra-negro']]),
      selectProp(layer, 'Alinhamento', 'align', [['left', 'Esquerda'], ['center', 'Centro'], ['right', 'Direita']]),
      propRow('Cor', color)
    )
  }
  box.replaceChildren(...rows)
}

// ---------------------------------------------------------------- barra de cima

function renderBar() {
  $('nameInput').value = project.name
  $('widthInput').value = project.width
  $('heightInput').value = project.height
  const key = `${project.width}x${project.height}`
  const preset = $('sizePreset')
  preset.value = [...preset.options].some((o) => o.value === key) ? key : 'custom'
  $('playLayer').value = String(project.playLayer)
  $('animType').value = project.anim.type
  $('animDuration').value = project.anim.duration
}

function renderAll() {
  renderBar()
  renderStage()
  renderLayerList()
  renderProps()
}

function setSize(width, height) {
  if (!(width >= 16 && height >= 16)) return
  project.width = Math.round(width)
  project.height = Math.round(height)
  markDirty()
  renderBar()
  fitStage()
}

// ---------------------------------------------------------------- guardar, abrir, testar

function exportable() {
  // Só dados simples atravessam para o processo principal.
  return JSON.parse(JSON.stringify(project))
}

async function save() {
  project.name = $('nameInput').value.trim() || 'Grafismo sem nome'
  const newAssets = project.layers
    .filter((l) => pendingAssets.has(l.id))
    .map((l) => ({ layerId: l.id, ...pendingAssets.get(l.id) }))
  try {
    const result = await api.save(exportable(), newAssets)
    project = result.project
    pendingAssets.clear()
    dirty = false
    renderAll()
    setStatus(`Guardado em smartoverlay/${result.id}`, 'ok')
    return true
  } catch (error) {
    setStatus('Não foi possível guardar: ' + errorText(error), 'bad')
    return false
  }
}

function discardOk() {
  return !dirty || window.confirm('Há alterações por guardar neste grafismo. Continuar sem guardar?')
}

function loadProject(next) {
  project = next
  selectedId = null
  dirty = false
  pendingAssets.clear()
  renderAll()
  setStatus('')
}

async function newProject() {
  if (!discardOk()) return
  try {
    eventInfo = await api.info() // a resolução do evento pode ter mudado entretanto
  } catch {
    // fica a última conhecida
  }
  loadProject(blankProject())
}

async function showOpenDialog() {
  if (!discardOk()) return
  const projects = await api.list()
  const list = $('projectList')
  list.replaceChildren()
  for (const entry of projects) {
    const item = document.createElement('li')
    const name = document.createElement('span')
    name.className = 'name'
    name.textContent = entry.name
    const kind = document.createElement('span')
    kind.className = 'kind'
    kind.textContent = `${entry.width} × ${entry.height}`
    item.append(name, kind)
    item.addEventListener('click', async () => {
      $('openDialog').close()
      loadProject(await api.load(entry.id))
    })
    list.append(item)
  }
  $('projectsEmpty').hidden = projects.length > 0
  $('openDialog').showModal()
}

async function playout(command) {
  if ((dirty || !project.id) && !(await save())) return
  try {
    await api.playout({
      command,
      id: project.id,
      layer: project.playLayer,
      fields: project.layers.filter((l) => l.kind === 'text').map((l) => ({ field: l.field, value: l.text })),
    })
    setStatus(command === 'play' ? 'No ar na camada ' + project.playLayer : 'Fora do ar', 'ok')
  } catch (error) {
    setStatus('O teste falhou: ' + errorText(error), 'bad')
  }
}

async function showSendDialog() {
  if ((dirty || !project.id) && !(await save())) return
  let projects
  try {
    projects = await api.projects()
  } catch (error) {
    return setStatus('Não foi possível ler os projetos: ' + errorText(error), 'bad')
  }
  const list = $('sendProjectList')
  list.replaceChildren()
  for (const entry of projects) {
    const item = document.createElement('li')
    const name = document.createElement('span')
    name.className = 'name'
    name.textContent = entry.name
    const kind = document.createElement('span')
    kind.className = 'kind'
    kind.textContent = entry.rundowns.length === 1 ? '1 rundown' : `${entry.rundowns.length} rundowns`
    item.append(name, kind)
    item.addEventListener('click', () => sendToProject(entry.name))
    list.append(item)
  }
  $('sendEmpty').hidden = projects.length > 0
  $('sendDialog').showModal()
}

async function sendToProject(name) {
  $('sendDialog').close()
  try {
    const result = await api.sendToProject({ id: project.id, project: name })
    setStatus(result.action === 'updated' ? `Atualizado no projeto ${name}` : `Enviado para o projeto ${name}`, 'ok')
  } catch (error) {
    setStatus('Não foi possível enviar: ' + errorText(error), 'bad')
  }
}

function fillPlayLayers() {
  const select = $('playLayer')
  select.replaceChildren()
  for (let n = 1; n <= eventInfo.maxLayers; n++) {
    const note = n === 1 ? ' (mais atrás)' : n === eventInfo.maxLayers ? ' (mais à frente)' : ''
    select.add(new Option(n + note, n))
  }
}

// ---------------------------------------------------------------- ligações

function wire() {
  $('newBtn').addEventListener('click', newProject)
  $('openBtn').addEventListener('click', showOpenDialog)
  $('closeDialogBtn').addEventListener('click', () => $('openDialog').close())
  $('saveBtn').addEventListener('click', save)
  $('sendBtn').addEventListener('click', showSendDialog)
  $('closeSendBtn').addEventListener('click', () => $('sendDialog').close())
  $('addTextBtn').addEventListener('click', addText)
  $('addImageBtn').addEventListener('click', () => $('fileInput').click())
  $('fileInput').addEventListener('change', async (event) => {
    await importFiles([...event.target.files])
    event.target.value = ''
  })
  $('playBtn').addEventListener('click', () => playout('play'))
  $('stopBtn').addEventListener('click', () => playout('stop'))

  $('nameInput').addEventListener('input', () => {
    project.name = $('nameInput').value
    markDirty()
  })
  $('sizePreset').addEventListener('change', () => {
    const [w, h] = $('sizePreset').value.split('x').map(Number)
    if (w && h) setSize(w, h)
  })
  for (const id of ['widthInput', 'heightInput']) {
    $(id).addEventListener('change', () => setSize(Number($('widthInput').value), Number($('heightInput').value)))
  }
  $('playLayer').addEventListener('change', () => {
    project.playLayer = Number($('playLayer').value)
    markDirty()
  })
  $('animType').addEventListener('change', () => {
    project.anim.type = $('animType').value
    markDirty()
  })
  $('animDuration').addEventListener('change', () => {
    project.anim.duration = Math.max(0, Number($('animDuration').value) || 0)
    markDirty()
  })

  const wrap = $('stageWrap')
  wrap.addEventListener('pointerdown', () => select(null))
  wrap.addEventListener('dragover', (event) => {
    event.preventDefault()
    wrap.classList.add('drop')
  })
  wrap.addEventListener('dragleave', () => wrap.classList.remove('drop'))
  wrap.addEventListener('drop', (event) => {
    event.preventDefault()
    wrap.classList.remove('drop')
    importFiles([...event.dataTransfer.files])
  })
  new ResizeObserver(fitStage).observe(wrap)

  window.addEventListener('keydown', (event) => {
    const layer = selected()
    if (!layer || /^(INPUT|SELECT|TEXTAREA)$/.test(event.target.tagName)) return
    const step = event.shiftKey ? 10 : 1
    const moves = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, -step], ArrowDown: [0, step] }
    if (event.key === 'Delete') {
      removeLayer(layer.id)
    } else if (moves[event.key]) {
      event.preventDefault()
      layer.x += moves[event.key][0]
      layer.y += moves[event.key][1]
      onLayerEdited(layer)
      renderProps()
    }
  })
}

async function start() {
  try {
    eventInfo = await api.info()
  } catch {
    // sem resposta da app ficam os valores por omissão
  }
  project = blankProject()
  fillPlayLayers()
  wire()
  renderAll()
}

start()
