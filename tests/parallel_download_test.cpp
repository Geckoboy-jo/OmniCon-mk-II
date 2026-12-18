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
            response += "Content-Range: bytes " + std::to_string(first) + "-" +
                        std::to_string(last) + "/" +
                        std::to_string(payload.size() + (invalidRange ? 1 : 0)) +
                        "\r\n";
          response += "Connection: close\r\n\r\n";
          assert(send(client, response.data(), response.size(), MSG_NOSIGNAL) ==
                 static_cast<ssize_t>(response.size()));
          if (!head) {
            size_t sent = first;
            while (sent <= last) {
              const auto amount =
                  std::min<size_t>(65536, last - sent + 1);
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
    const auto path = manager.downloadBlocking(
        entry, [&](long long, long long total) {
          if (total == -2)
            assembling = true;
        }, &error);
    server.join();
    assert(!path.empty() && error.empty());
    assert(rangeRequests == 4);
    assert(fullRequests == (invalidRange ? 1 : 0));
    assert(assembling == !invalidRange);
    std::ifstream file(path, std::ios::binary);
    const std::string actual((std::istreambuf_iterator<char>(file)),
                             std::istreambuf_iterator<char>());
    assert(actual == payload);
    for (const auto &item : fs::directory_iterator(root / "roms"))
      assert(item.path().filename().string().rfind("_omnicon_", 0) != 0);
  }
  fs::remove_all(root);
}
