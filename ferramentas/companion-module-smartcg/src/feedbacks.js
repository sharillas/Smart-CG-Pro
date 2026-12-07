import { FKEYS, isOnAir, isPreview, keyIsOnAir, onAirItems } from './model.js'

const RED = 0xcc0000
const GREEN = 0x00aa44
const WHITE = 0xffffff
const BLACK = 0x000000

/** Os feedbacks do módulo. `context.rundown` e `context.connected` são lidos no momento de cada cálculo. */
export function buildFeedbacks(context) {
	const itemOptions = [{ type: 'textinput', id: 'item', label: 'Id do item (por exemplo i3)', default: 'i1' }]
	return {
		item_on_air: {
			type: 'boolean',
			name: 'Item no ar',
			defaultStyle: { bgcolor: RED, color: WHITE },
			options: itemOptions,
			callback: (feedback) => isOnAir(context.rundown, String(feedback.options.item)),
		},
		item_in_preview: {
			type: 'boolean',
			name: 'Item na antevisão',
			defaultStyle: { bgcolor: GREEN, color: BLACK },
			options: itemOptions,
			callback: (feedback) => isPreview(context.rundown, String(feedback.options.item)),
		},
		key_on_air: {
			type: 'boolean',
			name: 'Tecla F no ar',
			defaultStyle: { bgcolor: RED, color: WHITE },
			options: [{ type: 'dropdown', id: 'key', label: 'Tecla', choices: FKEYS.map((key) => ({ id: key, label: key })), default: 'F1' }],
			callback: (feedback) => keyIsOnAir(context.rundown, String(feedback.options.key)),
		},
		anything_on_air: {
			type: 'boolean',
			name: 'Há alguma coisa no ar',
			defaultStyle: { bgcolor: RED, color: WHITE },
			options: [],
			callback: () => onAirItems(context.rundown).length > 0,
		},
		engine_connected: {
			type: 'boolean',
			name: 'Motor ligado',
			defaultStyle: { bgcolor: GREEN, color: BLACK },
			options: [],
			callback: () => context.connected,
		},
	}
}
