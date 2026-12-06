// Ponte entre a barra lateral (app/ui) e o processo principal.
const { contextBridge, ipcRenderer } = require('electron')

contextBridge.exposeInMainWorld('shellApi', {
  getState: () => ipcRenderer.invoke('shell:get-state'),
  onState: (callback) => ipcRenderer.on('shell:state', (event, state) => callback(state)),
  navigate: (section) => ipcRenderer.invoke('shell:navigate', section),
  openOutput: (displayId) => ipcRenderer.invoke('shell:open-output', displayId),
  closeOutput: () => ipcRenderer.invoke('shell:close-output'),
  restartEngine: () => ipcRenderer.invoke('shell:restart-engine'),
  setResolution: (value) => ipcRenderer.invoke('shell:set-resolution', value),
  copy: (text) => ipcRenderer.invoke('shell:copy', text),
  openFolder: (which) => ipcRenderer.invoke('shell:open-folder', which),
})
