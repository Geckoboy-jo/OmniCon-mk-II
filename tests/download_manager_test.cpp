#include "../source/DownloadManager.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
  char temp[] = "/tmp/omnicon_download_test_XXXXXX";
  assert(mkdtemp(temp));
  const fs::path root(temp);
  const std::string fixtures =
      "python3 -c \"import sys,zipfile\n"
      "from pathlib import Path\n"
      "root=Path(sys.argv[1])\n"
      "names=['Plain.gba','nested/Test [!].gba',"
      "'Test [1].gba','Test *.gba','Test ?.gba']\n"
      "for i,n in enumerate(names):\n"
      " with zipfile.ZipFile(root/(str(i)+'.zip'),'w') as z:\n"
      "  z.writestr(n,b'expected payload')\n"
      "  z.writestr('Test 1.gba',b'wrong payload')\n\" " +
      root.string();
  assert(std::system(fixtures.c_str()) == 0);

  auto &manager = DownloadManager::instance();
  manager.init((root / "saves" / "queue.json").string(),
               (root / "roms").string());
  const std::vector<std::string> names = {
      "Plain.gba", "Test [!].gba", "Test [1].gba", "Test *.gba", "Test ?.gba"};
  for (std::size_t i = 0; i < names.size(); ++i) {
    QueuedDownload entry;
    entry.name = names[i];
    entry.system = "GBA";
    entry.url = "file://" + (root / (std::to_string(i) + ".zip")).string();
    std::string error;
    const std::string result = manager.downloadBlocking(entry, nullptr, &error);
    if (result.empty())
      std::cerr << "Failed to extract " << names[i] << ": " << error << "\n";
    assert(!result.empty());
    assert(fs::path(result).filename() == names[i]);
    std::ifstream input(result, std::ios::binary);
    const std::string payload((std::istreambuf_iterator<char>(input)),
                              std::istreambuf_iterator<char>());
    assert(payload == "expected payload");
    assert(manager.localPath(entry.url) == result);
  }
  manager.flush();
  fs::remove_all(root);
  std::cout << "Download manager ZIP extraction tests passed\n";
}
