#pragma once

#include <cstddef>
#include <cstdint>

namespace smartcg {

// A zona de memória por onde o motor mostra imagens ao Studio (Programa e Antevisão): um cabeçalho e
// `images` imagens do mesmo tamanho, em BGRA premultiplied de 8 bits, linhas seguidas sem folga.
// Um só escritor (o fio de render do motor) e os leitores que houver, noutros processos. O leitor nunca fica
// com uma imagem a meio: ou copia uma inteira, ou fica com a que tinha.
struct MonitorLayout {
  int width = 0, height = 0, images = 0;
};

std::size_t monitorBytes(int width, int height, int images);  // o tamanho que a zona tem de ter
void initMonitor(void* base, int width, int height, int images);

// Escritor: entre beginWrite e endWrite os leitores não aceitam essa imagem. beginWrite devolve os píxeis.
std::uint8_t* beginWrite(void* base, int index);
void endWrite(void* base, int index);

// Leitor. `bytes` é o tamanho da zona que se conseguiu abrir: um cabeçalho que não bata certo com ele é recusado.
bool monitorLayout(const void* base, std::size_t bytes, MonitorLayout& out);
// Copia a imagem `index` para `dst` (width*height*4 bytes) se houver uma mais recente do que `*frame`, e
// atualiza `*frame`. false se não há imagem nova, se está a ser escrita neste instante, ou se a zona não serve.
// Começar com *frame = 0: uma imagem nunca escrita tem o número 0.
bool readImage(const void* base, std::size_t bytes, int index, std::uint8_t* dst, std::uint64_t* frame);

}  // namespace smartcg
