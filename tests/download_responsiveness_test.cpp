#include "../source/DownloadManager.hpp"

#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <dirent.h>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <future>
#include <mutex>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {
std::atomic<bool> pauseScan{false};
std::mutex scanMutex;
std::condition_variable scanChanged;
std::string watchedDirectory;
bool scanEntered = false;
bool releaseScan = false;
} // namespace

extern "C" DIR *fdopendir(int fd) {
  using Fdopendir = DIR *(*)(int);
  static const auto realFdopendir =
      reinterpret_cast<Fdopendir>(dlsym(RTLD_NEXT, "fdopendir"));
  assert(realFdopendir);
  if (pauseScan.load()) {
    char target[4096];
    const std::string link = "/proc/self/fd/" + std::to_string(fd);
    const auto length = readlink(link.c_str(), target, sizeof(target) - 1);
    if (length >= 0) {
      target[length] = '\0';
      if (watchedDirectory == target) {
        std::unique_lock<std::mutex> lock(scanMutex);
        scanEntered = true;
        scanChanged.notify_all();
        scanChanged.wait(lock, [] { return releaseScan; });
        pauseScan = false;
      }
    }
  }
  return realFdopendir(fd);
}

int main() {
  char temp[] = "/tmp/omnicon_download_responsive_XXXXXX";
  assert(mkdtemp(temp));
  const fs::path root(temp);
  fs::create_directories(root / "saves");
  fs::create_directories(root / "roms");
  std::ofstream(root / "game.gba") << "game";

  auto &manager = DownloadManager::instance();
  manager.init((root / "saves" / "queue.json").string(),
               (root / "roms").string());
  QueuedDownload entry;
  entry.name = "Game";
  entry.system = "GBA";
  entry.url = "file://" + (root / "game.gba").string();
  manager.enqueue(entry);
  watchedDirectory = (root / "roms").string();
  pauseScan = true;
  manager.startWorker();

  bool entered;
  {
    std::unique_lock<std::mutex> lock(scanMutex);
    entered = scanChanged.wait_for(lock, std::chrono::seconds(10),
                                   [] { return scanEntered; });
  }
  auto uiWork = std::async(std::launch::async, [&] {
    manager.isManagedDownload("", entry.url);
    manager.isFavorite("", entry.url);
    manager.enqueue(entry);
    return manager.status().active;
  });
  const bool responsive =
      uiWork.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
  {
    std::lock_guard<std::mutex> lock(scanMutex);
    releaseScan = true;
  }
  scanChanged.notify_all();
  const bool active = uiWork.get();
  assert(entered && responsive && active);

  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(20);
  std::vector<DownloadManager::Result> results;
  while (results.empty() && std::chrono::steady_clock::now() < deadline) {
    results = manager.takeResults();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  assert(results.size() == 1 && !results[0].path.empty());
  fs::remove_all(root);
}
