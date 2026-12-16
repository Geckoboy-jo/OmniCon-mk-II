#include "RetroArchConfig.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>

namespace fs = std::filesystem;

std::string read(const fs::path &path) {
  std::ifstream input(path);
  return std::string(std::istreambuf_iterator<char>(input), {});
}

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root(argv[1]);
  const fs::path shared = root / "shared.cfg";
  const fs::path local = root / "retroarch.cfg";
  const std::string original = "cheevos_enable = \"true\"\n"
                               "cheevos_username = \"\"\n"
                               "cheevos_token = \"\"\n"
                               "cheevos_username = \"\"\n";
  std::ofstream(shared) << original;
  std::string error;
  assert(syncRetroArchFrontendConfig(shared, local, error));
  assert(read(local) == original);

  std::ofstream(local) << "# cheevos_token = \"ignored\"\n"
                          "cheevos_username = \"player\"\n"
                          "cheevos_token = \"old\"\n"
                          "cheevos_token = \"new\"\n"
                          "cheevos_password = \"secret\"\n"
                          "cheevos_enable = \"false\"\n";
  assert(syncRetroArchFrontendConfig(shared, local, error));
  const auto result = read(local);
  assert(result.find("cheevos_enable = \"true\"") != std::string::npos);
  assert(result.find("cheevos_username = \"player\"") != std::string::npos);
  assert(result.find("cheevos_token = \"new\"") != std::string::npos);
  assert(result.find("cheevos_password = \"secret\"") != std::string::npos);
  assert(result.find("cheevos_token = \"old\"") == std::string::npos);
  assert(result.find("cheevos_username = \"\"") == std::string::npos);
  assert(read(shared) == original);
  struct stat info{};
  assert(stat(local.c_str(), &info) == 0);
  assert((info.st_mode & 077) == 0);

  assert(!syncRetroArchFrontendConfig(root / "missing", local, error));
  assert(!error.empty());
  assert(read(local) == result);
  assert(!syncRetroArchFrontendConfig(shared, root / "missing" / "cfg", error));
  assert(!error.empty());
  return 0;
}
