// O que o módulo sabe tirar do alinhamento que o motor envia. Sem dependências do Companion: testa-se à parte.

export const FKEYS = Array.from({ length: 12 }, (_, i) => `F${i + 1}`)

/** O texto de um item nos botões: o nome que lhe deram, senão o título, senão o id. */
export function itemLabel(item) {
	if (!item) return ''
	return item.name || item.title || item.id
}

function itemById(rundown, id) {
	return (rundown?.items ?? []).find((item) => item.id === id)
}

/** O que está no ar, por ordem do alinhamento. `leaving` (a sair) ainda conta como no ar. */
export function onAirItems(rundown) {
	return (rundown?.items ?? []).filter((item) => item.status === 'onair' || item.status === 'leaving')
}

export function isOnAir(rundown, id) {
	const item = itemById(rundown, id)
	return !!item && (item.status === 'onair' || item.status === 'leaving')
}

export function isPreview(rundown, id) {
	return !!id && rundown?.cursor === id
}

export function keyIsOnAir(rundown, key) {
	const item = (rundown?.items ?? []).find((candidate) => candidate.key === key)
	return !!item && (item.status === 'onair' || item.status === 'leaving')
}

/** Os valores das variáveis do módulo. */
export function summarize(rundown, state) {
	const onAir = onAirItems(rundown)
	return {
		preview: itemLabel(itemById(rundown, rundown?.cursor)),
		last_taken: itemLabel(itemById(rundown, rundown?.lastTaken)),
		on_air_count: onAir.length,
		on_air_titles: onAir.map(itemLabel).join(', '),
		rundown: rundown?.rundown?.name ?? '',
		project: rundown?.project?.name ?? '',
		items: (rundown?.items ?? []).length,
		engine_version: state?.version ?? '',
	}
}

/** As escolhas de um menu de itens: "3. Maria Antónia Lopes". */
export function itemChoices(rundown) {
	return (rundown?.items ?? []).map((item, index) => ({ id: item.id, label: `${index + 1}. ${itemLabel(item)}` }))
}

/** Muda quando a lista de itens muda (ou os seus títulos): só então se refazem os menus. */
export function itemsSignature(rundown) {
	return (rundown?.items ?? []).map((item) => `${item.id}\u0000${itemLabel(item)}`).join('\u0001')
}

export function sceneChoices(scenes) {
	return (scenes ?? []).map((scene) => ({ id: scene.id, label: scene.name || scene.id }))
}

/** "Maria|Diretora" → {f0: "Maria", f1: "Diretora"}: os campos de uma cena, um por linha ou separados por "|". */
export function parseFieldLines(text) {
	const fields = {}
	if (!text) return fields
	const parts = String(text).split(/\r?\n|\|/)
	parts.forEach((part, index) => {
		fields[`f${index}`] = part.trim()
	})
	return fields
}
