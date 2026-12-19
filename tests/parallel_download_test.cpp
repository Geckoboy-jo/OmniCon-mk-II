#include "../source/DownloadManager.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;

int main() {
  char temp[] = "/tmp/omnicon_parallel_test_XXXXXX";
  assert(mkdtemp(temp));
  const fs::path root(temp);
  fs::create_directories(root / "saves");
  fs::create_directories(root / "roms");
  auto &manager = DownloadManager::instance();
  manager.init((root / "saves" / "queue.json").string(),
               (root / "roms").string());
  const size_t size = 8 * 1024 * 1024 + 13;
  std::string payload(size, '\0');
  for (size_t i = 0; i < payload.size(); ++i)
    payload[i] = static_cast<char>((i * 31 + i / 137) % 251);

  for (bool invalidRange : {false, true}) {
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
    assert(listen(listener, 8) == 0);
    std::mutex mutex;
    std::condition_variable changed;
    int rangeRequests = 0;
    int fullRequests = 0;
    std::thread server([&] {
      std::vector<std::thread> clients;
      const int count = invalidRange ? 6 : 5;
      for (int i = 0; i < count; ++i) {
        pollfd ready{listener, POLLIN, 0};
        assert(poll(&ready, 1, 30000) == 1);
        const int client = accept(listener, nullptr, nullptr);
        assert(client >= 0);
        clients.emplace_back([&, client] {
          std::string request;
          char buffer[2048];
          while (request.find("\r\n\r\n") == std::string::npos) {
            const auto received = recv(client, buffer, sizeof(buffer), 0);
            assert(received > 0);
            request.append(buffer, static_cast<size_t>(received));
          }
          const bool head = request.rfind("HEAD ", 0) == 0;
          const auto range = request.find("Range: bytes=");
          size_t first = 0;
          size_t last = payload.size() - 1;
          if (range != std::string::npos) {
            assert(request.find("If-Match: \"test-version\"") !=
                   std::string::npos);
            const auto start = range + std::string("Range: bytes=").size();
            const auto dash = request.find('-', start);
            first = std::stoull(request.substr(start, dash - start));
            last = std::stoull(request.substr(dash + 1));
            assert(first <= last && last < payload.size());
            std::unique_lock<std::mutex> lock(mutex);
            ++rangeRequests;
            changed.notify_all();
            assert(changed.wait_for(lock, std::chrono::seconds(10),
                                    [&] { return rangeRequests == 4; }));
          } else if (!head) {
            std::lock_guard<std::mutex> lock(mutex);
            ++fullRequests;
          }
          const size_t length = last - first + 1;
          std::string response =
              std::string("HTTP/1.1 ") +
              (range == std::string::npos ? "200 OK" : "206 Partial Content") +
              "\r\nContent-Length: " + std::to_string(length) +
              "\r\nAccept-Ranges: bytes\r\nETag: \"test-version\"\r\n";
          if (range != std::string::npos)
            response +=
                "Content-Range: bytes " + std::to_string(first) + "-" +
                std::to_string(last) + "/" +
                std::to_string(payload.size() + (invalidRange ? 1 : 0)) +
                "\r\n";
          response += "Connection: close\r\n\r\n";
          assert(send(client, response.data(), response.size(), MSG_NOSIGNAL) ==
                 static_cast<ssize_t>(response.size()));
          if (!head) {
            size_t sent = first;
            while (sent <= last) {
              const auto amount = std::min<size_t>(65536, last - sent + 1);
              const auto written =
                  send(client, payload.data() + sent, amount, MSG_NOSIGNAL);
              assert(written > 0);
              sent += static_cast<size_t>(written);
            }
          }
          close(client);
        });
      }
      for (auto &client : clients)
        client.join();
      close(listener);
    });

    QueuedDownload entry;
    entry.name = "Parallel";
    entry.system = "GBA";
    entry.sizeBytes = static_cast<long long>(payload.size());
    entry.url = "http://127.0.0.1:" + std::to_string(ntohs(address.sin_port)) +
                (invalidRange ? "/fallback.gba" : "/parallel.gba");
    std::string error;
    bool assembling = false;
    bool sawNamedRanges = false;
    const auto path = manager.downloadBlocking(
        entry,
        [&](long long, long long total) {
          if (total == -2)
            assembling = true;
          std::string downloadLabel;
          std::string rangeName;
          for (const auto &item : fs::directory_iterator(root / "roms")) {
            const std::string name = item.path().filename().string();
            const std::string prefix = "_omnicon_download_";
            if (name.rfind(prefix, 0) == 0)
              downloadLabel = item.path().stem().string().substr(prefix.size());
            if (name.rfind("_omnicon_ranges_", 0) == 0)
              rangeName = name;
          }
          if (downloadLabel.rfind("Parallel_", 0) == 0 &&
              rangeName.rfind("_omnicon_ranges_" + downloadLabel + "_", 0) == 0)
            sawNamedRanges = true;
        },
        &error);
    server.join();
    assert(!path.empty() && error.empty());
    assert(rangeRequests == 4);
    assert(fullRequests == (invalidRange ? 1 : 0));
    assert(assembling == !invalidRange);
    assert(sawNamedRanges);
    std::ifstream file(path, std::ios::binary);
    const std::string actual((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
    assert(actual == payload);
    for (const auto &item : fs::directory_iterator(root / "roms"))
      assert(item.path().filename().string().rfind("_omnicon_", 0) != 0);
    manager.dequeue(entry.url);
    assert(!fs::exists(path));
  }

  const std::string makeArchive =
      "python3 -c \"import sys,zipfile; "
      "z=zipfile.ZipFile(sys.argv[1],'w'); "
      "z.writestr('game/base/exefs/main',b'x'*128); "
      "z.writestr('game/base/romfs/data',b'y'*128); z.close()\" " +
      (root / "bundle.zip").string();
  assert(std::system(makeArchive.c_str()) == 0);
  QueuedDownload game;
  game.name = "Managed folder";
  game.system = "Nintendo Switch 2";
  game.url = "file://" + (root / "bundle.zip").string();
  game.sizeBytes = 1;
  std::string error;
  assert(manager.setMaxStorageBytes(300));
  const fs::path gamePath = manager.downloadBlocking(game, nullptr, &error);
  assert(!gamePath.empty() && error.empty());
  const fs::path gameRoot =
      gamePath.parent_path().parent_path().parent_path().parent_path();
  assert(fs::exists(gameRoot / ".omnicon-switch2"));
  for (const auto &item : fs::directory_iterator(root / "roms"))
    assert(item.path().filename().string().rfind("_omnicon_download_", 0) != 0);
  const auto storage = manager.storageInfo();
  assert(storage.usedBytes >= 256);
  assert(manager.setFavorite(gamePath.string(), game.url, true));
  assert(manager.storageInfo().favoriteBytes >= 256);
  assert(manager.setMaxStorageBytes(storage.usedBytes));
  std::ofstream(root / "new.gba") << "x";
  QueuedDownload next;
  next.name = "Next";
  next.system = "GBA";
  next.url = "file://" + (root / "new.gba").string();
  next.sizeBytes = 1;
  assert(manager.downloadBlocking(next, nullptr, &error).empty());
  assert(error.rfind(DownloadManager::kStorageLimitError, 0) == 0);
  assert(fs::exists(gameRoot));
  assert(manager.setFavorite(gamePath.string(), game.url, false));
  error.clear();
  assert(!manager.downloadBlocking(next, nullptr, &error).empty());
  assert(error.empty() && !fs::exists(gameRoot));
  assert(!manager.isDownloaded(game.url));
  fs::remove_all(root);
}
