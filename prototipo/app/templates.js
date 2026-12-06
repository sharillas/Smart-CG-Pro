// Guarda e lê os grafismos do editor na pasta de trabalho. Cada grafismo é uma
// pasta em ASSETS/templates/smartoverlay/<id>/ com:
//   project.json  -> a fonte editável
//   index.html    -> o template que o motor põe no ar (gerado)
//   assets/       -> PNG/SVG importados

const fs = require('fs')
const path = require('path')
const { pathToFileURL } = require('url')
const { buildTemplateHtml } = require('./template-builder')

const IMAGE_EXT = new Set(['.png', '.svg', '.jpg', '.jpeg', '.webp', '.gif'])

function slugify(text) {
  const slug = String(text || '')
    .normalize('NFD')
    .replace(/[̀-ͯ]/g, '')
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, '-')
    .replace(/^-+|-+$/g, '')
    .slice(0, 60)
  return slug || 'grafismo'
}

function safeFileName(name) {
  const ext = path.extname(String(name)).toLowerCase()
  if (!IMAGE_EXT.has(ext)) throw new Error(`Tipo de ficheiro não suportado: ${name}`)
  return slugify(path.basename(String(name), path.extname(String(name)))) + ext
}

function assertId(id) {
  if (!/^[a-z0-9-]+$/.test(String(id))) throw new Error(`Identificador inválido: ${id}`)
  return id
}

class TemplateStore {
  constructor(rootDir) {
    this.rootDir = rootDir
  }

  dirOf(id) {
    return path.join(this.rootDir, assertId(id))
  }

  uniqueId(name) {
    const base = slugify(name)
    let id = base
    for (let n = 2; fs.existsSync(path.join(this.rootDir, id)); n++) id = `${base}-${n}`
    return id
  }

  list() {
    if (!fs.existsSync(this.rootDir)) return []
    return fs
      .readdirSync(this.rootDir, { withFileTypes: true })
      .filter((entry) => entry.isDirectory())
      .map((entry) => {
        const file = path.join(this.rootDir, entry.name, 'project.json')
        if (!fs.existsSync(file)) return null
        try {
          const project = JSON.parse(fs.readFileSync(file, 'utf8'))
          return {
            id: entry.name,
            name: project.name,
            width: project.width,
            height: project.height,
            modified: fs.statSync(file).mtimeMs,
          }
        } catch {
          return null
        }
      })
      .filter(Boolean)
      .sort((a, b) => b.modified - a.modified)
  }

  load(id) {
    const dir = this.dirOf(id)
    const project = JSON.parse(fs.readFileSync(path.join(dir, 'project.json'), 'utf8'))
    project.id = id
    // O editor precisa de um URL para mostrar cada imagem já guardada.
    for (const layer of project.layers) {
      if (layer.kind === 'image') {
        layer.src = pathToFileURL(path.join(dir, 'assets', layer.file)).href
      }
    }
    return project
  }

  // newAssets: [{ layerId, name, bytes }] — imagens importadas desde a última gravação.
  save(project, newAssets = []) {
    if (!project || !Array.isArray(project.layers)) throw new Error('Projeto inválido')
    if (!(project.width > 0 && project.height > 0)) throw new Error('Resolução inválida')

    const id = project.id ? assertId(project.id) : this.uniqueId(project.name)
    const dir = path.join(this.rootDir, id)
    const assetsDir = path.join(dir, 'assets')
    fs.mkdirSync(assetsDir, { recursive: true })

    for (const asset of newAssets) {
      const layer = project.layers.find((l) => l.id === asset.layerId)
      if (!layer) continue
      let file = safeFileName(asset.name)
      const ext = path.extname(file)
      const stem = file.slice(0, -ext.length)
      for (let n = 2; fs.existsSync(path.join(assetsDir, file)); n++) file = `${stem}-${n}${ext}`
      fs.writeFileSync(path.join(assetsDir, file), Buffer.from(asset.bytes))
      layer.file = file
    }

    const stored = {
      ...project,
      id,
      layers: project.layers.map((layer) => {
        const { src, ...rest } = layer // src é só para o ecrã do editor
        return rest
      }),
    }
    for (const layer of stored.layers) {
      if (layer.kind === 'image' && !layer.file) {
        throw new Error(`A imagem "${layer.name}" não chegou a ser guardada`)
      }
    }

    fs.writeFileSync(path.join(dir, 'project.json'), JSON.stringify(stored, null, 2), 'utf8')
    fs.writeFileSync(path.join(dir, 'index.html'), buildTemplateHtml(stored), 'utf8')
    return { id, relpath: `/smartoverlay/${id}/index.html`, project: this.load(id) }
  }
}

module.exports = { TemplateStore, slugify, safeFileName }
