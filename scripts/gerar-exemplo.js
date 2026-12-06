// Gera o conteúdo de exemplo que vai com o motor: o grafismo "Oráculo de exemplo"
// e o projeto "Exemplo" com um rundown pronto a usar. Correr depois de mexer em
// app/template-builder.js:   node scripts/gerar-exemplo.js
// (tests/exemplo.test.js falha se o exemplo ficar desatualizado.)

const fs = require('fs')
const path = require('path')
const { buildTemplateHtml, templateDefinition } = require('../app/template-builder')

const engine = path.join(__dirname, '..', 'engine')
const ID = 'oraculo-de-exemplo'
const RELPATH = `/smartoverlay/${ID}/index.html`

const BARRA_SVG =
  '<svg xmlns="http://www.w3.org/2000/svg" width="1100" height="170" viewBox="0 0 1100 170">' +
  '<rect width="1100" height="170" rx="18" fill="#12355b"/><rect width="16" height="170" fill="#f2a33a"/></svg>\n'

const project = {
  id: ID,
  name: 'Oráculo de exemplo',
  width: 1920,
  height: 1080,
  playLayer: 10,
  anim: { type: 'slide-up', duration: 400 },
  layers: [
    { id: 'barra', kind: 'image', name: 'Barra', file: 'barra.svg', x: 120, y: 820, w: 1100, h: 170 },
    { id: 'nome', kind: 'text', name: 'Nome', field: 'f0', text: 'Maria Antónia Lopes', x: 170, y: 845, fontSize: 64, fontFamily: 'Arial', fontWeight: 700, color: '#ffffff', align: 'left' },
    { id: 'cargo', kind: 'text', name: 'Cargo', field: 'f1', text: 'Diretora de Produção', x: 172, y: 925, fontSize: 36, fontFamily: 'Arial', fontWeight: 400, color: '#ffffff', align: 'left' },
  ],
}

function writeJson(file, data) {
  fs.mkdirSync(path.dirname(file), { recursive: true })
  fs.writeFileSync(file, JSON.stringify(data, null, 2) + '\n', 'utf8')
}

// --- o grafismo
const graphicDir = path.join(engine, 'ASSETS', 'templates', 'smartoverlay', ID)
fs.mkdirSync(path.join(graphicDir, 'assets'), { recursive: true })
fs.writeFileSync(path.join(graphicDir, 'assets', 'barra.svg'), BARRA_SVG, 'utf8')
writeJson(path.join(graphicDir, 'project.json'), project)
fs.writeFileSync(path.join(graphicDir, 'index.html'), buildTemplateHtml(project), 'utf8')

// --- o projeto e o rundown, no formato que o controlador grava
const template = { ...templateDefinition(project), onair: 'false', imported: '1796515200000', relpath: RELPATH }
const item = (itemID, nome, cargo) => ({
  ...template,
  DataFields: template.DataFields.map((field) => ({ ...field, value: field.field === 'f0' ? nome : cargo })),
  itemID,
})

const projectDir = path.join(engine, 'DATAROOT', 'Exemplo')
writeJson(path.join(projectDir, 'profile.json'), { templates: [template], general: { background: '' } })
writeJson(path.join(projectDir, 'data', 'Alinhamento.json'), {
  templates: [
    item('1796515200001', 'Maria Antónia Lopes', 'Diretora de Produção'),
    item('1796515200002', 'João Ferreira', 'Realizador'),
  ],
  project: 'Exemplo',
  rundown: 'Alinhamento',
})

console.log('Exemplo gerado em engine/ASSETS/templates/smartoverlay e engine/DATAROOT/Exemplo')
