#include "../source/Android.hpp"
#include "../source/GameLibrary.hpp"

#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <sys/wait.h>

namespace fs = std::filesystem;
static std::string message;
void postShellMessage(const std::string &text) { message = text; }

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path home = fs::absolute(argv[1]);
  GameLibrary library;
  GameEntry other;
  other.system = SystemType::NES;
  library.games().push_back(other);
  assert(library.scanAndroid());
  const auto apps = library.gamesForSystem(SystemType::Android);
  assert(apps.size() == 2);
  assert(apps[0].romPath == "com.example.first");
  assert(apps[1].romPath == "com.example.second");
  assert(library.gamesForSystem(SystemType::NES).size() == 1);
  assert(library.scanAndroid());
  assert(library.gamesForSystem(SystemType::Android).size() == 2);

  const fs::path roms = home / "roms";
  fs::create_directories(roms / "android");
  const fs::path apk = roms / "android" / "Game 'quoted' $(touch injected).APK";
  std::ofstream(apk) << "apk";
  std::ofstream(roms / "Flat.apk") << "apk";
  std::ofstream(roms / "android" / "not-a-game.txt") << "ignored";
  GameLibrary apkLibrary;
  apkLibrary.scan(roms.string());
  assert(apkLibrary.gamesForSystem(SystemType::Android).size() == 2);
  assert(apkLibrary.scanAndroid());
  assert(apkLibrary.gamesForSystem(SystemType::Android).size() == 4);
  assert(apkLibrary.scanAndroid());
  assert(apkLibrary.gamesForSystem(SystemType::Android).size() == 4);

  for (const char *state : {"offline", "unauthorized"}) {
    std::ofstream(home / state) << "pending";
    assert(!library.scanAndroid());
    assert(library.gamesForSystem(SystemType::Android).size() == 2);
    fs::remove(home / state);
  }

  std::ofstream(home / "fail-list") << "fail";
  assert(!library.scanAndroid());
  assert(library.gamesForSystem(SystemType::Android).size() == 2);
  GameLibrary cached;
  assert(!cached.scanAndroid());
  assert(cached.gamesForSystem(SystemType::Android).size() == 2);
  fs::remove(home / "fail-list");

  AndroidConsoleLauncher launcher;
  for (const char *state : {"offline", "unauthorized"}) {
    std::ofstream(home / state) << "pending";
    std::ofstream(home / "recover") << "recover";
    assert(launcher.launch(kAndroidStoreId));
    int status = 0;
    assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    assert(!fs::exists(home / "emulator.log"));
    fs::remove(home / "recover");
  }
  std::ofstream(home / "fail-identify") << "fail";
  assert(!library.scanAndroid());
  assert(library.gamesForSystem(SystemType::Android).size() == 2);
  assert(launcher.launch(kAndroidStoreId));
  int status = 0;
  assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
  assert(WIFEXITED(status) && WEXITSTATUS(status) != 0);
  assert(!fs::exists(home / "emulator.log"));
  fs::remove(home / "fail-identify");

  assert(!launcher.launch("com.example.first;bad"));
  assert(!message.empty());
  assert(launcher.launch("com.example.first"));
  assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
  assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  assert(launcher.launch(kAndroidStoreId));
  assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
  assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
  std::ofstream(home / "fail-store") << "fail";
  assert(launcher.launch(kAndroidStoreId));
  assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
  assert(WIFEXITED(status) && WEXITSTATUS(status) != 0);
  fs::remove(home / "fail-store");

  assert(!launcher.launch((home / "missing.apk").string()));
  assert(!AndroidConsoleLauncher::isAppId("Flat.apk"));
  auto readAdbLog = [&] {
    std::ifstream input(home / "adb.log");
    return std::string((std::istreambuf_iterator<char>(input)),
                       std::istreambuf_iterator<char>());
  };
  for (int i = 0; i < 2; ++i) {
    std::ofstream(home / "adb.log", std::ios::trunc);
    assert(launcher.launch(apk.string()));
    assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
    assert(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    const std::string log = readAdbLog();
    const auto install = log.find("install -r " + apk.string());
    const auto launch = log.find("shell monkey -p com.example.first ");
    assert(install != std::string::npos && launch > install &&
           launch != std::string::npos);
    assert(!fs::exists("injected"));
  }
  for (const char *failure : {"fail-analyzer", "invalid-package",
                               "fail-install", "fail-launch"}) {
    std::ofstream(home / "adb.log", std::ios::trunc);
    std::ofstream(home / failure) << "fail";
    assert(launcher.launch(apk.string()));
    assert(waitpid(lastLaunchedGamePid(), &status, 0) > 0);
    assert(WIFEXITED(status) && WEXITSTATUS(status) != 0);
    const std::string log = readAdbLog();
    if (std::string(failure) == "fail-analyzer" ||
        std::string(failure) == "invalid-package")
      assert(log.empty());
    if (std::string(failure) != "fail-launch")
      assert(log.find("shell monkey") == std::string::npos);
    fs::remove(home / failure);
  }
}
