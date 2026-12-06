#include <smartcg/core/pose.h>

#include <algorithm>

namespace smartcg {

Pose poseOf(const Scene& scene, std::string_view nodeId, SegmentKind kind, double t) {
  Pose pose;
  if (kind == SegmentKind::Hold) return pose;
  const Segment& segment = kind == SegmentKind::In ? scene.in : scene.out;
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
  return pose;
}

std::string textOf(const Node& node, const FieldValues& fields) {
  if (!node.field.empty()) {
    const auto it = fields.find(node.field);
    if (it != fields.end()) return it->second;
  }
  return node.text;
}

}  // namespace smartcg
