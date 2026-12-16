#include <cassert>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <string>

int main(int argc, char **argv) {
  assert(argc == 3);
  const auto libraryPath = std::filesystem::absolute(argv[1]);
  void *library = dlopen(libraryPath.c_str(), RTLD_NOW | RTLD_LOCAL);
  assert(library);
  using HashFile = int (*)(char *, unsigned, const char *);
  auto hashFile = reinterpret_cast<HashFile>(
      dlsym(library, "rc_hash_generate_from_file"));
  assert(hashFile);
  const auto rom = std::filesystem::path(argv[2]) / "test.bin";
  std::ofstream(rom, std::ios::binary) << "abc";
  char hash[33] = {};
  assert(hashFile(hash, 1, rom.c_str()));
  assert(std::string(hash) == "900150983cd24fb0d6963f7d28e17f72");
  dlclose(library);
}
