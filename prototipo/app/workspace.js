// Pasta de trabalho: tudo o que muda de evento para evento (config, templates,
// projetos, rundowns, logs). O código do motor em /engine nunca é escrito em runtime.

const fs = require('fs')
const os = require('os')
const path = require('path')

const { parseResolution } = require('../engine/utils/so_limits.js')

function engineSlashes(p) {
  // O motor guarda os caminhos com barras normais e barra final.
  return p.replace(/\\/g, '/').replace(/\/?$/, '/')
}

function copyIfMissing(from, to) {
  if (fs.existsSync(to) || !fs.existsSync(from)) return false
  fs.cpSync(from, to, { recursive: true })
  return true
}

function defaultConfig(workspaceDir, port) {
  return {
    general: {
      // Sem utilizador = sem ecrã de login e API local aberta (app de secretária).
      username: '',
      password: '',
      hostname: ('SMART-OVERLAY-' + os.hostname()).toUpperCase(),
      greeting: '',
      langfile: 'portuguese.json',
      loglevel: 'info',
      launchBrowser: false,
      apikey: '',
      logfolder: engineSlashes(path.join(workspaceDir, 'LOG')),
      dataroot: engineSlashes(path.join(workspaceDir, 'DATAROOT')),
      templatesource: 'spx-ip-address',
      port,
      disableConfigUI: false,
      disableLocalRenderer: false,
      disableOpenFolderCommand: false,
      disableSeveralControllersWarning: false,
      hideRendererCursor: true,
      resolution: 'HD',
      preview: 'selected',
      renderer: 'normal',
      autoplayLocalRenderer: true,
      recents: [],
    },
    casparcg: { servers: [] },
    osc: { enable: false, port: 57121 },
    globalExtras: {
      customscript: '/ExtraFunctions/demoFunctions.js',
      CustomControls: [],
    },
  }
}

// Cria a pasta de trabalho na primeira execução (templates e projeto de exemplo
// vêm do motor) e garante que o config.json aponta para ela e para a porta dada.
function prepareWorkspace({ workspaceDir, engineDir, port }) {
  fs.mkdirSync(workspaceDir, { recursive: true })
  fs.mkdirSync(path.join(workspaceDir, 'LOG'), { recursive: true })
  copyIfMissing(path.join(engineDir, 'ASSETS'), path.join(workspaceDir, 'ASSETS'))
  copyIfMissing(path.join(engineDir, 'DATAROOT'), path.join(workspaceDir, 'DATAROOT'))
  fs.mkdirSync(path.join(workspaceDir, 'DATAROOT'), { recursive: true })
  // As traduções são código do motor, mas ele procura-as na pasta de arranque:
  // copiam-se em todos os arranques para acompanharem as atualizações do motor.
  fs.cpSync(path.join(engineDir, 'locales'), path.join(workspaceDir, 'locales'), { recursive: true, force: true })
  fs.mkdirSync(templatesDir(workspaceDir), { recursive: true })

  const configFile = path.join(workspaceDir, 'config.json')
  let config
  if (fs.existsSync(configFile)) {
    config = JSON.parse(fs.readFileSync(configFile, 'utf8'))
    config.general = config.general || {}
    config.general.port = port
    config.general.launchBrowser = false
    // Se a pasta do projeto mudar de sítio, os caminhos acompanham.
    config.general.logfolder = engineSlashes(path.join(workspaceDir, 'LOG'))
    config.general.dataroot = engineSlashes(path.join(workspaceDir, 'DATAROOT'))
  } else {
    config = defaultConfig(workspaceDir, port)
  }
  fs.writeFileSync(configFile, JSON.stringify(config, null, 2), 'utf8')
  return config
}

function readConfig(workspaceDir) {
  return JSON.parse(fs.readFileSync(path.join(workspaceDir, 'config.json'), 'utf8'))
}

function templatesDir(workspaceDir) {
  return path.join(workspaceDir, 'ASSETS', 'templates', 'smartoverlay')
}

// Resolução da saída segundo a configuração do motor.
// Em AUTO não há tamanho fixo (a saída enche a janela): width e height vêm a null.
function eventResolution(config) {
  return parseResolution(config?.general?.resolution) || parseResolution('HD')
}

module.exports = { prepareWorkspace, readConfig, templatesDir, eventResolution, defaultConfig }
