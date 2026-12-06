const test = require('node:test')
const assert = require('node:assert/strict')
const { buildTemplateHtml, templateDefinition } = require('../app/template-builder')

const project = {
  id: 'oraculo',
  name: 'Oráculo <teste>',
  width: 1920,
  height: 1080,
  playLayer: 3,
  anim: { type: 'slide-up', duration: 500 },
  layers: [
    { id: 'a', kind: 'image', name: 'Barra', file: 'barra base.png', x: 100, y: 800, w: 900, h: 160 },
    { id: 'b', kind: 'text', name: 'Nome', field: 'f0', text: 'Ana </script> Silva', x: 140, y: 830, fontSize: 60, fontFamily: 'Arial', fontWeight: 700, color: '#ffffff', align: 'left' },
    { id: 'c', kind: 'text', name: 'Cargo', field: 'f1', text: 'Diretora', x: 960, y: 900, fontSize: 40, fontFamily: 'Arial', fontWeight: 400, color: 'red;position:fixed', align: 'center' },
  ],
}

test('a definição expõe um campo por camada de texto, na camada de saída escolhida', () => {
  const def = templateDefinition(project)
  assert.equal(def.webplayout, '3')
  assert.equal(def.playlayer, '3')
  assert.deepEqual(def.DataFields, [
    { field: 'f0', ftype: 'textfield', title: 'Nome', value: 'Ana </script> Silva' },
    { field: 'f1', ftype: 'textfield', title: 'Cargo', value: 'Diretora' },
  ])
})

test('o HTML tem o palco na resolução do projeto e as camadas posicionadas', () => {
  const html = buildTemplateHtml(project)
  assert.match(html, /#so-stage \{[^}]*width: 1920px; height: 1080px/)
  assert.match(html, /<img class="so-layer" src="assets\/barra%20base\.png" alt="" style="left:100px;top:800px;width:900px;height:160px">/)
  assert.match(html, /data-field="f0"/)
  assert.match(html, /transform:translateX\(-50%\)/) // texto centrado ancora ao meio
})

test('texto do utilizador nunca fecha a tag script nem injeta HTML ou CSS', () => {
  const html = buildTemplateHtml(project)
  assert.equal(html.match(/<\/script>/g).length, 2) // só as duas tags nossas
  assert.match(html, /Ana &lt;\/script&gt; Silva/)
  assert.match(html, /<title>Oráculo &lt;teste&gt;<\/title>/)
  assert.ok(!html.includes('position:fixed'))
})

test('a definição embutida é JavaScript válido e igual à original', () => {
  const html = buildTemplateHtml(project)
  const source = html.match(/window\.SPXGCTemplateDefinition = ([\s\S]*?);\n  <\/script>/)[1]
  assert.deepEqual(new Function(`return ${source}`)(), templateDefinition(project))
})
