import { FKEYS } from './model.js'

const WHITE = 0xffffff
const BLACK = 0x000000
const RED = 0xcc0000

function button(name, text, actions, feedbacks = [], bgcolor = 0x202020) {
	return {
		type: 'simple',
		name,
		style: { text, size: 'auto', color: WHITE, bgcolor },
		steps: [{ down: actions.map((action) => ({ delay: 0, ...action })), up: [] }],
		feedbacks,
	}
}

/** Os presets do módulo, no formato do Companion 3 (secções, grupos e definições). */
export function buildPresets(label = 'smartcg') {
	const presets = {
		take: button('Take', `TAKE\n$(${label}:preview)`, [{ actionId: 'take', options: { item: '' } }], [
			{ feedbackId: 'anything_on_air', options: {}, style: { bgcolor: RED, color: WHITE } },
		]),
		out: button('Out', 'OUT', [{ actionId: 'out', options: { item: '' } }]),
		next: button('Seguinte', 'SEGUINTE', [{ actionId: 'next', options: {} }]),
		previous: button('Anterior', 'ANTERIOR', [{ actionId: 'previous', options: {} }]),
		update: button('Atualizar', 'ATUALIZAR', [{ actionId: 'update', options: { item: '' } }]),
		clear: button('Limpar tudo', 'LIMPAR', [{ actionId: 'clear', options: {} }], [], 0x660000),
		connected: {
			type: 'simple',
			name: 'Estado do motor',
			style: { text: `MOTOR\n$(${label}:on_air_count) no ar`, size: 'auto', color: BLACK, bgcolor: 0x888888 },
			steps: [{ down: [], up: [] }],
			feedbacks: [{ feedbackId: 'engine_connected', options: {}, style: { bgcolor: 0x00aa44, color: BLACK } }],
		},
	}
	for (const key of FKEYS) {
		presets[`key_${key}`] = button(
			`Tecla ${key}`,
			key,
			[{ actionId: 'key', options: { key } }],
			[{ feedbackId: 'key_on_air', options: { key }, style: { bgcolor: RED, color: WHITE } }],
		)
	}
	const structure = [
		{
			id: 'operar',
			name: 'Operar',
			definitions: [
				{ id: 'operar-principal', type: 'simple', name: 'Take, Out e antevisão', presets: ['take', 'out', 'next', 'previous', 'update', 'clear', 'connected'] },
			],
		},
		{
			id: 'teclas',
			name: 'Teclas F',
			definitions: [{ id: 'teclas-f', type: 'simple', name: 'F1 a F12', presets: FKEYS.map((key) => `key_${key}`) }],
		},
	]
	return { structure, presets }
}
