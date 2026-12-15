#include <smartcg/core/layers.h>

#include <stdexcept>
#include <string>

namespace smartcg {

LayerStack::LayerStack(int count) {
  if (count < 1) throw std::invalid_argument("o número de camadas tem de ser pelo menos 1");
  slots_.resize(static_cast<std::size_t>(count));
  for (int i = 0; i < count; i++) slots_[static_cast<std::size_t>(i)].layer = i + 1;
}

LayerSlot& LayerStack::slot(int layer) {
  if (layer < 1 || layer > count()) throw std::out_of_range("camada " + std::to_string(layer) + " fora de 1.." + std::to_string(count()));
  return slots_[static_cast<std::size_t>(layer - 1)];
}

void LayerStack::empty(LayerSlot& s) {
  s.state = LayerState::Empty;
  s.scene.reset();
  s.fields.clear();
  s.resources.reset();
  s.t = 0;
  s.age = 0;
}

void LayerStack::put(int layer, std::shared_ptr<const Scene> scene, FieldValues fields, Resources resources, LayerState state) {
  LayerSlot& s = slot(layer);
  if (!scene) throw std::invalid_argument("falta a cena");
  s.scene = std::move(scene);
  s.fields = std::move(fields);
  s.resources = std::move(resources);
  s.state = state;
  s.t = 0;
  s.age = 0;
  s.revision = nextRevision_++;
}

void LayerStack::take(int layer, std::shared_ptr<const Scene> scene, FieldValues fields, Resources resources) {
  put(layer, std::move(scene), std::move(fields), std::move(resources), LayerState::In);
}

void LayerStack::restore(int layer, std::shared_ptr<const Scene> scene, FieldValues fields, Resources resources) {
  put(layer, std::move(scene), std::move(fields), std::move(resources), LayerState::Hold);
}

void LayerStack::out(int layer) {
  LayerSlot& s = slot(layer);
  if (s.state == LayerState::In) {
    // A saída começa no ponto equivalente ao que a entrada já tinha feito.
    const double inDuration = s.scene->in.duration;
    const double progress = inDuration > 0 ? s.t / inDuration : 1.0;
    s.state = LayerState::Out;
    s.t = (1.0 - progress) * s.scene->out.duration;
  } else if (s.state == LayerState::Hold) {
    s.state = LayerState::Out;
    s.t = 0;
  }
}

void LayerStack::update(int layer, FieldValues fields, Resources resources) {
  LayerSlot& s = slot(layer);
  if (s.state != LayerState::In && s.state != LayerState::Hold) return;
  if (fields.empty()) return;
  // Os campos que não vêm no pedido ficam como estavam.
  for (auto& [id, value] : fields) s.fields.insert_or_assign(id, std::move(value));
  if (resources) s.resources = std::move(resources);
  s.revision = nextRevision_++;
}

void LayerStack::clear(int layer) { empty(slot(layer)); }

void LayerStack::clearAll() {
  for (LayerSlot& s : slots_) empty(s);
}

void LayerStack::advance(double dt) {
  for (LayerSlot& s : slots_) {
    switch (s.state) {
      case LayerState::Empty:
        break;
      case LayerState::In:
        s.age += dt;
        s.t += dt;
        if (s.t >= s.scene->in.duration) {
          s.state = LayerState::Hold;
          s.t = 0;
        }
        break;
      case LayerState::Hold:
        s.age += dt;
        s.t += dt;
        break;
      case LayerState::Out:
        s.age += dt;
        s.t += dt;
        if (s.t >= s.scene->out.duration) empty(s);
        break;
    }
  }
}

}  // namespace smartcg
