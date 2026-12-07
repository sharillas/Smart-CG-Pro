#include <smartcg/core/tsl.h>

namespace smartcg {

TslPacket parseTsl31(std::span<const std::uint8_t> datagram) {
  TslPacket out;
  if (datagram.empty()) return out;
  if (datagram.size() % kTslPacket != 0) { out.rejected = 1; return out; }
  for (std::size_t at = 0; at < datagram.size(); at += kTslPacket) {
    if (out.displays.size() >= kMaxTslDisplays) { ++out.rejected; break; }
    const std::uint8_t* p = datagram.data() + at;
    if ((p[0] & 0x80) == 0) { ++out.rejected; continue; }
    TslDisplay display;
    display.address = p[0] & 0x7F;
    for (int i = 0; i < 4; ++i) display.tally[static_cast<std::size_t>(i)] = (p[1] >> i) & 1;
    std::string text;
    for (int i = 2; i < 18; ++i) text.push_back(p[i] >= 0x20 && p[i] < 0x7F ? static_cast<char>(p[i]) : ' ');
    while (!text.empty() && text.back() == ' ') text.pop_back();
    display.text = std::move(text);
    out.displays.push_back(std::move(display));
  }
  return out;
}

std::vector<TallyEvent> TallyTracker::update(const TslPacket& packet) {
  std::vector<TallyEvent> events;
  for (const TslDisplay& display : packet.displays) {
    const auto found = last_.find(display.address);
    for (std::size_t lamp = 0; lamp < 4; ++lamp) {
      const bool before = found != last_.end() && found->second[lamp];
      if (display.tally[lamp] != before) events.push_back({display.address, static_cast<int>(lamp) + 1, display.tally[lamp]});
    }
    last_[display.address] = display.tally;
  }
  return events;
}

}  // namespace smartcg
