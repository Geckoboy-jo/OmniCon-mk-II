#include "../source/N64.cpp"

#include <cassert>
#include <map>

int main(int argc, char **argv) {
  assert(argc == 3);
  fs::current_path(argv[1]);
  const fs::path configDir = fs::absolute("config");
  fs::create_directories(configDir);
  if (std::string(argv[2]) == "existing") {
    std::ofstream config(configDir / "mupen64plus.cfg");
    config << "[Audio-SDL]\nVersion = 1.0\n"
              "PRIMARY_BUFFER_SIZE = 16384\n"
              "PRIMARY_BUFFER_TARGET = 32768\n"
              "SECONDARY_BUFFER_SIZE = 4096\n";
  }
  std::ofstream rom("test.z64", std::ios::binary);
  const unsigned char header[] = {0x80, 0x37, 0x12, 0x40};
  rom.write(reinterpret_cast<const char *>(header), sizeof(header));
  std::string rest(1024 * 1024 - sizeof(header), '\0');
  rom.write(rest.data(), rest.size());
  rom.close();
  assert(setenv("SDL_VIDEODRIVER", "dummy", 1) == 0);
  assert(setenv("SDL_AUDIODRIVER", "dummy", 1) == 0);
  assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) == 0);
  {
    Mupen64PlusBackend backend;
    assert(backend.init(configDir.string()));
    assert(backend.openRom("test.z64"));
    assert(backend.loadPlugins());
    std::ifstream config(configDir / "mupen64plus.cfg");
    assert(config);
    std::map<std::string, int> values;
    std::string line;
    bool audio = false;
    while (std::getline(config, line)) {
      if (!line.empty() && line[0] == '[')
        audio = line == "[Audio-SDL]";
      if (!audio)
        continue;
      for (const char *name : {"PRIMARY_BUFFER_SIZE", "PRIMARY_BUFFER_TARGET",
                               "SECONDARY_BUFFER_SIZE"}) {
        const std::string prefix = std::string(name) + " = ";
        if (line.rfind(prefix, 0) == 0)
          values[name] = std::stoi(line.substr(prefix.size()));
      }
    }
    assert(values.size() == 3);
    assert(values["SECONDARY_BUFFER_SIZE"] <= 1024);
    assert(values["PRIMARY_BUFFER_TARGET"] <= 2048);
    assert(values["PRIMARY_BUFFER_TARGET"] > values["SECONDARY_BUFFER_SIZE"]);
    assert(values["PRIMARY_BUFFER_SIZE"] > values["PRIMARY_BUFFER_TARGET"]);
  }
  SDL_Quit();
  std::cout << "N64 audio buffer configuration passed: " << argv[2] << "\n";
}
