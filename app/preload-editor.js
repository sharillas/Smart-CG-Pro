// Ponte entre o editor (/editor) e o processo principal: o editor nunca toca
// no disco nem na rede diretamente.
const { contextBridge, ipcRenderer } = require('electron')

contextBridge.exposeInMainWorld('overlayApi', {
  list: () => ipcRenderer.invoke('editor:list'),
  load: (id) => ipcRenderer.invoke('editor:load', id),
  save: (project, newAssets) => ipcRenderer.invoke('editor:save', { project, newAssets }),
  playout: (request) => ipcRenderer.invoke('editor:playout', request),
  info: () => ipcRenderer.invoke('editor:info'),
  projects: () => ipcRenderer.invoke('editor:projects'),
  sendToProject: (request) => ipcRenderer.invoke('editor:send-to-project', request),
})
