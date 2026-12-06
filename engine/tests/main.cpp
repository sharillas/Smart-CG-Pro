#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include <smartcg/outputs/display_output.h>

#include <QCoreApplication>

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  smartcg::enableDpiAwareness();
  doctest::Context context(argc, argv);
  return context.run();
}
