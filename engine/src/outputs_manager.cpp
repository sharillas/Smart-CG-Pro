#include "outputs_manager.h"

#include <algorithm>
#include <utility>

#include "log.h"

namespace smartcg {
namespace {

using Spec = EngineConfig::OutputSpec;

// A mesma placa? Pelo identificador persistente quando os dois o têm (o número muda se o controlador as reordenar).
bool sameCard(const SdiSpec& a, const SdiSpec& b) {
  if (a.persistentId != 0 && b.persistentId != 0) return a.persistentId == b.persistentId;
  return a.device == b.device;
}

// O mesmo pedido? Se for, a saída que já está aberta serve tal como está.
bool sameRequest(const Spec& a, const Spec& b) {
  if (a.null != b.null || a.sdi != b.sdi) return false;
  if (a.null) return a.nullFps == b.nullFps;
  if (a.sdi)
    return sameCard(a.sdiSpec, b.sdiSpec) && a.sdiSpec.format == b.sdiSpec.format && a.sdiSpec.keyer == b.sdiSpec.keyer &&
           a.sdiSpec.straight == b.sdiSpec.straight && a.sdiSpec.queue == b.sdiSpec.queue && a.sdiSpec.color == b.sdiSpec.color;
  return a.display == b.display && a.content == b.content && a.color == b.color;
}

}  // namespace

OutputsManager::OutputsManager(GpuDevice& gpu, FrameLoop& loop, SdiBackend sdi) : gpu_(gpu), loop_(loop), sdi_(std::move(sdi)) {}

std::unique_ptr<IOutput> OutputsManager::open(const Spec& spec, std::string& problem) {
  BuiltOutputs built = buildOutputs(gpu_, {spec}, sdi_);
  if (built.outputs.empty()) {
    problem = built.problems.empty() ? "não consegui abrir a saída" : built.problems.front();
    return nullptr;
  }
  return std::move(built.outputs.front());
}

std::vector<std::string> OutputsManager::startWith(const std::vector<Spec>& specs) {
  std::vector<std::string> problems;
  std::vector<std::unique_ptr<IOutput>> outputs;
  live_.clear();
  for (const Spec& spec : specs) {
    std::string problem;
    std::unique_ptr<IOutput> output = open(spec, problem);
    if (!output) {
      problems.push_back(problem);
      continue;
    }
    live_.push_back({spec, output.get()});
    outputs.push_back(std::move(output));
  }
  loop_.setOutputs(std::move(outputs));
  loop_.setOutputProblems(problems);
  applied_ = specs;
  return problems;
}

OutputsManager::Result OutputsManager::apply(const std::vector<Spec>& specs) {
  // 1. O que já está aberto com o mesmo pedido (e de boa saúde) fica; o resto é para abrir.
  std::vector<Live> kept;
  std::vector<Spec> toOpen;
  std::vector<char> used(live_.size(), 0);
  for (const Spec& spec : specs) {
    std::size_t match = live_.size();
    for (std::size_t i = 0; i < live_.size() && match == live_.size(); i++)
      if (!used[i] && sameRequest(live_[i].spec, spec) && !live_[i].output->lost()) match = i;
    if (match < live_.size()) {
      used[match] = 1;
      kept.push_back({spec, live_[match].output});
    } else {
      toOpen.push_back(spec);
    }
  }

  // 2. Uma placa SDI só pode estar aberta numa saída de cada vez: as que vão ser reabertas com outro pedido
  //    (ou que se perderam) fecham-se primeiro. Só essas: as outras saídas continuam a receber frames.
  std::vector<Live> closedFirst;
  for (std::size_t i = 0; i < live_.size(); i++) {
    if (used[i] || !live_[i].spec.sdi) continue;
    const bool reopened = std::any_of(toOpen.begin(), toOpen.end(), [&](const Spec& wanted) { return wanted.sdi && sameCard(wanted.sdiSpec, live_[i].spec.sdiSpec); });
    if (reopened) closedFirst.push_back(live_[i]);
  }
  if (!closedFirst.empty()) {
    // Os predicados levam a sua própria lista: correm no fio de render e não podem depender do que vive aqui.
    std::vector<const IOutput*> closing;
    for (const Live& entry : closedFirst) closing.push_back(entry.output);
    loop_.setOutputs({}, [closing](const IOutput& output) { return std::find(closing.begin(), closing.end(), &output) == closing.end(); });
    std::erase_if(live_, [&](const Live& entry) { return std::find(closing.begin(), closing.end(), entry.output) != closing.end(); });
  }

  // 3. Abrir o que falta. Se alguma não abrir, desfaz-se: o que se abriu fecha, e o que se fechou volta.
  std::vector<std::unique_ptr<IOutput>> opened;
  std::vector<Live> openedLive;
  std::string failure;
  for (const Spec& spec : toOpen) {
    std::unique_ptr<IOutput> output = open(spec, failure);
    if (!output) break;
    openedLive.push_back({spec, output.get()});
    opened.push_back(std::move(output));
  }
  if (opened.size() != toOpen.size()) {
    opened.clear();
    if (!closedFirst.empty()) {
      std::vector<std::unique_ptr<IOutput>> restored;
      for (const Live& previous : closedFirst) {
        std::string problem;
        std::unique_ptr<IOutput> output = open(previous.spec, problem);
        if (!output) {
          logLine("ao repor a saída anterior: " + problem);
          continue;
        }
        live_.push_back({previous.spec, output.get()});
        restored.push_back(std::move(output));
      }
      loop_.setOutputs(std::move(restored), [](const IOutput&) { return true; });
    }
    return {500, failure};
  }

  // 4. Trocar de uma vez: ficam as que não mudaram, entram as novas, fecham-se as que deixaram de ser pedidas.
  std::vector<const IOutput*> staying;
  for (const Live& entry : kept) staying.push_back(entry.output);
  loop_.setOutputs(std::move(opened), [staying](const IOutput& output) { return std::find(staying.begin(), staying.end(), &output) != staying.end(); });
  live_ = std::move(kept);
  live_.insert(live_.end(), openedLive.begin(), openedLive.end());
  applied_ = specs;
  loop_.setOutputProblems({});
  return {};
}

}  // namespace smartcg
