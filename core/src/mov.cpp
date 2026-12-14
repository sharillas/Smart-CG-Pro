#include <smartcg/core/mov.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <functional>

namespace smartcg {

namespace {

constexpr std::uint64_t kMaxMoov = 256ull * 1024 * 1024;  // o índice de um ficheiro normal tem poucos MB

struct Reader {
  const std::uint8_t* p;
  std::size_t n;
  std::uint32_t u8(std::size_t at) const { need(at, 1); return p[at]; }
  std::uint32_t u16(std::size_t at) const { need(at, 2); return static_cast<std::uint32_t>(p[at] << 8 | p[at + 1]); }
  std::uint32_t u32(std::size_t at) const {
    need(at, 4);
    return static_cast<std::uint32_t>(p[at]) << 24 | static_cast<std::uint32_t>(p[at + 1]) << 16 | static_cast<std::uint32_t>(p[at + 2]) << 8 | p[at + 3];
  }
  std::uint64_t u64(std::size_t at) const { return static_cast<std::uint64_t>(u32(at)) << 32 | u32(at + 4); }
  std::string fourcc(std::size_t at) const { need(at, 4); return std::string(reinterpret_cast<const char*>(p + at), 4); }
  void need(std::size_t at, std::size_t count) const {
    if (at > n || count > n - at) throw MediaError("o índice do ficheiro MOV está cortado");
  }
};

struct Atom {
  std::string type;
  std::size_t body = 0, end = 0;  // o conteúdo, dentro do Reader
};

// Os átomos que há entre `begin` e `end`.
std::vector<Atom> children(const Reader& r, std::size_t begin, std::size_t end) {
  std::vector<Atom> out;
  std::size_t pos = begin;
  while (pos + 8 <= end) {
    std::uint64_t size = r.u32(pos);
    std::size_t header = 8;
    if (size == 1) { size = r.u64(pos + 8); header = 16; }
    else if (size == 0) size = end - pos;
    if (size < header || size > end - pos) throw MediaError("o índice do ficheiro MOV está estragado");
    out.push_back({r.fourcc(pos + 4), pos + header, pos + static_cast<std::size_t>(size)});
    pos += static_cast<std::size_t>(size);
  }
  return out;
}

const Atom* find(const std::vector<Atom>& list, const char* type) {
  for (const Atom& a : list) if (a.type == type) return &a;
  return nullptr;
}

}  // namespace

MovVideo MovVideo::open(const std::filesystem::path& file) {
  std::ifstream in(file, std::ios::binary);
  if (!in) throw MediaError("não consigo abrir o vídeo " + file.filename().string());

  // Procura o 'moov' sem ler o resto: os átomos do primeiro nível.
  std::uint64_t moovStart = 0, moovSize = 0;
  in.seekg(0, std::ios::end);
  const std::uint64_t fileSize = static_cast<std::uint64_t>(in.tellg());
  for (std::uint64_t pos = 0; pos + 8 <= fileSize;) {
    std::uint8_t head[16];
    in.clear();
    in.seekg(static_cast<std::streamoff>(pos));
    in.read(reinterpret_cast<char*>(head), 16 <= fileSize - pos ? 16 : static_cast<std::streamsize>(fileSize - pos));
    const Reader r{head, 16};
    std::uint64_t size = r.u32(0);
    std::uint64_t header = 8;
    if (size == 1) { size = r.u64(8); header = 16; }
    else if (size == 0) size = fileSize - pos;
    if (size < header || size > fileSize - pos) throw MediaError(file.filename().string() + " não é um ficheiro MOV válido");
    if (r.fourcc(4) == "moov") { moovStart = pos + header; moovSize = size - header; break; }
    pos += size;
  }
  if (moovSize == 0) throw MediaError(file.filename().string() + " não é um ficheiro MOV (não tem índice)");
  if (moovSize > kMaxMoov) throw MediaError("o índice do ficheiro MOV é grande demais");
  std::vector<std::uint8_t> moov(static_cast<std::size_t>(moovSize));
  in.clear();
  in.seekg(static_cast<std::streamoff>(moovStart));
  in.read(reinterpret_cast<char*>(moov.data()), static_cast<std::streamsize>(moov.size()));
  if (static_cast<std::uint64_t>(in.gcount()) != moovSize) throw MediaError("o ficheiro MOV está cortado");

  const Reader r{moov.data(), moov.size()};
  MovVideo video;
  video.file_ = file;
  for (const Atom& trak : children(r, 0, moov.size())) {
    if (trak.type != "trak") continue;
    const std::vector<Atom> trakChildren = children(r, trak.body, trak.end);
    const Atom* mdia = find(trakChildren, "mdia");
    if (!mdia) continue;
    const std::vector<Atom> media = children(r, mdia->body, mdia->end);
    const Atom* hdlr = find(media, "hdlr");
    const Atom* mdhd = find(media, "mdhd");
    const Atom* minf = find(media, "minf");
    if (!hdlr || !mdhd || !minf || r.fourcc(hdlr->body + 8) != "vide") continue;
    const std::vector<Atom> minfChildren = children(r, minf->body, minf->end);
    const Atom* stbl = find(minfChildren, "stbl");
    if (!stbl) continue;
    const std::vector<Atom> table = children(r, stbl->body, stbl->end);
    const Atom *stsd = find(table, "stsd"), *stts = find(table, "stts"), *stsz = find(table, "stsz"), *stsc = find(table, "stsc"),
               *stco = find(table, "stco"), *co64 = find(table, "co64");
    if (!stsd || !stts || !stsz || !stsc || (!stco && !co64)) throw MediaError("o vídeo do ficheiro MOV não tem tabela de amostras");

    const bool version1 = r.u8(mdhd->body) == 1;
    const std::uint64_t timescale = r.u32(mdhd->body + (version1 ? 20 : 12));
    if (r.u32(stsd->body + 4) < 1) throw MediaError("o vídeo do ficheiro MOV não diz o seu codec");
    const std::size_t entry = stsd->body + 8;
    video.codec_ = r.fourcc(entry + 4);
    video.width_ = static_cast<int>(r.u16(entry + 32));
    video.height_ = static_cast<int>(r.u16(entry + 34));

    const std::uint32_t count = r.u32(stsz->body + 8), fixedSize = r.u32(stsz->body + 4);
    if (count == 0) throw MediaError("o vídeo do ficheiro MOV não tem frames");
    std::vector<std::uint32_t> sizes(count, fixedSize);
    if (fixedSize == 0) for (std::uint32_t i = 0; i < count; i++) sizes[i] = r.u32(stsz->body + 12 + static_cast<std::size_t>(i) * 4);

    const std::uint32_t chunkCount = r.u32((stco ? stco : co64)->body + 4);
    const std::uint32_t runs = r.u32(stsc->body + 4);
    std::size_t sample = 0;
    video.samples_.reserve(count);
    for (std::uint32_t chunk = 1; chunk <= chunkCount && sample < count; chunk++) {
      // Quantas amostras tem este bloco: a última entrada do stsc cujo primeiro bloco não passa deste.
      std::uint32_t perChunk = 0;
      for (std::uint32_t i = 0; i < runs; i++) {
        const std::size_t at = stsc->body + 8 + static_cast<std::size_t>(i) * 12;
        if (r.u32(at) <= chunk) perChunk = r.u32(at + 4);
      }
      std::uint64_t offset = stco ? r.u32(stco->body + 8 + static_cast<std::size_t>(chunk - 1) * 4) : r.u64(co64->body + 8 + static_cast<std::size_t>(chunk - 1) * 8);
      for (std::uint32_t i = 0; i < perChunk && sample < count; i++, sample++) {
        if (offset + sizes[sample] > fileSize) throw MediaError("o ficheiro MOV está cortado: faltam frames");
        video.samples_.push_back({offset, sizes[sample]});
        offset += sizes[sample];
      }
    }
    if (video.samples_.size() != count) throw MediaError("a tabela de amostras do ficheiro MOV não bate certo");

    std::uint64_t duration = 0;
    const std::uint32_t entries = r.u32(stts->body + 4);
    for (std::uint32_t i = 0; i < entries; i++)
      duration += static_cast<std::uint64_t>(r.u32(stts->body + 8 + static_cast<std::size_t>(i) * 8)) * r.u32(stts->body + 12 + static_cast<std::size_t>(i) * 8);
    video.fps_ = duration > 0 && timescale > 0 ? static_cast<double>(count) * static_cast<double>(timescale) / static_cast<double>(duration) : 25.0;
    return video;
  }
  throw MediaError(file.filename().string() + " não tem pista de vídeo");
}

std::vector<std::uint8_t> MovVideo::readSample(std::int64_t index) const {
  if (index < 0 || index >= frameCount()) throw MediaError("o vídeo não tem o frame " + std::to_string(index));
  const Sample& s = samples_[static_cast<std::size_t>(index)];
  std::ifstream in(file_, std::ios::binary);
  if (!in) throw MediaError("não consigo abrir o vídeo " + file_.filename().string());
  in.seekg(static_cast<std::streamoff>(s.offset));
  std::vector<std::uint8_t> bytes(s.size);
  in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  if (static_cast<std::uint64_t>(in.gcount()) != s.size) throw MediaError("o vídeo acabou antes do frame " + std::to_string(index));
  return bytes;
}

}  // namespace smartcg
