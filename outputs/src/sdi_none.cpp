#include <smartcg/outputs/sdi.h>
#include <smartcg/outputs/sdi_input.h>

// Compilado quando não há SDK DeckLink: as saídas SDI ficam de fora e dizem porquê.

namespace smartcg {

SdiDevices listSdiDevices() { return {SdiAvailability::NotBuilt, {}}; }

std::unique_ptr<IOutput> openSdiOutput(GpuDevice&, const SdiSpec&, std::string& problem) {
  problem = "esta compilação não inclui suporte DeckLink";
  return nullptr;
}

SdiInputs listSdiInputs() { return {SdiAvailability::NotBuilt, {}}; }

std::unique_ptr<ISdiInput> openSdiInput(const SdiInputSpec&, std::string& problem) {
  problem = "esta compilação não inclui suporte DeckLink";
  return nullptr;
}

}  // namespace smartcg
