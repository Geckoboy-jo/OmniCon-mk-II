#include "../source/DiscImage.hpp"
#include "../source/DownloadManager.hpp"
#include "../source/GameLibrary.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
  char temp[] = "/tmp/omnicon_disc_test_XXXXXX";
  assert(mkdtemp(temp));
  const fs::path root(temp);
  fs::create_directories(root / "source" / "tracks");
  fs::create_directories(root / "saves");
  fs::create_directories(root / "roms" / "ps1");
  const std::string cue =
      "FILE \"tracks/Track [1] +.bin\" BINARY\n  TRACK 01 MODE2/2352\n"
      "FILE \"Track 02.bin\" BINARY\n  TRACK 02 AUDIO\n";
  std::ofstream(root / "source" / "game.cue") << cue;
  std::ofstream(root / "source" / "tracks" / "Track [1] +.bin") << "first";
  std::ofstream(root / "source" / "Track 02.bin") << "second";
  std::ofstream(root / "source" / "missing.cue")
      << "FILE \"missing.bin\" BINARY\n";
  std::ofstream(root / "source" / "unsafe.cue")
      << "FILE \"../escape.bin\" BINARY\n";
  std::ofstream(root / "source" / "backslash.cue")
      << "FILE \"tracks\\Track.bin\" BINARY\n";
  std::ofstream(root / "source" / "empty.cue") << "FILE \"empty.bin\" BINARY\n";
  std::ofstream(root / "source" / "empty.bin");
  const fs::path oldCue = root / "roms" / "ps1" / "old.cue";
  std::ofstream(oldCue) << "FILE \"absent.bin\" BINARY\n";
  std::ofstream(root / "saves" / "downloaded.json")
      << "{\"old-url\":\"" << oldCue.string() << "\"}";

  const std::string script =
      "python3 -c \"import sys,zipfile; from pathlib import Path; "
      "p=Path(sys.argv[1]); "
      "z=zipfile.ZipFile(p/'disc.zip','w'); "
      "z.write(p/'source/tracks/Track [1] +.bin','folder/tracks/Track [1] "
      "+.bin'); "
      "z.write(p/'source/Track 02.bin','folder/Track 02.bin'); "
      "z.write(p/'source/game.cue','folder/game.cue'); z.close(); "
      "z=zipfile.ZipFile(p/'missing.zip','w'); "
      "z.writestr('game.cue','FILE no.bin BINARY\\n'); z.close(); "
      "z=zipfile.ZipFile(p/'trackonly.zip','w'); "
      "z.writestr('Game (Track 01).bin','data'); z.close(); "
      "z=zipfile.ZipFile(p/'single.zip','w'); "
      "z.writestr('single.bin','data'); z.close(); "
      "z=zipfile.ZipFile(p/'nested.zip','w'); "
      "z.writestr('info.html','info'); z.writestr('game.rar','data'); "
      "z.close()\" " +
      root.string();
  assert(std::system(script.c_str()) == 0);
  const bool have7z = std::system("7z i >/dev/null 2>&1") == 0;
  if (have7z) {
    const std::string command = "cd " + (root / "source").string() +
                                " && 7z a -t7z " + (root / "disc.7z").string() +
                                " game.cue tracks 'Track 02.bin' >/dev/null";
    assert(std::system(command.c_str()) == 0);
  }

  auto &manager = DownloadManager::instance();
  manager.init((root / "saves" / "queue.json").string(),
               (root / "roms").string());
  assert(!manager.isDownloaded("old-url"));
  assert(manager.localPath("old-url").empty());
  auto download = [&](const fs::path &path, bool success) {
    QueuedDownload entry;
    entry.name = path.stem().string();
    entry.system = "PlayStation";
    entry.url = "file://" + path.string();
    std::string error;
    const std::string result = manager.downloadBlocking(entry, nullptr, &error);
    if (success && result.empty())
      std::cerr << "Unexpected disc failure: " << error << "\n";
    assert(success ? !result.empty() : result.empty() && !error.empty());
    if (!success)
      assert(!manager.isDownloaded(entry.url));
    return result;
  };
  const std::string direct = download(root / "source" / "game.cue", true);
  const char *pathEnv = std::getenv("PATH");
  const std::string oldPath = pathEnv ? pathEnv : "";
  fs::create_directories(root / "bin");
  {
    std::ofstream wrapper(root / "bin" / "unzip");
    wrapper << "#!/bin/sh\n"
               "if [ \"$1\" = -p ]; then\n"
               "  case \"$3\" in\n"
               "    *'Track 02.bin') touch '"
            << (root / "track2-ready").string()
            << "' ;;\n"
               "    *'Track '*bin) touch '"
            << (root / "track1-ready").string()
            << "' ;;\n"
               "  esac\n"
               "  case \"$3\" in\n"
               "    *.bin) i=0; while [ ! -f '"
            << (root / "track1-ready").string()
            << "' ] || [ ! -f '"
            << (root / "track2-ready").string()
            << "' ]; do\n"
               "      [ \"$i\" -lt 100 ] || exit 1\n"
               "      sleep 0.05; i=$((i + 1))\n"
               "    done ;;\n"
               "  esac\n"
               "fi\n"
               "exec /usr/bin/unzip \"$@\"\n";
    assert(wrapper.good());
  }
  fs::permissions(root / "bin" / "unzip", fs::perms::owner_all);
  assert(setenv("PATH", ((root / "bin").string() + ":" + oldPath).c_str(),
                1) == 0);
  const std::string zipped = download(root / "disc.zip", true);
  assert(setenv("PATH", oldPath.c_str(), 1) == 0);
  assert(fs::exists(root / "track1-ready") && fs::exists(root / "track2-ready"));
  std::string seven;
  if (have7z)
    seven = download(root / "disc.7z", true);
  std::string error;
  assert(disc::completeCue(direct, error));
  assert(disc::completeCue(zipped, error));
  if (have7z)
    assert(disc::completeCue(seven, error));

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
  assert(listen(listener, 4) == 0);
  std::thread server([&] {
    for (int i = 0; i < 3; ++i) {
      const int client = accept(listener, nullptr, nullptr);
      assert(client >= 0);
      std::string request;
      char buffer[2048];
      while (request.find("\r\n\r\n") == std::string::npos) {
        const auto count = recv(client, buffer, sizeof(buffer), 0);
        assert(count > 0);
        request.append(buffer, static_cast<size_t>(count));
      }
      const bool track = i == 2;
      const std::string expected =
          track ? "/tracks/Track%20%5B1%5D%20%2B.bin?token=test"
                : "/online.cue?token=test";
      assert(request.find(expected) != std::string::npos);
      const std::string body =
          track ? "track" : "FILE \"tracks/Track [1] +.bin\" BINARY\n";
      const std::string response =
          "HTTP/1.1 200 OK\r\nContent-Length: " + std::to_string(body.size()) +
          "\r\nConnection: close\r\n\r\n" + (i == 0 ? "" : body);
      assert(send(client, response.data(), response.size(), MSG_NOSIGNAL) ==
             static_cast<ssize_t>(response.size()));
      close(client);
    }
    close(listener);
  });
  QueuedDownload online;
  online.name = "Online";
  online.system = "PlayStation";
  online.url = "http://127.0.0.1:" + std::to_string(ntohs(address.sin_port)) +
               "/online.cue?token=test";
  const std::string onlinePath =
      manager.downloadBlocking(online, nullptr, &error);
  assert(!onlinePath.empty() && disc::completeCue(onlinePath, error));
  server.join();

  download(root / "source" / "missing.cue", false);
  download(root / "source" / "unsafe.cue", false);
  download(root / "source" / "backslash.cue", false);
  download(root / "source" / "empty.cue", false);
  download(root / "missing.zip", false);
  download(root / "trackonly.zip", false);
  QueuedDownload nested;
  nested.name = "Nested PC archive";
  nested.system = "PC Games";
  nested.url = "file://" + (root / "nested.zip").string();
  std::string nestedError;
  assert(manager.downloadBlocking(nested, nullptr, &nestedError).empty());
  assert(nestedError.find("nested archive") != std::string::npos);
  for (const auto &entry : fs::directory_iterator(root / "roms"))
    assert(entry.path().filename().string().rfind("_omnicon_", 0) != 0);
  assert(fs::path(download(root / "single.zip", true)).filename() ==
         "single.bin");

  GameLibrary library;
  library.scan((root / "roms").string());
  size_t discCount = 0;
  for (const auto &game : library.games()) {
    assert(game.romPath != oldCue.string());
    if (game.romPath == direct || game.romPath == zipped ||
        (!seven.empty() && game.romPath == seven))
      ++discCount;
    assert(game.romPath.find("Track [1]") == std::string::npos);
  }
  assert(discCount == (have7z ? 3u : 2u));
  const fs::path directRoot = disc::managedRoot(root / "roms", direct);
  assert(!directRoot.empty());
  const fs::path unowned = root / "roms" / "ps1" / "_omnicon_disc_unowned";
  fs::create_directories(unowned);
  std::ofstream(unowned / disc::kMarker) << "another.cue\n";
  std::ofstream(unowned / "file.cue") << cue;
  assert(disc::managedRoot(root / "roms", unowned / "file.cue").empty());
  manager.dequeue("file://" + (root / "source" / "game.cue").string());
  assert(!fs::exists(directRoot));
  assert(fs::exists(root / "source" / "tracks" / "Track [1] +.bin"));
  fs::remove_all(root);
  std::cout << "Disc download and library tests passed\n";
}
