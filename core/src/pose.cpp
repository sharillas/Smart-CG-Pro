#include <smartcg/core/pose.h>

#include <algorithm>
#include <cmath>

namespace smartcg {

namespace {

void apply(Pose& pose, const Segment& segment, std::string_view nodeId, double t) {
  for (const TrackBinding& binding : segment.tracks) {
    if (binding.track.empty()) continue;
    if (binding.node != "*" && binding.node != nodeId) continue;
    const double v = binding.track.at(t);
    switch (binding.property) {
      case Property::Opacity:
        pose.opacity *= v;
        break;
      case Property::OffsetX:
        pose.offsetX += v;
        break;
      case Property::OffsetY:
        pose.offsetY += v;
        break;
      case Property::Scale:
        pose.scale *= v;
        break;
      case Property::ClipLeft:
        pose.clipLeft = std::max(pose.clipLeft, std::clamp(v, 0.0, 1.0));
        break;
      case Property::ClipRight:
        pose.clipRight = std::max(pose.clipRight, std::clamp(v, 0.0, 1.0));
        break;
      case Property::ClipTop:
        pose.clipTop = std::max(pose.clipTop, std::clamp(v, 0.0, 1.0));
        break;
      case Property::ClipBottom:
        pose.clipBottom = std::max(pose.clipBottom, std::clamp(v, 0.0, 1.0));
        break;
    }
  }
}

}  // namespace

Pose poseOf(const Scene& scene, std::string_view nodeId, SegmentKind kind, double t) {
  Pose pose;
  if (kind == SegmentKind::Hold) return pose;
  apply(pose, kind == SegmentKind::In ? scene.in : scene.out, nodeId, t);
  return pose;
}

Pose poseOf(const Scene& scene, std::string_view nodeId, SegmentKind kind, double t, double age) {
  Pose pose = poseOf(scene, nodeId, kind, t);
  const double period = scene.loop.duration;
  if (period > 0 && !scene.loop.tracks.empty()) apply(pose, scene.loop, nodeId, std::fmod(std::max(age, 0.0), period));
  return pose;
}

double marqueeCycle(const Node& node, double textWidth) { return std::max(textWidth, node.maxWidth) + kMarqueeGap; }

double marqueeShift(const Node& node, double textWidth, double age) {
  if (node.marquee <= 0 || node.maxWidth <= 0) return 0;
  const double shift = -std::fmod(std::max(age, 0.0) * node.marquee, marqueeCycle(node, textWidth));
  return shift == 0 ? 0.0 : shift;  // sem -0
}

std::string textOf(const Node& node, const FieldValues& fields) {
  if (!node.field.empty()) {
    const auto it = fields.find(node.field);
    if (it != fields.end()) return it->second;
  }
  return node.text;
}

}  // namespace smartcg
