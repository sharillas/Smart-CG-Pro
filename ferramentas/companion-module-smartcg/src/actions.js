import { FKEYS, itemChoices, parseFieldLines, sceneChoices } from './model.js'

const NO_ITEM = { id: '', label: '(o da antevisão)' }

function itemOption(rundown, { id = 'item', label = 'Item', allowPreview = false } = {}) {
	const choices = itemChoices(rundown)
	if (allowPreview) choices.unshift(NO_ITEM)
	return { type: 'dropdown', id, label, choices, default: allowPreview ? '' : (choices[0]?.id ?? ''), allowCustom: true }
}

/** O que cada comando do alinhamento pede à API. */
function body(command, options, withItem) {
	const request = { command }
	if (withItem && options.item) request.item = String(options.item)
	return request
}

/**
 * As ações do módulo.
 * @param client o cliente do motor (SmartCgClient)
 * @param {{rundown: object|null, scenes: object[], log: (level: string, text: string) => void}} context
 */
export function buildActions(client, context) {
	const rundown = context.rundown
	const run = (build) => async (event) => {
		try {
			await build(event.options)
		} catch (error) {
			context.log('warn', `${error.message}`)
			throw error
		}
	}
	const send = (command, withItem) => run((options) => client.command(body(command, options, withItem)))

	return {
		take: {
			name: 'Pôr no ar (Take)',
			description: 'Sem item: põe no ar o da antevisão e passa a antevisão ao seguinte. Com item: põe esse no ar e não mexe na antevisão',
			options: [itemOption(rundown, { allowPreview: true })],
			callback: send('take', true),
		},
		out: {
			name: 'Tirar do ar (Out)',
			description: 'Sem item: tira o último que entrou. Com item: tira esse',
			options: [itemOption(rundown, { allowPreview: true })],
			callback: send('out', true),
		},
		toggle: {
			name: 'Alternar item (entra se não está, sai se está)',
			options: [itemOption(rundown)],
			callback: send('toggle', true),
		},
		update: {
			name: 'Atualizar o que está no ar',
			description: 'Leva para o ar o texto atual do item, sem repetir a animação',
			options: [itemOption(rundown)],
			callback: send('update', true),
		},
		next: { name: 'Antevisão: seguinte', options: [], callback: send('next', false) },
		previous: { name: 'Antevisão: anterior', options: [], callback: send('previous', false) },
		cursor: {
			name: 'Antevisão: escolher item',
			options: [itemOption(rundown)],
			callback: run((options) => client.command({ command: 'cursor', item: String(options.item ?? '') })),
		},
		key: {
			name: 'Tecla F (põe e tira o item que a tem)',
			options: [{ type: 'dropdown', id: 'key', label: 'Tecla', choices: FKEYS.map((key) => ({ id: key, label: key })), default: 'F1' }],
			callback: run((options) => client.command({ command: 'key', key: String(options.key) })),
		},
		clear: { name: 'Limpar tudo', callback: send('clear', false), options: [] },
		play_scene: {
			name: 'Pôr uma cena no ar (sem alinhamento)',
			description: 'Texto dos campos: um por linha, ou separados por "|", pela ordem dos campos da cena',
			options: [
				{ type: 'dropdown', id: 'scene', label: 'Cena', choices: sceneChoices(context.scenes), default: context.scenes[0]?.id ?? '', allowCustom: true },
				{ type: 'textinput', id: 'fields', label: 'Campos', default: '' },
				{ type: 'number', id: 'layer', label: 'Camada (0: a da cena)', default: 0, min: 0, max: 99 },
			],
			callback: run((options) => {
				const request = { command: 'play', scene: String(options.scene), fields: parseFieldLines(options.fields) }
				if (Number(options.layer) > 0) request.layer = Number(options.layer)
				return client.playout(request)
			}),
		},
		stop_layer: {
			name: 'Tirar uma camada do ar',
			options: [{ type: 'number', id: 'layer', label: 'Camada', default: 10, min: 0, max: 99 }],
			callback: run((options) => client.playout({ command: 'stop', layer: Number(options.layer) })),
		},
	}
}
