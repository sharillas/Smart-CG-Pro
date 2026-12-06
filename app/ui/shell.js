// Barra lateral e painéis próprios da app (Saídas, Sistema). O controlador e o
// editor são vistas à parte que o processo principal mostra por cima desta página.

const $ = (id) => document.getElementById(id)

const ENGINE_TEXT = {
  starting: 'A arrancar',
  running: 'Motor ligado',
  stopped: 'Motor parado',
  failed: 'Motor com erro',
}

function render(state) {
  for (const button of document.querySelectorAll('.rail-btn')) {
    button.classList.toggle('active', button.dataset.section === state.section)
  }
  for (const panel of document.querySelectorAll('.panel')) {
    panel.hidden = panel.id !== `panel-${state.section}`
  }

  const engine = state.engine
  $('engineBadge').dataset.state = engine.state
  $('engineBadge').title = engine.detail || ''
  $('engineBadgeText').textContent = ENGINE_TEXT[engine.state] || engine.state

  $('engineHeadline').textContent =
    engine.state === 'failed' ? 'O motor não arrancou' : engine.state === 'stopped' ? 'Motor parado' : 'A arrancar o motor…'
  $('engineDetail').textContent = engine.detail || ''
  $('retryEngine').hidden = engine.state === 'starting' || engine.state === 'running'

  renderResolution(state.resolution)
  $('rendererUrl').textContent = state.rendererUrl
  $('version').textContent = state.version
  $('engineLine').textContent = `${ENGINE_TEXT[engine.state] || engine.state} · porta ${engine.port}`
  $('workspaceDir').textContent = state.workspaceDir

  renderDisplays(state)
}

// Só reescreve os campos quando a resolução do motor muda, para não apagar o
// que o operador está a escrever.
let shownResolution = null
function renderResolution(resolution) {
  if (shownResolution === resolution.mode) return
  shownResolution = resolution.mode
  const preset = ['HD', '4K', 'AUTO'].includes(resolution.mode) ? resolution.mode : 'custom'
  $('resolutionPreset').value = preset
  $('resolutionWidth').value = resolution.width || ''
  $('resolutionHeight').value = resolution.height || ''
  syncResolutionInputs()
}

const PRESET_SIZES = { HD: [1920, 1080], '4K': [3840, 2160] }
function syncResolutionInputs() {
  const preset = $('resolutionPreset').value
  const custom = preset === 'custom'
  if (PRESET_SIZES[preset]) [$('resolutionWidth').value, $('resolutionHeight').value] = PRESET_SIZES[preset]
  if (preset === 'AUTO') $('resolutionWidth').value = $('resolutionHeight').value = ''
  $('resolutionWidth').disabled = $('resolutionHeight').disabled = !custom
}

async function applyResolution() {
  const preset = $('resolutionPreset').value
  const value = preset === 'custom' ? `${$('resolutionWidth').value}x${$('resolutionHeight').value}` : preset
  const status = $('resolutionStatus')
  try {
    await window.shellApi.setResolution(value)
    status.className = 'muted'
    status.textContent = 'Resolução aplicada'
  } catch (error) {
    status.className = 'bad'
    status.textContent = String(error.message || error).replace(/^Error invoking remote method '[^']+': (Error: )?/, '')
  }
}

function renderDisplays(state) {
  const list = $('displayList')
  list.replaceChildren()
  const externals = state.displays.filter((d) => !d.primary)

  const rows = externals.map((d) => ({
    id: d.id,
    title: d.label,
    detail: `${d.width} × ${d.height} · ecrã inteiro`,
  }))
  rows.push({
    id: null,
    title: 'Janela de pré-visualização',
    detail: externals.length ? 'Neste ecrã, numa janela' : 'Não há ecrã externo ligado: a saída abre numa janela',
  })

  for (const row of rows) {
    const live = state.output.open && state.output.displayId === row.id
    const item = document.createElement('li')
    const text = document.createElement('div')
    text.className = 'grow'
    text.textContent = row.title
    const small = document.createElement('small')
    small.textContent = live ? `${row.detail} · no ar` : row.detail
    text.append(small)

    const button = document.createElement('button')
    button.className = live ? 'btn danger' : 'btn primary'
    button.textContent = live ? 'Fechar saída' : 'Abrir saída'
    button.addEventListener('click', () => (live ? window.shellApi.closeOutput() : window.shellApi.openOutput(row.id)))
    item.append(text, button)
    list.append(item)
  }
}

for (const button of document.querySelectorAll('.rail-btn')) {
  button.addEventListener('click', () => window.shellApi.navigate(button.dataset.section))
}
for (const button of document.querySelectorAll('[data-folder]')) {
  button.addEventListener('click', () => window.shellApi.openFolder(button.dataset.folder))
}
$('resolutionPreset').addEventListener('change', syncResolutionInputs)
$('applyResolution').addEventListener('click', applyResolution)
$('retryEngine').addEventListener('click', () => window.shellApi.restartEngine())
$('restartEngine').addEventListener('click', () => window.shellApi.restartEngine())
$('copyUrl').addEventListener('click', async () => {
  await window.shellApi.copy($('rendererUrl').textContent)
  $('copyUrl').textContent = 'Copiado'
  setTimeout(() => ($('copyUrl').textContent = 'Copiar endereço'), 1500)
})

window.shellApi.onState(render)
window.shellApi.getState().then(render)
