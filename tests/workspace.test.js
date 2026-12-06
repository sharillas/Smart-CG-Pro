const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const os = require('os')
const path = require('path')
const { prepareWorkspace, eventResolution, readConfig } = require('../app/workspace')

function fakeEngine() {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'so-engine-'))
  fs.mkdirSync(path.join(dir, 'ASSETS', 'templates'), { recursive: true })
  fs.writeFileSync(path.join(dir, 'ASSETS', 'templates', 'demo.html'), 'demo')
  fs.mkdirSync(path.join(dir, 'DATAROOT', 'Projeto'), { recursive: true })
  fs.mkdirSync(path.join(dir, 'locales'))
  fs.writeFileSync(path.join(dir, 'locales', 'portuguese.json'), '{"v":1}')
  return dir
}

test('primeiro arranque cria a pasta de trabalho com os exemplos do motor', () => {
  const engineDir = fakeEngine()
  const workspaceDir = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'so-ws-')), 'workspace')
  const config = prepareWorkspace({ workspaceDir, engineDir, port: 5700 })

  assert.equal(config.general.port, 5700)
  assert.equal(config.general.launchBrowser, false)
  assert.equal(config.general.username, '')
  assert.ok(config.general.dataroot.endsWith('/DATAROOT/'))
  assert.ok(!config.general.dataroot.includes('\\'))
  assert.ok(fs.existsSync(path.join(workspaceDir, 'ASSETS', 'templates', 'demo.html')))
  assert.ok(fs.existsSync(path.join(workspaceDir, 'ASSETS', 'templates', 'smartoverlay')))
  assert.ok(fs.existsSync(path.join(workspaceDir, 'DATAROOT', 'Projeto')))
  assert.deepEqual(readConfig(workspaceDir), config)
})

test('arranques seguintes só mexem na porta e nos caminhos, nunca nos dados', () => {
  const engineDir = fakeEngine()
  const workspaceDir = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'so-ws-')), 'workspace')
  prepareWorkspace({ workspaceDir, engineDir, port: 5656 })

  const file = path.join(workspaceDir, 'config.json')
  const edited = JSON.parse(fs.readFileSync(file, 'utf8'))
  edited.general.resolution = '4K'
  fs.writeFileSync(file, JSON.stringify(edited))
  fs.writeFileSync(path.join(workspaceDir, 'ASSETS', 'templates', 'demo.html'), 'alterado pelo utilizador')

  fs.writeFileSync(path.join(engineDir, 'locales', 'portuguese.json'), '{"v":2}') // motor atualizado
  const config = prepareWorkspace({ workspaceDir, engineDir, port: 5657 })
  assert.equal(config.general.port, 5657)
  assert.equal(config.general.resolution, '4K')
  assert.equal(fs.readFileSync(path.join(workspaceDir, 'locales', 'portuguese.json'), 'utf8'), '{"v":2}')
  assert.equal(fs.readFileSync(path.join(workspaceDir, 'ASSETS', 'templates', 'demo.html'), 'utf8'), 'alterado pelo utilizador')
})

test('eventResolution lê a resolução do motor, incluindo personalizada e AUTO', () => {
  assert.deepEqual(eventResolution({ general: { resolution: 'HD' } }), { mode: 'HD', width: 1920, height: 1080 })
  assert.deepEqual(eventResolution({ general: { resolution: '3840x1080' } }), { mode: '3840x1080', width: 3840, height: 1080 })
  assert.equal(eventResolution({ general: { resolution: 'AUTO' } }).width, null)
  assert.equal(eventResolution({ general: { resolution: 'lixo' } }).mode, 'HD')
  assert.equal(eventResolution(undefined).mode, 'HD')
})
