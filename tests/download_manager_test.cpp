#include "../source/DownloadManager.hpp"
#include "../source/GameLibrary.hpp"
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
  assert(GameLibrary::systemFromName("GameCuve") == SystemType::GameCube);
  assert(GameLibrary::systemFromName("DreamCast") == SystemType::Dreamcast);
  assert(GameLibrary::systemFromName("SegaGenesis") == SystemType::SegaGenesis);
  assert(GameLibrary::systemFromName("n64") == SystemType::N64);
  assert(GameLibrary::systemFromName("GBC") == SystemType::GameBoyColor);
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
      "  z.writestr('Test 1.gba',b'wrong payload')\n"
      "for n in ('async1.zip','async2.zip'):\n"
      " with zipfile.ZipFile(root/n,'w') as z:\n"
      "  z.writestr('Queued.gba',b'queued payload')\n\" " +
      root.string();
  assert(std::system(fixtures.c_str()) == 0);

  const int listener = socket(AF_INET, SOCK_STREAM, 0);
  assert(listener >= 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  assert(bind(listener, reinterpret_cast<sockaddr *>(&address),
              sizeof(address)) == 0);
  socklen_t addressSize = sizeof(address);
  assert(getsockname(listener, reinterpret_cast<sockaddr *>(&address),
                     &addressSize) == 0);
  assert(listen(listener, 2) == 0);
  constexpr int responseSize = 128 * 1024;
  std::thread server([&] {
    for (int request = 0; request < 2; ++request) {
      const int client = accept(listener, nullptr, nullptr);
      assert(client >= 0);
      std::string headers;
      char buffer[2048];
      while (headers.find("\r\n\r\n") == std::string::npos) {
        const auto count = recv(client, buffer, sizeof(buffer), 0);
        assert(count > 0);
        headers.append(buffer, static_cast<size_t>(count));
      }
      const std::string response =
          "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(responseSize) +
          "\r\nConnection: close\r\n\r\n";
      assert(send(client, response.data(), response.size(), MSG_NOSIGNAL) ==
             static_cast<ssize_t>(response.size()));
      if (headers.compare(0, 4, "GET ") == 0) {
        const std::string chunk(4096, 'x');
        for (int i = 0; i < responseSize / 4096; ++i) {
          assert(send(client, chunk.data(), chunk.size(), MSG_NOSIGNAL) ==
                 static_cast<ssize_t>(chunk.size()));
          std::this_thread::sleep_for(std::chrono::milliseconds(30));
        }
      }
      close(client);
    }
    close(listener);
  });
  fs::create_directories(root / "saves");
  const std::string firstUrl =
      "http://127.0.0.1:" + std::to_string(ntohs(address.sin_port)) +
      "/first.gba";
  {
    std::ofstream queue(root / "saves" / "queue.json");
    queue << "[{\"id\":1,\"name\":\"First\",\"url\":\"" << firstUrl
          << "\",\"system\":\"GBA\"}]";
  }
  auto &manager = DownloadManager::instance();
  manager.init((root / "saves" / "queue.json").string(),
               (root / "roms").string());
  std::mutex callbackMutex;
  std::condition_variable callbackChanged;
  bool firstComplete = false;
  bool releaseFirst = false;
  manager.startWorker([&](const DownloadManager::Result &result) {
    if (result.entry.url != firstUrl)
      return;
    std::unique_lock<std::mutex> lock(callbackMutex);
    firstComplete = true;
    callbackChanged.notify_one();
    callbackChanged.wait(lock, [&] { return releaseFirst; });
  });
  const auto progressDeadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(15);
  bool sawProgress = false;
  while (std::chrono::steady_clock::now() < progressDeadline) {
    const auto progress = manager.status();
    if (progress.active && progress.received > 0 &&
        progress.received < progress.total && progress.total == responseSize) {
      sawProgress = true;
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  assert(sawProgress);
  QueuedDownload second;
  second.name = "Second";
  second.system = "GBA";
  second.url = "file://" + (root / "async2.zip").string();
  QueuedDownload failed = second;
  failed.name = "Missing";
  failed.url = "file://" + (root / "missing.zip").string();
  manager.enqueue(second);
  manager.enqueue(second);
  manager.enqueue(failed);
  const auto status = manager.status();
  assert(status.active && status.name == "First" && status.waiting == 2);
  {
    std::unique_lock<std::mutex> lock(callbackMutex);
    assert(callbackChanged.wait_for(lock, std::chrono::seconds(15),
                                    [&] { return firstComplete; }));
  }
  {
    std::lock_guard<std::mutex> lock(callbackMutex);
    releaseFirst = true;
  }
  callbackChanged.notify_one();

  auto waitResults = [&](size_t expected) {
    std::vector<DownloadManager::Result> results;
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (results.size() < expected &&
           std::chrono::steady_clock::now() < deadline) {
      auto ready = manager.takeResults();
      results.insert(results.end(), ready.begin(), ready.end());
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    assert(results.size() == expected);
    return results;
  };
  const auto results = waitResults(3);
  assert(results[0].entry.url == firstUrl && !results[0].path.empty());
  assert(results[1].entry.url == second.url && !results[1].path.empty());
  assert(results[2].entry.url == failed.url && results[2].path.empty() &&
         !results[2].error.empty());
  assert(manager.status().waiting == 0);
  fs::copy_file(root / "async1.zip", root / "missing.zip");
  manager.enqueue(failed);
  const auto retry = waitResults(1);
  assert(retry[0].entry.url == failed.url && !retry[0].path.empty());
  server.join();

  std::ofstream(root / "empty.gba").close();
  QueuedDownload empty;
  empty.name = "Empty";
  empty.system = "GBA";
  empty.url = "file://" + (root / "empty.gba").string();
  std::string emptyError;
  assert(manager.downloadBlocking(empty, nullptr, &emptyError).empty());
  assert(!emptyError.empty() && !manager.isDownloaded(empty.url));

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

  // Favorites are never evicted; when only favorites stand in the way the
  // download is cancelled without deleting anything.
  {
    const std::string favoritePath = manager.localPath(firstUrl);
    assert(!favoritePath.empty());
    assert(manager.isManagedDownload(favoritePath) &&
           manager.isManagedDownload("", firstUrl));
    assert(!manager.isManagedDownload((root / "not_managed.gba").string()));
    assert(manager.setFavorite(favoritePath, "", true));
    assert(manager.isFavorite("", firstUrl));
    assert(!manager.setFavorite((root / "not_managed.gba").string(), "", true));
    assert(!manager.setMaxStorageBytes(0));
    assert(manager.setMaxStorageBytes(responseSize / 2));
    QueuedDownload blocked;
    blocked.name = "Blocked";
    blocked.system = "GBA";
    blocked.sizeBytes = 1;
    blocked.url = "file://" + (root / "async1.zip").string();
    std::string error;
    assert(manager.downloadBlocking(blocked, nullptr, &error).empty());
    assert(error.rfind(DownloadManager::kStorageLimitError, 0) == 0);
    assert(manager.isDownloaded(firstUrl) &&
           manager.isDownloaded("file://" + (root / "0.zip").string()));
    std::ostringstream settings;
    settings << std::ifstream(root / "saves" / "download_settings.json")
                    .rdbuf();
    assert(settings.str().find(std::to_string(responseSize / 2)) !=
           std::string::npos);

    // Raising the limit lets non-favorites be evicted; the favorite stays.
    assert(manager.setMaxStorageBytes(responseSize + 64));
    error.clear();
    assert(!manager.downloadBlocking(blocked, nullptr, &error).empty());
    assert(manager.isDownloaded(firstUrl));
    assert(!manager.isDownloaded("file://" + (root / "0.zip").string()));
    assert(!manager.isManagedDownload(
        "", "file://" + (root / "0.zip").string()));
    assert(manager.setFavorite("", firstUrl, false));
    assert(!manager.isFavorite(favoritePath));
  }
  manager.flush();
  fs::remove_all(root);
  std::cout << "Download manager ZIP extraction tests passed\n";
}
