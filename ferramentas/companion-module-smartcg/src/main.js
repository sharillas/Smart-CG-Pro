import { InstanceBase, InstanceStatus } from '@companion-module/base'
import { SmartCgClient } from './api.js'
import { buildActions } from './actions.js'
import { buildFeedbacks } from './feedbacks.js'
import { buildPresets } from './presets.js'
import { itemsSignature, summarize } from './model.js'
import { OFFLINE_VALUES, VARIABLES } from './variables.js'
import { UpgradeScripts } from './upgrades.js'

export { UpgradeScripts }

export default class SmartCgInstance extends InstanceBase {
	constructor(internal) {
		super(internal)
		this.client = null
		this.context = { rundown: null, connected: false, scenes: [], log: (level, text) => this.log(level, text) }
		this.signature = ''
	}

	async init(config) {
		this.config = config
		this.setVariableDefinitions(VARIABLES)
		this.setVariableValues(OFFLINE_VALUES)
		const { structure, presets } = buildPresets(this.label)
		this.setPresetDefinitions(structure, presets)
		this.defineFeedbacks()
		this.connect()
	}

	async destroy() {
		this.client?.stop()
		this.client = null
	}

	async configUpdated(config) {
		this.config = config
		this.client?.stop()
		this.connect()
	}

	getConfigFields() {
		return [
			{ type: 'textinput', id: 'host', label: 'Servidor do motor', width: 8, default: '127.0.0.1' },
			{ type: 'number', id: 'port', label: 'Porta da API (o WebSocket usa a seguinte)', width: 4, min: 1, max: 65534, default: 5700 },
		]
	}

	connect() {
		const host = String(this.config?.host || '127.0.0.1').trim()
		const port = Number(this.config?.port) || 5700
		this.updateStatus(InstanceStatus.Connecting)
		this.context.connected = false
		this.client = new SmartCgClient({ host, port })
		this.defineActions()
		this.client.on('status', (status) => {
			this.context.connected = status.connected
			if (status.connected) {
				this.updateStatus(InstanceStatus.Ok)
				this.client.scenes().then((scenes) => {
					this.context.scenes = scenes
					this.defineActions()
				}).catch(() => {})
			} else {
				this.updateStatus(InstanceStatus.ConnectionFailure, status.reason || 'o motor não responde')
				this.context.rundown = null
				this.setVariableValues(OFFLINE_VALUES)
			}
			this.checkAllFeedbacks()
		})
		this.client.on('rundown', (rundown) => {
			this.context.rundown = rundown
			this.setVariableValues(summarize(rundown, this.client.state))
			// Os menus de itens só se refazem quando a lista muda, não a cada alteração de estado.
			const signature = itemsSignature(rundown)
			if (signature !== this.signature) {
				this.signature = signature
				this.defineActions()
			}
			this.checkAllFeedbacks()
		})
		this.client.on('state', (state) => this.setVariableValues({ engine_version: state.version ?? '' }))
		this.client.start()
	}

	defineActions() {
		this.setActionDefinitions(buildActions(this.client, this.context))
	}

	defineFeedbacks() {
		this.setFeedbackDefinitions(buildFeedbacks(this.context))
	}
}
