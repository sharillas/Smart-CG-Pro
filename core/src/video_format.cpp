#include <smartcg/core/video_format.h>

namespace smartcg {
namespace {

constexpr FrameRate kRate30{30, 1};

constexpr VideoFormat kFormats[] = {
    {"1080p50", 1920, 1080, kRate50, false},   {"1080p5994", 1920, 1080, kRate5994, false}, {"1080p60", 1920, 1080, kRate60, false},
    {"1080p25", 1920, 1080, kRate25, false},   {"1080p2997", 1920, 1080, kRate2997, false}, {"1080p30", 1920, 1080, kRate30, false},
    {"1080i50", 1920, 1080, kRate50, true},    {"1080i5994", 1920, 1080, kRate5994, true},
    {"2160p50", 3840, 2160, kRate50, false},   {"2160p5994", 3840, 2160, kRate5994, false}, {"2160p60", 3840, 2160, kRate60, false},
    {"2160p25", 3840, 2160, kRate25, false},   {"2160p2997", 3840, 2160, kRate2997, false}, {"2160p30", 3840, 2160, kRate30, false},
    {"720p50", 1280, 720, kRate50, false},     {"720p5994", 1280, 720, kRate5994, false},   {"720p60", 1280, 720, kRate60, false},
};

}  // namespace

std::span<const VideoFormat> videoFormats() { return kFormats; }

const VideoFormat* findVideoFormat(std::string_view id) {
  for (const VideoFormat& format : kFormats)
    if (format.id == id) return &format;
  return nullptr;
}

}  // namespace smartcg
