import assert from 'node:assert/strict'
import { existsSync, readFileSync } from 'node:fs'
import { test } from 'node:test'
import { buildActions } from '../src/actions.js'
import { buildFeedbacks } from '../src/feedbacks.js'
import { FKEYS } from '../src/model.js'
import { buildPresets } from '../src/presets.js'
import { OFFLINE_VALUES, VARIABLES } from '../src/variables.js'

const read = (path) => JSON.parse(readFileSync(new URL(path, import.meta.url), 'utf8'))
const actions = buildActions({}, { rundown: null, scenes: [], log: () => {} })
const feedbacks = buildFeedbacks({ rundown: null, connected: false })
const { structure, presets } = buildPresets('smartcg')

test('os presets só usam ações e feedbacks que existem, com as opções que eles têm', () => {
	for (const [id, preset] of Object.entries(presets)) {
		for (const step of preset.steps)
			for (const action of [...step.down, ...step.up]) {
				assert.ok(actions[action.actionId], `${id}: a ação ${action.actionId} não existe`)
				const known = actions[action.actionId].options.map((option) => option.id)
				for (const option of Object.keys(action.options)) assert.ok(known.includes(option), `${id}: ${action.actionId} não tem a opção ${option}`)
			}
		for (const feedback of preset.feedbacks) {
			assert.ok(feedbacks[feedback.feedbackId], `${id}: o feedback ${feedback.feedbackId} não existe`)
			const known = feedbacks[feedback.feedbackId].options.map((option) => option.id)
			for (const option of Object.keys(feedback.options)) assert.ok(known.includes(option), `${id}: ${feedback.feedbackId} não tem a opção ${option}`)
		}
	}
})

test('a estrutura dos presets aponta só para presets que existem, e cada um aparece uma vez', () => {
	const listed = structure.flatMap((section) => section.definitions.flatMap((group) => group.presets))
	for (const id of listed) assert.ok(presets[id], `o preset ${id} não existe`)
	assert.equal(new Set(listed).size, listed.length)
	assert.deepEqual(Object.keys(presets).sort(), [...listed].sort())
	for (const key of FKEYS) assert.ok(presets[`key_${key}`])
})

test('os presets usam o nome que o utilizador deu à ligação nas variáveis', () => {
	assert.match(buildPresets('cg-principal').presets.take.style.text, /\$\(cg-principal:preview\)/)
})

test('as variáveis têm definição e valor para o motor desligado', () => {
	assert.deepEqual(Object.keys(VARIABLES).sort(), Object.keys(OFFLINE_VALUES).sort())
})

test('o manifesto e o package.json dizem a mesma versão e o ponto de entrada existe', () => {
	const manifest = read('../companion/manifest.json')
	const pkg = read('../package.json')
	assert.equal(manifest.version, pkg.version)
	assert.equal(manifest.type, 'connection')
	assert.ok(existsSync(new URL(`../companion/${manifest.runtime.entrypoint}`, import.meta.url)))
	assert.ok(existsSync(new URL('../companion/HELP.md', import.meta.url)))
	assert.equal(manifest.license, 'MIT')
})

test('o módulo não traz marcas de terceiros nem de ferramentas de IA', () => {
	const text = ['../companion/manifest.json', '../package.json', '../companion/HELP.md'].map((file) => readFileSync(new URL(file, import.meta.url), 'utf8')).join('\n').toLowerCase()
	assert.doesNotMatch(text, /spx|claude|anthropic/)
})
