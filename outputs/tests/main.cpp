#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include <smartcg/outputs/display_output.h>

int main(int argc, char** argv) {
  smartcg::enableDpiAwareness();
  doctest::Context context(argc, argv);
  return context.run();
}
