#pragma once

#include <smartcg/outputs/output.h>

#include <atomic>
#include <chrono>

namespace smartcg {

// Saída sem imagem: só marca o ritmo, com o relógio do sistema. Serve de relógio quando não há
// nenhuma saída real, e para os testes.
class NullOutput : public IOutput {
 public:
  explicit NullOutput(FrameRate rate);
  ~NullOutput() override;

  std::string name() const override;
  OutputContent content() const override { return OutputContent::Fill; }
  FrameRate rate() const override { return rate_; }
  OutputKind kind() const override { return OutputKind::Clock; }
  bool start() override;
  void stop() override;
  bool present(ID3D11ShaderResourceView* composite, bool waitForClock) override;
  bool lost() const override { return lost_; }
  OutputStats stats() const override { return {delivered_, dropped_, 0, Reference::NotApplicable}; }

  void failNextPresent() { failNext_ = true; }  // para testes: a próxima apresentação perde a saída

 private:
  FrameRate rate_;
  std::chrono::steady_clock::duration frame_;
  std::chrono::steady_clock::time_point deadline_{};
  bool started_ = false;
  std::atomic<bool> lost_{false}, failNext_{false};
  std::atomic<std::uint64_t> delivered_{0}, dropped_{0};
};

}  // namespace smartcg
