#include <smartcg/core/monitor_frame.h>

#include <atomic>
#include <cstring>

namespace smartcg {

namespace {

constexpr std::uint32_t kMagic = 0x4D474353;  // "SCGM"
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kHeaderBytes = 64;
constexpr int kMaxImages = 8;
constexpr int kMaxSide = 8192;

struct Header {
  std::uint32_t magic, version, width, height, images;
};

// Uma por imagem, a seguir ao cabeçalho. A sequência é ímpar enquanto a imagem está a ser escrita.
struct Slot {
  std::atomic<std::uint32_t> sequence;
  std::uint32_t reserved;
  std::atomic<std::uint64_t> frame;
};
static_assert(sizeof(Slot) == 16, "a zona dos monitores tem um formato fixo entre processos");
static_assert(std::atomic<std::uint32_t>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free);

// Os píxeis começam depois do cabeçalho e das fichas de todas as imagens que a zona pode ter.
constexpr std::size_t kPixelsOffset = kHeaderBytes + static_cast<std::size_t>(kMaxImages) * sizeof(Slot);
std::size_t imageBytes(int width, int height) { return static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4; }

Slot* slot(void* base, int index) { return reinterpret_cast<Slot*>(static_cast<std::uint8_t*>(base) + kHeaderBytes) + index; }
const Slot* slot(const void* base, int index) { return reinterpret_cast<const Slot*>(static_cast<const std::uint8_t*>(base) + kHeaderBytes) + index; }

bool sane(int width, int height, int images) {
  return width > 0 && height > 0 && width <= kMaxSide && height <= kMaxSide && images > 0 && images <= kMaxImages;
}

}  // namespace

std::size_t monitorBytes(int width, int height, int images) {
  if (!sane(width, height, images)) return 0;
  return kPixelsOffset + static_cast<std::size_t>(images) * imageBytes(width, height);
}

void initMonitor(void* base, int width, int height, int images) {
  std::memset(base, 0, monitorBytes(width, height, images));
  const Header header{kMagic, kVersion, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), static_cast<std::uint32_t>(images)};
  std::memcpy(base, &header, sizeof header);
}

std::uint8_t* beginWrite(void* base, int index) {
  Header header;
  std::memcpy(&header, base, sizeof header);
  slot(base, index)->sequence.fetch_add(1, std::memory_order_acq_rel);  // fica ímpar
  return static_cast<std::uint8_t*>(base) + kPixelsOffset +
         static_cast<std::size_t>(index) * imageBytes(static_cast<int>(header.width), static_cast<int>(header.height));
}

void endWrite(void* base, int index) {
  Slot* s = slot(base, index);
  s->frame.fetch_add(1, std::memory_order_release);
  s->sequence.fetch_add(1, std::memory_order_release);  // volta a par
}

bool monitorLayout(const void* base, std::size_t bytes, MonitorLayout& out) {
  if (!base || bytes < kHeaderBytes) return false;
  Header header;
  std::memcpy(&header, base, sizeof header);
  if (header.magic != kMagic || header.version != kVersion) return false;
  if (header.width > static_cast<std::uint32_t>(kMaxSide) || header.height > static_cast<std::uint32_t>(kMaxSide) ||
      header.images > static_cast<std::uint32_t>(kMaxImages))
    return false;
  const MonitorLayout layout{static_cast<int>(header.width), static_cast<int>(header.height), static_cast<int>(header.images)};
  const std::size_t needed = monitorBytes(layout.width, layout.height, layout.images);
  if (needed == 0 || needed > bytes) return false;
  out = layout;
  return true;
}

bool readImage(const void* base, std::size_t bytes, int index, std::uint8_t* dst, std::uint64_t* frame) {
  MonitorLayout layout;
  if (!monitorLayout(base, bytes, layout) || index < 0 || index >= layout.images) return false;
  const Slot* s = slot(base, index);
  const std::size_t size = imageBytes(layout.width, layout.height);
  const std::uint8_t* pixels = static_cast<const std::uint8_t*>(base) + kPixelsOffset + static_cast<std::size_t>(index) * size;
  // Três tentativas: se o escritor estiver sempre a meio (ou tiver morrido a meio), fica-se com a imagem anterior.
  for (int attempt = 0; attempt < 3; attempt++) {
    const std::uint32_t before = s->sequence.load(std::memory_order_acquire);
    if (before & 1u) continue;
    const std::uint64_t number = s->frame.load(std::memory_order_acquire);
    if (number == 0 || number == *frame) return false;
    std::memcpy(dst, pixels, size);
    if (s->sequence.load(std::memory_order_acquire) != before) continue;
    *frame = number;
    return true;
  }
  return false;
}

}  // namespace smartcg
