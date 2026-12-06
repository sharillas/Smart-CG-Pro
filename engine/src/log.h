#pragma once

#include <filesystem>
#include <string>

namespace smartcg {

// Abre (ou continua) o registo do dia: <pasta>/<prefixo>-AAAA-MM-DD.log. Sem isto, as linhas só vão para o stderr.
void openLog(const std::filesystem::path& directory, const std::string& prefix);

// Escreve uma linha com a hora. Pode ser chamada de qualquer fio.
void logLine(const std::string& text);

}  // namespace smartcg
