#pragma once

#include <smartcg/core/media_import.h>

#include <QString>

#include <memory>

namespace smartcg {

// O ffmpeg que o motor lança para importar vídeos: o da variável SMARTCG_FFMPEG, senão o ffmpeg.exe que está ao lado do
// motor (o instalador traz um), senão o do PATH. Vazio se não houver nenhum. O motor não o carrega nem liga a ele.
QString ffmpegProgram();

// A fila de importação a funcionar com esse ffmpeg. Cada conversão é um processo à parte: se falhar ou demorar,
// o ar não nota. Passa dos 30 minutos, é interrompida.
std::unique_ptr<MediaImporter> makeMediaImporter();

}  // namespace smartcg
