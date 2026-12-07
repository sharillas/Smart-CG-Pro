#include <doctest/doctest.h>
#include <smartcg/core/version.h>
#include <string>

TEST_CASE("a versão do produto é a 0.5.0") { CHECK(std::string(SMARTCG_VERSION) == "0.5.0"); }
