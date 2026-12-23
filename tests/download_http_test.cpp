#include "DownloadManager.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root = fs::absolute(argv[1]);
  fs::create_directories(root / "saves");
  fs::create_directories(root / "bin");
  const char *path = std::getenv("PATH");
  assert(path);
  const std::string originalPath = path;
  const fs::path calls = root / "curl.log";
  {
    std::ofstream script(root / "bin/curl");
    script << R"(#!/bin/sh
printf '%s\n' "$*" >> "$OMNICON_TEST_CURL_LOG"
out=
url=
while [ "$#" -gt 0 ]; do
  case "$1" in
    --head) exit 0 ;;
    -o) shift; out=$1 ;;
    https://*) url=$1 ;;
  esac
  shift
done
case "$url" in
  https://archive.org/metadata/*)
    printf '{"files":[{"name":"nested/Fixture.gba"}]}'; exit 0 ;;
  https://archive.org/download/example/nested/*)
    if [ "$OMNICON_TEST_HTTP_FAILURE" = fallback403 ]; then
      printf '\nOMNICON_HTTP_STATUS:403\n'; exit 22
    fi
    printf payload > "$out"; printf '\nOMNICON_HTTP_STATUS:200\n'; exit 0 ;;
esac
case "$OMNICON_TEST_HTTP_FAILURE" in
  silent) exit 7 ;;
  timeout)
    printf 'curl: (28) Connection timeout after 30000 ms\ncurl: (28) Connection timeout after 30000 ms\n' >&2
    printf '\nOMNICON_HTTP_STATUS:000\n'; exit 28 ;;
  fallback403) status=404 ;;
  *) status=$OMNICON_TEST_HTTP_FAILURE ;;
esac
printf 'curl: (22) HTTP %s\n' "$status" >&2
printf '\nOMNICON_HTTP_STATUS:%s\n' "$status"
exit 22
)";
  }
  assert(chmod((root / "bin/curl").c_str(), 0700) == 0);
  assert(setenv("PATH", ((root / "bin").string() + ":" + originalPath).c_str(),
                1) == 0);
  assert(setenv("OMNICON_TEST_CURL_LOG", calls.c_str(), 1) == 0);
  auto &manager = DownloadManager::instance();
  manager.init((root / "saves/queue.json").string(), (root / "roms").string());
  QueuedDownload entry;
  entry.name = "HTTP fixture";
  entry.system = "GBA";
  entry.url = "https://archive.org/download/example/Fixture.gba";
  for (const char *failure :
       {"401", "403", "timeout", "silent", "fallback403", "404"}) {
    assert(setenv("OMNICON_TEST_HTTP_FAILURE", failure, 1) == 0);
    std::ofstream(calls, std::ios::trunc).close();
    std::string error, resolved;
    const auto result =
        manager.downloadBlocking(entry, nullptr, &error, &resolved);
    const bool recovered = std::string(failure) == "404";
    assert(result.empty() == !recovered);
    if (recovered) {
      assert(resolved ==
             "https://archive.org/download/example/nested/Fixture.gba");
      assert(fs::is_regular_file(result));
      manager.dequeue(entry.url);
    } else {
      assert(resolved.empty() && !manager.isDownloaded(entry.url));
      const bool timeout = std::string(failure) == "timeout";
      const bool silent = std::string(failure) == "silent";
      assert(error.find(timeout  ? "timed out"
                        : silent ? "curl exit 7"
                                 : "Access denied") != std::string::npos);
      if (timeout) {
        const auto first = error.find("curl: (28)");
        assert(first != std::string::npos);
        assert(error.find("curl: (28)", first + 1) == std::string::npos);
      }
      assert(error.find("OMNICON_HTTP_STATUS") == std::string::npos);
    }
    std::ifstream log(calls);
    const std::string commands((std::istreambuf_iterator<char>(log)), {});
    assert((commands.find("/metadata/") != std::string::npos) ==
           (recovered || std::string(failure) == "fallback403"));
  }
  assert(setenv("PATH", originalPath.c_str(), 1) == 0);
  assert(unsetenv("OMNICON_TEST_HTTP_FAILURE") == 0);
  assert(unsetenv("OMNICON_TEST_CURL_LOG") == 0);

  // HEAD can succeed even when the real GET is denied.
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
          std::string("HTTP/1.1 ") +
          (headers.compare(0, 5, "HEAD ") == 0 ? "200 OK" : "403 Forbidden") +
          "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
      assert(send(client, response.data(), response.size(), MSG_NOSIGNAL) ==
             static_cast<ssize_t>(response.size()));
      close(client);
    }
    close(listener);
  });
  entry.url = "http://127.0.0.1:" + std::to_string(ntohs(address.sin_port)) +
              "/denied.gba";
  std::string error;
  assert(manager.downloadBlocking(entry, nullptr, &error).empty());
  server.join();
  assert(error.find("Access denied (HTTP 403)") != std::string::npos);
  assert(error.find("OMNICON_HTTP_STATUS") == std::string::npos);
  assert(!manager.isDownloaded(entry.url));
  manager.flush();
  std::cout << "Download HTTP failure tests passed.\n";
}
