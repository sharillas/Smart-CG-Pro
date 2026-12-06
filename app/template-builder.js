// Transforma um projeto do editor (JSON) num template HTML que o motor sabe
// pôr no ar. Função pura: recebe o projeto, devolve o HTML. Sem disco, sem rede.

function escapeHtml(value) {
  return String(value ?? '')
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
}

// JSON seguro dentro de <script>: impede que um texto com "</script>" feche a tag.
function scriptJson(value) {
  return JSON.stringify(value, null, 2).replace(/</g, '\\u003c')
}

function px(n) {
  return `${Math.round(Number(n) || 0)}px`
}

function cssColor(value) {
  return /^#[0-9a-fA-F]{3,8}$/.test(String(value)) ? value : '#ffffff'
}

function cssFont(value) {
  return String(value || 'Arial').replace(/[^\w \-,]/g, '')
}

function layerHtml(layer) {
  if (layer.kind === 'image') {
    const style = `left:${px(layer.x)};top:${px(layer.y)};width:${px(layer.w)};height:${px(layer.h)}`
    return `    <img class="so-layer" src="assets/${encodeURIComponent(layer.file)}" alt="" style="${style}">`
  }
  if (layer.kind === 'text') {
    const align = ['left', 'center', 'right'].includes(layer.align) ? layer.align : 'left'
    // O ponto (x,y) é a âncora do texto: esquerda, centro ou direita conforme o alinhamento.
    const shift = { left: '0', center: '-50%', right: '-100%' }[align]
    const style = [
      `left:${px(layer.x)}`,
      `top:${px(layer.y)}`,
      `transform:translateX(${shift})`,
      `font-size:${px(layer.fontSize)}`,
      `font-family:${cssFont(layer.fontFamily)},sans-serif`,
      `font-weight:${Number(layer.fontWeight) || 400}`,
      `color:${cssColor(layer.color)}`,
      `text-align:${align}`,
    ].join(';')
    return `    <div class="so-layer so-text" data-field="${escapeHtml(layer.field)}" style="${style}">${escapeHtml(layer.text)}</div>`
  }
  return ''
}

function templateDefinition(project) {
  const playLayer = String(project.playLayer || 10)
  return {
    description: project.name,
    playserver: 'OVERLAY',
    playchannel: '1',
    playlayer: playLayer,
    webplayout: playLayer,
    out: 'manual',
    dataformat: 'json',
    uicolor: '2',
    DataFields: project.layers
      .filter((l) => l.kind === 'text')
      .map((l) => ({ field: l.field, ftype: 'textfield', title: l.name, value: l.text })),
  }
}

// Código que corre dentro do template quando está no ar. O motor chama
// update(dados), play(), stop() e next() (o mesmo contrato do CasparCG).
function runtime(cfg) {
  const stage = document.getElementById('so-stage')
  const anim = document.getElementById('so-anim')

  function fit() {
    const scale = Math.min(window.innerWidth / cfg.width, window.innerHeight / cfg.height)
    const left = (window.innerWidth - cfg.width * scale) / 2
    const top = (window.innerHeight - cfg.height * scale) / 2
    stage.style.transform = `translate(${left}px,${top}px) scale(${scale})`
  }
  window.addEventListener('resize', fit)
  fit()

  function decode(text) {
    return new DOMParser().parseFromString(String(text), 'text/html').documentElement.textContent
  }

  const hidden = {
    fade: { opacity: 0 },
    'slide-up': { opacity: 0, transform: `translateY(${cfg.height * 0.08}px)` },
    'slide-left': { opacity: 0, transform: `translateX(${-cfg.width * 0.06}px)` },
    none: { opacity: 0 },
  }[cfg.anim.type] || { opacity: 0 }
  const shown = { opacity: 1, transform: 'none' }

  function run(from, to) {
    const duration = cfg.anim.type === 'none' ? 0 : cfg.anim.duration
    anim.animate([from, to], { duration, easing: 'cubic-bezier(.2,.7,.2,1)', fill: 'forwards' })
  }

  window.update = function (data) {
    const values = typeof data === 'string' ? JSON.parse(data) : data || {}
    for (const field of Object.keys(values)) {
      for (const el of document.querySelectorAll(`[data-field="${field}"]`)) {
        const value = values[field]
        el.textContent = value == null || value === 'undefined' || value === 'null' ? '' : decode(value)
      }
    }
  }
  window.play = function () {
    run(hidden, shown)
  }
  window.stop = function () {
    run(shown, hidden)
  }
  window.next = function () {}
}

function buildTemplateHtml(project) {
  const width = Math.round(project.width)
  const height = Math.round(project.height)
  const cfg = {
    width,
    height,
    anim: {
      type: project.anim?.type || 'fade',
      duration: Math.max(0, Number(project.anim?.duration) || 0),
    },
  }

  return `<!DOCTYPE html>
<html lang="pt">
<!-- Gerado pelo Smart Overlay. Não editar à mão: é reescrito ao guardar no editor. -->
<head>
  <meta charset="utf-8">
  <title>${escapeHtml(project.name)}</title>
  <style>
    html, body { margin: 0; padding: 0; overflow: hidden; background: transparent; }
    #so-stage { position: absolute; left: 0; top: 0; width: ${width}px; height: ${height}px; transform-origin: 0 0; }
    #so-anim { position: absolute; inset: 0; opacity: 0; }
    .so-layer { position: absolute; }
    .so-text { white-space: nowrap; line-height: 1.15; }
  </style>
  <script>
    window.SPXGCTemplateDefinition = ${scriptJson(templateDefinition(project))};
  </script>
</head>
<body>
  <div id="so-stage">
    <div id="so-anim">
${project.layers.map(layerHtml).filter(Boolean).join('\n')}
    </div>
  </div>
  <script>
    (${runtime.toString()})(${scriptJson(cfg)});
  </script>
</body>
</html>
`
}

module.exports = { buildTemplateHtml, templateDefinition }
