const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const path = require('path')
const { buildTemplateHtml, templateDefinition } = require('../app/template-builder')

const engine = path.join(__dirname, '..', 'engine')
const graphic = path.join(engine, 'ASSETS', 'templates', 'smartoverlay', 'oraculo-de-exemplo')
const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'))

test('o grafismo de exemplo que vai com o motor é o que o editor geraria hoje', () => {
  const project = readJson(path.join(graphic, 'project.json'))
  assert.equal(
    fs.readFileSync(path.join(graphic, 'index.html'), 'utf8').replace(/\r\n/g, '\n'), // o git no Windows pode trocar os fins de linha
    buildTemplateHtml(project),
    'desatualizado: correr node scripts/gerar-exemplo.js'
  )
  for (const layer of project.layers.filter((l) => l.kind === 'image')) {
    assert.ok(fs.existsSync(path.join(graphic, 'assets', layer.file)), layer.file)
  }
})

test('o projeto de exemplo aponta para esse grafismo e tem um rundown com itens', () => {
  const project = readJson(path.join(graphic, 'project.json'))
  const profile = readJson(path.join(engine, 'DATAROOT', 'Exemplo', 'profile.json'))
  const rundown = readJson(path.join(engine, 'DATAROOT', 'Exemplo', 'data', 'Alinhamento.json'))

  assert.equal(profile.templates[0].relpath, '/smartoverlay/oraculo-de-exemplo/index.html')
  assert.deepEqual(profile.templates[0].DataFields, templateDefinition(project).DataFields)
  assert.equal(rundown.templates.length, 2)
  assert.equal(new Set(rundown.templates.map((item) => item.itemID)).size, 2)
  for (const item of rundown.templates) assert.equal(item.relpath, profile.templates[0].relpath)
})
