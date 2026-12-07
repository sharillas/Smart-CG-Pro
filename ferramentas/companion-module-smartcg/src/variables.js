/** As variáveis do módulo. Os valores vêm de model.summarize. */
export const VARIABLES = {
	preview: { name: 'Título do item da antevisão' },
	last_taken: { name: 'Título do último item que entrou' },
	on_air_count: { name: 'Quantos itens estão no ar' },
	on_air_titles: { name: 'Títulos dos itens que estão no ar' },
	rundown: { name: 'Nome do alinhamento aberto' },
	project: { name: 'Nome do projeto aberto' },
	items: { name: 'Quantos itens tem o alinhamento' },
	engine_version: { name: 'Versão do motor' },
}

/** Valores com o motor desligado. */
export const OFFLINE_VALUES = {
	preview: '',
	last_taken: '',
	on_air_count: 0,
	on_air_titles: '',
	rundown: '',
	project: '',
	items: 0,
	engine_version: '',
}
