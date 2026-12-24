#include "../source/DownloadManager.hpp"
#include "../source/GameLibrary.hpp"
#include "../source/Xbox360Content.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <netinet/in.h>
#include <set>
#include <sstream>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
  assert(GameLibrary::systemFromName("GameCuve") == SystemType::GameCube);
  assert(GameLibrary::systemFromName("DreamCast") == SystemType::Dreamcast);
  assert(GameLibrary::systemFromName("SegaGenesis") == SystemType::SegaGenesis);
  assert(GameLibrary::systemFromName("n64") == SystemType::N64);
  assert(GameLibrary::systemFromName("GBC") == SystemType::GameBoyColor);
  GameEntry catalogEntry;
  catalogEntry.system = SystemType::Xbox360;
  for (const char *name :
       {"Example (World) (Addon)", "Example (DLC)", "Example (TITLE UPDATE)",
        "Example (Addon for XBLA)"}) {
    catalogEntry.displayName = name;
    assert(GameLibrary::isXbox360Addon(catalogEntry));
  }
  catalogEntry.displayName = "DLC Quest (World) (XBLA)";
  assert(!GameLibrary::isXbox360Addon(catalogEntry));
  catalogEntry.system = SystemType::Xbox;
  catalogEntry.displayName = "Example (DLC)";
  assert(!GameLibrary::isXbox360Addon(catalogEntry));
  catalogEntry.system = SystemType::Xbox360;
  catalogEntry.xbox360Addon =
      GameLibrary::isXbox360AddonName("Mr. Example (DLC)");
  catalogEntry.displayName = "Mr";
  assert(GameLibrary::isXbox360Addon(catalogEntry));
  GameLibrary catalog;
  GameEntry base;
  base.system = SystemType::Xbox360;
  base.displayName = "Example - Reach [RF]";
  GameEntry sequel = base;
  sequel.displayName = "Example Reach 2 [RF]";
  GameEntry addon = base;
  addon.displayName = "Example - Reach - Map Pack (World) (DLC)";
  addon.downloadUrl = "file:///addon.zip";
  GameEntry sequelAddon = addon;
  sequelAddon.displayName = "Example Reach 2 - Map Pack (World) (Addon)";
  sequelAddon.downloadUrl = "file:///sequel.zip";
  catalog.games() = {base, sequel, addon, sequelAddon};
  const auto addons = catalog.xbox360AddonsFor(catalog.games()[0]);
  assert(addons.size() == 1 && addons[0]->downloadUrl == addon.downloadUrl);
  char temp[] = "/tmp/omnicon_download_test_XXXXXX";
  assert(mkdtemp(temp));
  const fs::path root(temp);
  const fs::path iosRoot = root / "ios-library";
  fs::create_directories(iosRoot / "ios" / "Bundle.app");
  std::ofstream(iosRoot / "ios" / "Game.ipa") << "ipa";
  std::ofstream(iosRoot / "ios" / "not-a-game.txt") << "ignored";
  GameLibrary iosLibrary;
  iosLibrary.scan(iosRoot.string());
  const auto iosGames = iosLibrary.gamesForSystem(SystemType::IOS);
  assert(iosGames.size() == 2);
  assert(GameLibrary::systemFromExtension(".IPA") == SystemType::IOS);
  assert(GameLibrary::systemFromName("iOS") == SystemType::IOS);
  const fs::path brutalLegend = root / "Brutal Legend";
  fs::create_directories(brutalLegend);
  std::ofstream(brutalLegend / "Brutal Legend.dcd").put('\0');
  assert(GameLibrary::findXbox360Target(brutalLegend) ==
         (brutalLegend / "Brutal Legend.dcd").string());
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
      "  z.writestr('Queued.gba',b'queued payload')\n"
      "p=bytearray(0x600)\n"
      "p[:4]=b'LIVE'\n"
      "p[0x344:0x348]=(2).to_bytes(4,'big')\n"
      "p[0x360:0x364]=(0x12345678).to_bytes(4,'big')\n"
      "p[0x234:0x238]=(5).to_bytes(4,'big')\n"
      "p[0x238:0x23c]=(1).to_bytes(4,'big')\n"
      "with zipfile.ZipFile(root/'addon.zip','w') as z:\n"
      " z.writestr('nested/0123456789ABCDEF0123456789ABCDEF01234567',p)\n"
      "with zipfile.ZipFile(root/'ps4.zip','w') as z:\n"
      " z.writestr('CUSA12345/eboot.bin',b'boot')\n"
      " z.writestr('CUSA12345/sce_sys/param.sfo',b'metadata')\n"
      " z.writestr('CUSA12345/data.bin',b'game data')\n"
      "(root/'ps4dir').mkdir()\n"
      "(root/'ps4dir'/'eboot.bin').write_bytes(b'boot')\n"
      "with zipfile.ZipFile(root/'ps4-unsafe.zip','w') as z:\n"
      " z.writestr('../escaped',b'unsafe')\n"
      " z.writestr('eboot.bin',b'boot')\n"
      "with zipfile.ZipFile(root/'ps4-multiline.zip','w') as z:\n"
      " z.writestr('safe/\\nComment = a/../../../escaped',b'unsafe')\n"
      " z.writestr('eboot.bin',b'boot')\n"
      "with zipfile.ZipFile(root/'ps4-link.zip','w') as z:\n"
      " x=zipfile.ZipInfo('link'); x.create_system=3; "
      "x.external_attr=(0o120777 << 16)\n"
      " z.writestr(x,'../../outside'); z.writestr('eboot.bin',b'boot')\n"
      "with zipfile.ZipFile(root/'ps4-package.zip','w') as z:\n"
      " z.writestr('game.pkg',b'package')\n"
      "with zipfile.ZipFile(root/'ps4-multiple.zip','w') as z:\n"
      " z.writestr('one/eboot.bin',b'one'); "
      "z.writestr('two/eboot.bin',b'two')\n"
      "with zipfile.ZipFile(root/'switch2.zip','w') as z:\n"
      " z.writestr('game/romfs/shader.bin',b'shader')\n"
      " z.writestr('game/exefs/main.main',b'executable')\n"
      " z.writestr('game/romfs/data.bin',b'data')\n"
      "with zipfile.ZipFile(root/'switch2-package.zip','w') as z:\n"
      " z.writestr('game/game.nsp',b'package')\n"
      "with zipfile.ZipFile(root/'switch2-bundle.zip','w') as z:\n"
      " z.writestr('game/base/exefs/main',b'base')\n"
      " z.writestr('game/updates/1/exefs/main',b'update')\n"
      " z.writestr('game/dlc/1/addon.nsp',b'addon')\n"
      "with zipfile.ZipFile(root/'switch2-missing.zip','w') as z:\n"
      " z.writestr('game/romfs/shader.bin',b'shader')\n"
      "with zipfile.ZipFile(root/'switch2-multiple.zip','w') as z:\n"
      " z.writestr('one/main',b'one'); z.writestr('two/main',b'two')\n"
      "with zipfile.ZipFile(root/'switch2-unsafe.zip','w') as z:\n"
      " z.writestr('../escaped',b'unsafe'); z.writestr('main',b'boot')\n"
      "p[0x344:0x348]=(0xD0000).to_bytes(4,'big')\n"
      "(root/'base.stfs').write_bytes(p)\n"
      "p[0x360:0x364]=(0x87654321).to_bytes(4,'big')\n"
      "(root/'other.stfs').write_bytes(p)\n\" " +
      root.string();
  assert(std::system(fixtures.c_str()) == 0);
  const std::string makePS4Archive =
      "7z a -t7z " + (root / "ps4.7z").string() + " " +
      (root / "ps4dir" / "eboot.bin").string() + " >/dev/null";
  assert(std::system(makePS4Archive.c_str()) == 0);
  GameEntry idOnlyAddon = addon;
  idOnlyAddon.displayName = "Map Pack (World) (12345678) (Addon)";
  idOnlyAddon.downloadUrl = "file:///id-addon.zip";
  GameEntry wrongIdAddon = addon;
  wrongIdAddon.displayName = "Example Reach - Map Pack (87654321) (Addon)";
  wrongIdAddon.downloadUrl = "file:///wrong-id.zip";
  catalog.games()[0].romPath = (root / "base.stfs").string();
  catalog.games().push_back(idOnlyAddon);
  catalog.games().push_back(wrongIdAddon);
  const auto idMatches = catalog.xbox360AddonsFor(catalog.games()[0]);
  assert(idMatches.size() == 2);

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
  fs::create_directories(root / "roms" / "switch2");
  const fs::path staleShader = root / "roms" / "switch2" / "shader.bin";
  std::ofstream(staleShader) << "shader";
  const std::string switch2Url = "file://" + (root / "switch2.zip").string();
  std::ofstream(root / "saves" / "downloaded.json")
      << "{\"" << switch2Url << "\":\"" << staleShader.string() << "\"}";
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
  assert(!manager.isDownloaded(switch2Url));
  assert(manager.localPath(switch2Url).empty());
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

  QueuedDownload addonDownload;
  addonDownload.id = 42;
  addonDownload.name = "Example - Map Pack (DLC)";
  addonDownload.url = "file://" + (root / "addon.zip").string();
  addonDownload.system = "Xbox 360";
  addonDownload.xbox360Addon = true;
  addonDownload.parentUrl = "file://" + (root / "base.stfs").string();
  manager.enqueueBatch({addonDownload});
  const auto addonResult = waitResults(1);
  assert(!addonResult[0].path.empty());
  const fs::path addonPath = addonResult[0].path;
  const fs::path contentRoot = root / "xenia-content";
  std::string addonError;
  assert(!xbox360::installAddons(addonPath, contentRoot, root / "other.stfs",
                                 addonError));
  assert(addonError.find("does not match") != std::string::npos);
  const fs::path installed = contentRoot / "0000000000000000" / "12345678" /
                             "00000002" /
                             "0123456789ABCDEF0123456789ABCDEF01234567";
  const fs::path headerPath = contentRoot / "0000000000000000" / "12345678" /
                              "Headers" / "00000002" /
                              "0123456789ABCDEF0123456789ABCDEF01234567.header";
  const char *oldPathEnv = std::getenv("PATH");
  const char *oldHomeEnv = std::getenv("HOME");
  const std::string oldPath = oldPathEnv ? oldPathEnv : "";
  const std::string oldHome = oldHomeEnv ? oldHomeEnv : "";
  const fs::path bin = root / "bin";
  fs::create_directories(bin);
  {
    std::ofstream out(bin / "xv-stfs");
    out << "#!/bin/sh\n"
           "[ \"$1\" = extract ] || exit 1\n"
           "[ -z \"$OMNICON_TEST_STFS_FAIL\" ] || exit 1\n"
           "printf payload > \"$3/content.bin\"\n";
    assert(out.good());
  }
  assert(chmod((bin / "xv-stfs").c_str(), 0755) == 0);
  assert(setenv("PATH", (bin.string() + ":" + oldPath).c_str(), 1) == 0);
  assert(setenv("HOME", root.c_str(), 1) == 0);
  assert(setenv("OMNICON_TEST_STFS_FAIL", "1", 1) == 0);
  assert(!xbox360::installAddons(addonPath, contentRoot, root / "base.stfs",
                                 addonError));
  assert(addonError.find("extraction failed") != std::string::npos);
  assert(!fs::exists(installed) && !fs::exists(headerPath));
  assert(unsetenv("OMNICON_TEST_STFS_FAIL") == 0);
  assert(xbox360::installAddons(addonPath, contentRoot, root / "base.stfs",
                                addonError));
  assert(fs::is_regular_file(installed / "content.bin"));
  assert(xbox360::verifyInstalledAddons(addonPath, contentRoot,
                                        root / "base.stfs", addonError));
  std::array<char, 0x14c> header{};
  {
    std::ifstream in(headerPath, std::ios::binary);
    in.read(header.data(), header.size());
    assert(static_cast<size_t>(in.gcount()) == header.size());
  }
  uint32_t license = 0;
  std::memcpy(&license, header.data() + 0x148, sizeof(license));
  assert(license == 5);
  assert(xbox360::installAddons(addonPath, contentRoot, root / "base.stfs",
                                addonError));
  const fs::path bundledTitle = root / "bundled" / "12345678";
  const fs::path bundledGame = bundledTitle / "00007000" / "base";
  fs::create_directories(bundledGame.parent_path());
  fs::copy_file(root / "base.stfs", bundledGame);
  std::vector<xbox360::Package> selected;
  assert(
      xbox360::findAddonsForGame(addonPath, bundledGame, selected, addonError));
  assert(selected.size() == 1);
  const fs::path originalAddon = selected.front().path;
  const fs::path bundledAddon =
      bundledTitle / "00000002" / originalAddon.filename();
  fs::create_directories(bundledAddon.parent_path());
  fs::copy_file(originalAddon, bundledAddon);
  assert(
      xbox360::findAddonsForGame(addonPath, bundledGame, selected, addonError));
  assert(selected.size() == 1 && selected.front().path == bundledAddon);
  fs::copy_file(root / "other.stfs", bundledAddon,
                fs::copy_options::overwrite_existing);
  assert(
      xbox360::findAddonsForGame(addonPath, bundledGame, selected, addonError));
  assert(selected.size() == 1 && selected.front().path == originalAddon);
  const fs::path externalUpdate = root / "external-update";
  fs::copy_file(originalAddon, externalUpdate);
  {
    std::fstream out(externalUpdate,
                     std::ios::binary | std::ios::in | std::ios::out);
    const char type[] = {0, 0x0b, 0, 0};
    out.seekp(0x344);
    out.write(type, sizeof(type));
    assert(out.good());
  }
  const fs::path bundledUpdate = bundledTitle / "000B0000" / "bundled-update";
  fs::create_directories(bundledUpdate.parent_path());
  fs::copy_file(externalUpdate, bundledUpdate);
  assert(xbox360::findAddonsForGame(externalUpdate, bundledGame, selected,
                                    addonError));
  assert(selected.size() == 1 && selected.front().path == bundledUpdate);
  fs::copy_file(externalUpdate, bundledUpdate.parent_path() / "other-update");
  assert(!xbox360::findAddonsForGame(externalUpdate, bundledGame, selected,
                                     addonError));
  assert(addonError.find("Multiple bundled title updates") !=
         std::string::npos);
  assert(xbox360::installAddons(addonPath, contentRoot, root / "base.stfs",
                                addonError));
  header[0x143] = 0x79;
  {
    std::ofstream out(headerPath, std::ios::binary | std::ios::trunc);
    out.write(header.data(), header.size());
    assert(out.good());
  }
  assert(!xbox360::installAddons(addonPath, contentRoot, root / "base.stfs",
                                 addonError));
  assert(addonError.find("will not be overwritten") != std::string::npos);
  assert(fs::is_regular_file(installed / "content.bin"));
  header[0x143] = 0x78;
  {
    std::ofstream out(headerPath, std::ios::binary | std::ios::trunc);
    out.write(header.data(), header.size());
    assert(out.good());
  }
  assert(setenv("PATH", oldPath.c_str(), 1) == 0);
  assert(setenv("HOME", oldHome.c_str(), 1) == 0);
  manager.dequeue(addonDownload.url);
  assert(!fs::exists(addonPath));
  manager.enqueueBatch({addonDownload});
  const auto addonRetry = waitResults(1);
  assert(!addonRetry[0].path.empty());
  assert(xbox360::installAddons(addonRetry[0].path, contentRoot,
                                root / "base.stfs", addonError));
  assert(fs::exists(installed));
  manager.dequeue(addonDownload.url);
  QueuedDownload invalidAddon = addonDownload;
  invalidAddon.url = "file://" + (root / "async1.zip").string();
  manager.enqueueBatch({invalidAddon});
  const auto invalidResult = waitResults(1);
  assert(invalidResult[0].path.empty());
  assert(!invalidResult[0].error.empty());
  assert(!manager.isDownloaded(invalidAddon.url));

  QueuedDownload baseDownload;
  baseDownload.name = "Example";
  baseDownload.url = addonDownload.parentUrl;
  baseDownload.system = "Xbox 360";
  manager.enqueueBatch({baseDownload, addonDownload});
  const auto bundleResults = waitResults(2);
  assert(!bundleResults[0].path.empty() && !bundleResults[1].path.empty());
  assert(manager.isDownloaded(baseDownload.url));
  assert(manager.isDownloaded(addonDownload.url));
  assert(manager.setFavorite(bundleResults[0].path, baseDownload.url, true));
  const fs::path localSwitch2 = root / "local-switch2.main";
  {
    std::ofstream output(localSwitch2);
    output << "Switch 2 game";
  }
  assert(!manager.isManagedDownload(localSwitch2.string()));
  assert(manager.setFavorite(localSwitch2.string(), "", true));
  assert(manager.isFavorite(localSwitch2.string()));
  assert(manager.storageInfo().favoriteCount == 1);
  assert(manager.setFavorite(localSwitch2.string(), "", false));
  assert(manager.setMaxStorageBytes(3071));
  std::ofstream(root / "space.gba", std::ios::binary) << std::string(1024, 'x');
  QueuedDownload space;
  space.name = "Space";
  space.url = "file://" + (root / "space.gba").string();
  space.system = "GBA";
  space.sizeBytes = 1024;
  std::string spaceError;
  assert(manager.downloadBlocking(space, nullptr, &spaceError).empty());
  assert(!spaceError.empty());
  assert(manager.isDownloaded(baseDownload.url));
  assert(manager.isDownloaded(addonDownload.url));
  assert(manager.setMaxStorageBytes(DownloadManager::kDefaultMaxStorageBytes));
  assert(manager.setFavorite(bundleResults[0].path, baseDownload.url, false));
  manager.dequeue(addonDownload.url);
  manager.dequeue(baseDownload.url);

  baseDownload.url = "file://" + (root / "missing-base.stfs").string();
  addonDownload.parentUrl = baseDownload.url;
  manager.enqueueBatch({baseDownload, addonDownload});
  const auto failedBundle = waitResults(1);
  assert(failedBundle[0].path.empty());
  assert(failedBundle[0].error.find("Associated add-ons") != std::string::npos);
  assert(manager.status().waiting == 0);
  assert(!manager.isDownloaded(addonDownload.url));

  std::ofstream(root / "empty.gba").close();
  QueuedDownload empty;
  empty.name = "Empty";
  empty.system = "GBA";
  empty.url = "file://" + (root / "empty.gba").string();
  std::string emptyError;
  assert(manager.downloadBlocking(empty, nullptr, &emptyError).empty());
  assert(!emptyError.empty() && !manager.isDownloaded(empty.url));

  QueuedDownload ps4;
  ps4.name = "PS4 test";
  ps4.system = "PlayStation 4";
  ps4.url = "file://" + (root / "ps4.zip").string();
  std::string ps4Error;
  {
    std::ofstream out(bin / "7z");
    out << "#!/bin/sh\n"
           "if [ \"$1\" = x ]; then\n"
           "  case \"$*\" in *-bso0*-bsp1*) ;; *) exit 2 ;; esac\n"
           "  printf ' 12%%\\b\\b\\b\\b 67%%\\b\\b\\b\\b 100%%'\n"
           "  [ -z \"$OMNICON_TEST_7Z_FAIL\" ] || exit 1\n"
           "fi\n"
           "PATH=\"$OMNICON_TEST_ORIGINAL_PATH\"; export PATH\n"
           "exec 7z \"$@\"\n";
    assert(out.good());
  }
  assert(chmod((bin / "7z").c_str(), 0755) == 0);
  assert(setenv("OMNICON_TEST_ORIGINAL_PATH", oldPath.c_str(), 1) == 0);
  assert(setenv("PATH", (bin.string() + ":" + oldPath).c_str(), 1) == 0);
  std::vector<long long> extractionProgress;
  auto recordExtraction = [&](long long value, long long total) {
    if (total == -1)
      extractionProgress.push_back(value);
  };
  assert(setenv("OMNICON_TEST_7Z_FAIL", "1", 1) == 0);
  assert(manager.downloadBlocking(ps4, recordExtraction, &ps4Error).empty());
  assert(!ps4Error.empty());
  assert(std::find(extractionProgress.begin(), extractionProgress.end(), 67) !=
         extractionProgress.end());
  assert(std::find(extractionProgress.begin(), extractionProgress.end(), 100) ==
         extractionProgress.end());
  assert(unsetenv("OMNICON_TEST_7Z_FAIL") == 0);
  extractionProgress.clear();
  ps4Error.clear();
  const fs::path ps4Path =
      manager.downloadBlocking(ps4, recordExtraction, &ps4Error);
  assert(std::find(extractionProgress.begin(), extractionProgress.end(), -1) !=
         extractionProgress.end());
  assert(std::find(extractionProgress.begin(), extractionProgress.end(), 12) !=
         extractionProgress.end());
  assert(std::find(extractionProgress.begin(), extractionProgress.end(), 67) !=
         extractionProgress.end());
  assert(!extractionProgress.empty() && extractionProgress.back() == 100);
  assert(setenv("PATH", oldPath.c_str(), 1) == 0);
  assert(unsetenv("OMNICON_TEST_ORIGINAL_PATH") == 0);
  assert(!ps4Path.empty());
  assert(fs::is_regular_file(ps4Path / "CUSA12345/eboot.bin"));
  assert(fs::is_regular_file(ps4Path / "CUSA12345/sce_sys/param.sfo"));
  assert(fs::is_regular_file(ps4Path / "CUSA12345/data.bin"));
  assert(manager.isDownloaded(ps4.url));
  GameLibrary ps4Library;
  ps4Library.scan((root / "roms").string());
  assert(ps4Library.gamesForSystem(SystemType::PS4).size() == 1);
  manager.dequeue(ps4.url);
  assert(!fs::exists(ps4Path));
  ps4.url = "file://" + (root / "ps4.7z").string();
  const fs::path ps4SevenZip =
      manager.downloadBlocking(ps4, nullptr, &ps4Error);
  assert(fs::is_regular_file(ps4SevenZip / "eboot.bin"));
  assert(manager.isDownloaded(ps4.url));
  manager.dequeue(ps4.url);
  assert(!fs::exists(ps4SevenZip));
  for (const char *name : {"ps4-unsafe.zip", "ps4-multiline.zip",
                           "ps4-link.zip", "ps4-multiple.zip"}) {
    ps4.url = "file://" + (root / name).string();
    ps4Error.clear();
    assert(manager.downloadBlocking(ps4, nullptr, &ps4Error).empty());
    assert(!ps4Error.empty());
    assert(!manager.isDownloaded(ps4.url));
  }
  assert(!fs::exists(root / "escaped"));
  ps4.url = "file://" + (root / "ps4-package.zip").string();
  ps4Error.clear();
  const fs::path package = manager.downloadBlocking(ps4, nullptr, &ps4Error);
  assert(fs::is_regular_file(package));
  assert(package.filename() == "game.pkg");
  assert(manager.isDownloaded(ps4.url));
  manager.dequeue(ps4.url);
  assert(!fs::exists(package));

  QueuedDownload ps5;
  ps5.name = "PS5 test";
  ps5.system = "PlayStation 5";
  ps5.url = "file://" + (root / "ps4.zip").string();
  std::string ps5Error;
  const fs::path ps5Path = manager.downloadBlocking(ps5, nullptr, &ps5Error);
  assert(fs::is_regular_file(ps5Path / "CUSA12345/eboot.bin"));
  assert(fs::is_regular_file(ps5Path / "CUSA12345/data.bin"));
  assert(manager.isDownloaded(ps5.url));
  GameLibrary ps5Library;
  ps5Library.scan((root / "roms").string());
  const auto ps5Games = ps5Library.gamesForSystem(SystemType::PS5);
  assert(ps5Games.size() == 1 && ps5Games[0].displayName == "ps4");
  manager.dequeue(ps5.url);
  assert(!fs::exists(ps5Path));
  ps5.url = "file://" + (root / "ps4-unsafe.zip").string();
  assert(manager.downloadBlocking(ps5, nullptr, &ps5Error).empty());
  assert(!ps5Error.empty() && !fs::exists(root / "escaped"));
  ps5.url = "file://" + (root / "ps4-package.zip").string();
  const fs::path ps5Package = manager.downloadBlocking(ps5, nullptr, &ps5Error);
  assert(ps5Package.filename() == "game.pkg" &&
         fs::is_regular_file(ps5Package));
  manager.dequeue(ps5.url);
  assert(!fs::exists(ps5Package));

  QueuedDownload switchGame;
  switchGame.name = "Switch 2 test";
  switchGame.system = "Nintendo Switch 2";
  switchGame.url = switch2Url;
  std::string switchError;
  const fs::path switchPath =
      manager.downloadBlocking(switchGame, nullptr, &switchError);
  assert(!switchPath.empty() && switchPath.filename() == "main.main");
  const fs::path switchRoot =
      switchPath.parent_path().parent_path().parent_path();
  assert(fs::is_regular_file(switchRoot / "game/romfs/shader.bin"));
  assert(fs::is_regular_file(switchRoot / "game/romfs/data.bin"));
  assert(fs::exists(staleShader));
  assert(manager.isDownloaded(switchGame.url));
  assert(manager.setFavorite(switchPath.string(), switchGame.url, true));
  assert(manager.storageInfo().favoriteBytes >= 20);
  assert(manager.setFavorite(switchPath.string(), switchGame.url, false));
  GameLibrary switchLibrary;
  switchLibrary.scan((root / "roms").string());
  const auto switchGames =
      switchLibrary.gamesForSystem(SystemType::NintendoSwitch2);
  assert(switchGames.size() == 1 &&
         switchGames[0].romPath == switchPath.string());
  manager.dequeue(switchGame.url);
  assert(!fs::exists(switchRoot) && fs::exists(staleShader));

  switchGame.url = "file://" + (root / "switch2-package.zip").string();
  const fs::path switchPackage =
      manager.downloadBlocking(switchGame, nullptr, &switchError);
  assert(switchPackage.filename() == "game.nsp");
  assert(fs::is_regular_file(switchPackage));
  manager.dequeue(switchGame.url);
  assert(!fs::exists(switchPackage));
  switchGame.url = "file://" + (root / "switch2-bundle.zip").string();
  const fs::path bundledSwitch =
      manager.downloadBlocking(switchGame, nullptr, &switchError);
  assert(bundledSwitch.filename() == "main" &&
         bundledSwitch.parent_path().parent_path().filename() == "base");
  assert(manager.isDownloaded(switchGame.url));
  GameLibrary bundledLibrary;
  bundledLibrary.scan((root / "roms").string());
  const auto bundledGames =
      bundledLibrary.gamesForSystem(SystemType::NintendoSwitch2);
  assert(bundledGames.size() == 1 &&
         bundledGames[0].romPath == bundledSwitch.string());
  manager.dequeue(switchGame.url);
  assert(!fs::exists(bundledSwitch));
  for (const char *name :
       {"switch2-missing.zip", "switch2-multiple.zip", "switch2-unsafe.zip"}) {
    switchGame.name =
        std::string(name) == "switch2-unsafe.zip" ? "" : "Switch 2 test/unsafe";
    switchGame.url = "file://" + (root / name).string();
    switchError.clear();
    auto romEntries = [&] {
      std::set<std::string> paths;
      for (const auto &item : fs::directory_iterator(root / "roms"))
        paths.insert(item.path().filename().string());
      return paths;
    };
    const auto before = romEntries();
    std::string archiveName, extractionName;
    auto captureNames = [&](long long, long long total) {
      if (total != -1)
        return;
      for (const auto &item : fs::directory_iterator(root / "roms")) {
        const auto filename = item.path().filename().string();
        if (filename.rfind("_omnicon_download_", 0) == 0)
          archiveName = item.path().stem().string();
        if (filename.rfind("_omnicon_extract_", 0) == 0)
          extractionName = filename;
      }
    };
    assert(manager.downloadBlocking(switchGame, captureNames, &switchError)
               .empty());
    assert(!switchError.empty() && !manager.isDownloaded(switchGame.url));
    const std::string prefix = "_omnicon_download_";
    const std::string expectedTitle =
        switchGame.name.empty() ? "untitled" : "Switch 2 test_unsafe";
    assert(archiveName.rfind(prefix + expectedTitle + "_", 0) == 0);
    assert(extractionName.rfind("_omnicon_extract_" +
                                    archiveName.substr(prefix.size()) + "_",
                                0) == 0);
    const std::string archiveLabel = "Download retained at ";
    const auto archiveStart = switchError.find(archiveLabel);
    assert(archiveStart != std::string::npos);
    const auto pathStart = archiveStart + archiveLabel.size();
    const auto pathEnd =
        switchError.find(". Extracted files retained at ", pathStart);
    const fs::path retainedArchive = switchError.substr(
        pathStart,
        (pathEnd == std::string::npos ? switchError.size() - 1 : pathEnd) -
            pathStart);
    assert(fs::is_regular_file(retainedArchive));
    if (std::string(name) != "switch2-unsafe.zip") {
      const std::string extractedLabel = "Extracted files retained at ";
      const auto extractedStart = switchError.find(extractedLabel);
      assert(extractedStart != std::string::npos);
      const auto start = extractedStart + extractedLabel.size();
      const fs::path retainedFiles =
          switchError.substr(start, switchError.size() - start - 1);
      assert(fs::is_directory(retainedFiles));
      if (std::string(name) == "switch2-multiple.zip")
        assert(fs::is_regular_file(retainedFiles / "one" / "main"));
      fs::remove_all(retainedFiles);
    }
    fs::remove(retainedArchive);
    assert(romEntries() == before);
  }
  assert(!fs::exists(root / "escaped"));

  std::ofstream(root / "ios-game.ipa", std::ios::binary) << "ipa payload";
  QueuedDownload iosDownload;
  iosDownload.name = "iOS game";
  iosDownload.system = "iOS";
  iosDownload.url = "file://" + (root / "ios-game.ipa").string();
  std::string iosError;
  const std::string iosPath =
      manager.downloadBlocking(iosDownload, nullptr, &iosError);
  assert(!iosPath.empty() && fs::path(iosPath).extension() == ".ipa");
  assert(fs::path(iosPath).parent_path().filename() == "ios");
  std::ifstream iosFile(iosPath, std::ios::binary);
  assert(std::string((std::istreambuf_iterator<char>(iosFile)),
                     std::istreambuf_iterator<char>()) == "ipa payload");

  std::ofstream(root / "android-game.apk", std::ios::binary) << "apk payload";
  QueuedDownload apkDownload;
  apkDownload.name = "Android game";
  apkDownload.system = "Android";
  apkDownload.url = "file://" + (root / "android-game.apk").string();
  std::string apkError;
  const std::string apkPath =
      manager.downloadBlocking(apkDownload, nullptr, &apkError);
  assert(apkError.empty() && fs::path(apkPath).extension() == ".apk");
  assert(fs::path(apkPath).parent_path().filename() == "android");
  std::ifstream apkFile(apkPath, std::ios::binary);
  assert(std::string((std::istreambuf_iterator<char>(apkFile)),
                     std::istreambuf_iterator<char>()) == "apk payload");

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
    settings
        << std::ifstream(root / "saves" / "download_settings.json").rdbuf();
    assert(settings.str().find(std::to_string(responseSize / 2)) !=
           std::string::npos);

    // Raising the limit lets non-favorites be evicted; the favorite stays.
    assert(manager.setMaxStorageBytes(responseSize + 64));
    error.clear();
    assert(!manager.downloadBlocking(blocked, nullptr, &error).empty());
    assert(manager.isDownloaded(firstUrl));
    assert(!manager.isDownloaded("file://" + (root / "0.zip").string()));
    assert(
        !manager.isManagedDownload("", "file://" + (root / "0.zip").string()));
    assert(manager.setFavorite("", firstUrl, false));
    assert(!manager.isFavorite(favoritePath));
  }

  // Exercise archive metadata recovery without contacting a remote service.
  {
    assert(
        manager.setMaxStorageBytes(DownloadManager::kDefaultMaxStorageBytes));
    std::ofstream script(bin / "curl");
    script << "#!/bin/sh\n"
              "printf '%s\\n' \"$*\" >> \"$OMNICON_TEST_CURL_LOG\"\n"
              "out=\n"
              "url=\n"
              "while [ \"$#\" -gt 0 ]; do\n"
              "  case \"$1\" in\n"
              "    --head) exit 22 ;;\n"
              "    -o) shift; out=$1 ;;\n"
              "    https://archive.org/*) url=$1 ;;\n"
              "  esac\n"
              "  shift\n"
              "done\n"
              "case \"$url\" in\n"
              "  https://archive.org/metadata/Search) printf "
              "'{\"files\":[{\"name\":\"unrelated.gba\"}]}' ;;\n"
              "  https://archive.org/metadata/*) cat "
              "\"$OMNICON_TEST_METADATA\" ;;\n"
              "  https://archive.org/advancedsearch.php*) printf "
              "'{\"response\":{\"docs\":[{\"identifier\":\"example\"}]}}' ;;\n"
              "  "
              "https://archive.org/download/example/nested/*|https://"
              "archive.org/download/Direct/nested/*)\n"
              "    printf payload > \"$out\" ;;\n"
              "  *) echo 'curl: (22) HTTP 404' >&2\n"
              "     printf '\\nOMNICON_HTTP_STATUS:404\\n'; exit 22 ;;\n"
              "esac\n";
    script.close();
    assert(chmod((bin / "curl").c_str(), 0755) == 0);
    assert(setenv("PATH", (bin.string() + ":" + oldPath).c_str(), 1) == 0);
    assert(setenv("OMNICON_TEST_METADATA", (root / "metadata.json").c_str(),
                  1) == 0);
    assert(setenv("OMNICON_TEST_CURL_LOG", (root / "curl.log").c_str(), 1) ==
           0);

    QueuedDownload archived;
    archived.name = "Metadata example";
    archived.system = "GBA";
    archived.url =
        "https://archive.org/download/example/Example%20+%20%22Game%22.gba";
    std::ofstream(root / "metadata.json")
        << R"({"files":[{"name":"unrelated.gba"},{"name":"nested\/Example + \"\u0047ame\".gba"}]})";
    std::string error;
    std::string resolved;
    assert(!manager.downloadBlocking(archived, nullptr, &error, &resolved)
                .empty());
    assert(resolved == "https://archive.org/download/example/nested/"
                       "Example%20%2B%20%22Game%22.gba");

    archived.url = "https://archive.org/download/example/Missing.gba";
    std::ofstream(root / "metadata.json")
        << R"({"files":[{"name":"nested/unrelated.gba"}]})";
    std::ofstream(root / "curl.log", std::ios::trunc).close();
    error.clear();
    resolved.clear();
    assert(
        manager.downloadBlocking(archived, nullptr, &error, &resolved).empty());
    assert(!error.empty() && resolved.empty());
    std::ifstream log(root / "curl.log");
    const std::string calls((std::istreambuf_iterator<char>(log)),
                            std::istreambuf_iterator<char>());
    assert(calls.find("/download/example/nested/") == std::string::npos);

    archived.url = "https://archive.org/download/example/Duplicate.gba";
    std::ofstream(root / "metadata.json")
        << R"({"files":[{"name":"nested/Duplicate.gba"},{"name":"other/Duplicate.gba"}]})";
    error.clear();
    resolved.clear();
    assert(
        manager.downloadBlocking(archived, nullptr, &error, &resolved).empty());
    assert(!error.empty() && resolved.empty());

    archived.url = "https://archive.org/download/Direct.gba";
    std::ofstream(root / "metadata.json")
        << R"({"files":[{"name":"unrelated.gba"},{"name":"nested/Direct.gba"}]})";
    error.clear();
    resolved.clear();
    assert(!manager.downloadBlocking(archived, nullptr, &error, &resolved)
                .empty());
    assert(resolved == "https://archive.org/download/Direct/nested/Direct.gba");

    archived.url = "https://archive.org/download/Search.gba";
    std::ofstream(root / "metadata.json")
        << R"({"files":[{"name":"nested/Search.gba"}]})";
    error.clear();
    resolved.clear();
    assert(!manager.downloadBlocking(archived, nullptr, &error, &resolved)
                .empty());
    assert(resolved ==
           "https://archive.org/download/example/nested/Search.gba");

    archived.url = "https://archive.org/download/NoMatch.gba";
    std::ofstream(root / "metadata.json")
        << R"({"files":[{"name":"nested/unrelated.gba"}]})";
    std::ofstream(root / "curl.log", std::ios::trunc).close();
    error.clear();
    resolved.clear();
    assert(
        manager.downloadBlocking(archived, nullptr, &error, &resolved).empty());
    assert(!error.empty() && resolved.empty());
    std::ifstream searchLog(root / "curl.log");
    const std::string searchCalls((std::istreambuf_iterator<char>(searchLog)),
                                  std::istreambuf_iterator<char>());
    assert(searchCalls.find("/download/example/nested/") == std::string::npos);

    assert(unsetenv("OMNICON_TEST_METADATA") == 0);
    assert(unsetenv("OMNICON_TEST_CURL_LOG") == 0);
    assert(setenv("PATH", oldPath.c_str(), 1) == 0);
  }
  manager.flush();
  fs::remove_all(root);
  std::cout << "Download manager ZIP extraction tests passed\n";
}
