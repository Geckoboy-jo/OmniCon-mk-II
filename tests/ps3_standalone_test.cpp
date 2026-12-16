#include "../source/PS3.hpp"
#include "../source/PS3Launch.hpp"

#include <SDL2/SDL.h>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <sys/wait.h>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

int main(int argc, char **argv) {
  assert(argc == 2);
  fs::current_path(argv[1]);
  const fs::path launcher = fs::absolute("fake-rpcs3");
  std::ofstream(launcher) << "#!/bin/sh\nprintf '%s\\n' \"$@\" > arguments\n"
                             "printf '%s\\n' \"${LIBGL_ALWAYS_SOFTWARE-unset}\" "
                             "\"${MESA_GL_VERSION_OVERRIDE-unset}\" "
                             "\"${MESA_GLSL_VERSION_OVERRIDE-unset}\" "
                             "\"${MESA_LOADER_DRIVER_OVERRIDE-unset}\" "
                             "\"${GALLIUM_DRIVER-unset}\" > environment\n"
                             "touch started\n"
                             "for i in $(seq 1 100); do\n"
                             "  [ -f release ] && exit 0\n"
                             "  sleep 0.05\n"
                             "done\nexit 1\n";
  fs::permissions(launcher, fs::perms::owner_all);
  assert(setenv("OMNICON_PS3_BIN", launcher.c_str(), 1) == 0);
  assert(setenv("SDL_VIDEODRIVER", "dummy", 1) == 0);
  for (const char *name : {"LIBGL_ALWAYS_SOFTWARE", "MESA_GL_VERSION_OVERRIDE",
                           "MESA_GLSL_VERSION_OVERRIDE",
                           "MESA_LOADER_DRIVER_OVERRIDE", "GALLIUM_DRIVER"})
    assert(setenv(name, "software", 1) == 0);
  PS3Emulation ps3;
  assert(ps3.loadRom("game.pkg"));
  std::atomic<bool> noSDLWindow{false};
  std::thread observer([&]() {
    for (int i = 0; i < 50 && !fs::exists("started"); ++i)
      std::this_thread::sleep_for(100ms);
    std::this_thread::sleep_for(200ms);
    noSDLWindow = SDL_WasInit(SDL_INIT_VIDEO) == 0;
    std::ofstream("release") << "release";
  });
  ps3.runInteractive();
  observer.join();
  assert(noSDLWindow);
  std::ifstream environment("environment");
  std::string envLine;
  for (int i = 0; i < 5; ++i) {
    std::getline(environment, envLine);
    assert(envLine == "unset");
  }
  assert(std::string(std::getenv("LIBGL_ALWAYS_SOFTWARE")) == "software");
  std::ifstream args("arguments");
  std::string line;
  std::getline(args, line);
  assert(line == "--no-gui");
  std::getline(args, line);
  assert(line == "--fullscreen");

  const fs::path eboot =
      fs::current_path() / "saves/ps3/games/disc/PS3_GAME/USRDIR/EBOOT.BIN";
  fs::create_directories(eboot.parent_path());
  std::ofstream(eboot, std::ios::binary) << "encrypted";
  std::ostringstream errors;
  auto *originalErrors = std::cerr.rdbuf(errors.rdbuf());
  assert(!ps3.loadRom("disc.bin"));
  std::cerr.rdbuf(originalErrors);
  assert(errors.str().find("encrypted or damaged") != std::string::npos);
  assert(errors.str().find("game cache") != std::string::npos);
  assert(fs::exists(eboot));

  std::ofstream(eboot, std::ios::binary | std::ios::trunc) << "SC";
  errors.str("");
  errors.clear();
  originalErrors = std::cerr.rdbuf(errors.rdbuf());
  assert(!ps3.loadRom("disc.bin"));
  std::cerr.rdbuf(originalErrors);
  assert(errors.str().find("truncated") != std::string::npos);

  std::ofstream(eboot, std::ios::binary | std::ios::trunc)
      .write("SCE\0", 4);
  fs::remove("started");
  fs::remove("release");
  assert(ps3.loadRom("disc.bin"));
  std::thread discObserver([&]() {
    for (int i = 0; i < 50 && !fs::exists("started"); ++i)
      std::this_thread::sleep_for(100ms);
    std::ofstream("release") << "release";
  });
  ps3.runInteractive();
  discObserver.join();
  std::ifstream discArgs("arguments");
  std::getline(discArgs, line);
  std::getline(discArgs, line);
  std::getline(discArgs, line);
  assert(line == eboot.string());

  const fs::path tools = fs::current_path() / "tools";
  const fs::path discSource = fs::current_path() / "disc-source";
  fs::create_directories(tools);
  fs::create_directories(discSource / "USRDIR");
  std::ofstream(discSource / "USRDIR/EBOOT.BIN", std::ios::binary)
      << "encrypted";
  std::ofstream(tools / "mount")
      << "#!/bin/sh\nln -s \"$OMNICON_TEST_DISC_SOURCE\" \"$4/PS3_GAME\"\n";
  std::ofstream(tools / "umount") << "#!/bin/sh\nrm \"$1/PS3_GAME\"\n";
  fs::permissions(tools / "mount", fs::perms::owner_all);
  fs::permissions(tools / "umount", fs::perms::owner_all);
  const char *path = std::getenv("PATH");
  const std::string originalPath = path ? path : "";
  assert(setenv("PATH", (tools.string() + ":" + originalPath).c_str(), 1) == 0);
  assert(setenv("OMNICON_TEST_DISC_SOURCE", discSource.c_str(), 1) == 0);
  errors.str("");
  errors.clear();
  originalErrors = std::cerr.rdbuf(errors.rdbuf());
  assert(!ps3.loadRom("new-disc.bin"));
  std::cerr.rdbuf(originalErrors);
  assert(errors.str().find("encrypted or damaged") != std::string::npos);
  assert(!fs::exists("saves/ps3/games/new-disc"));
  assert(setenv("PATH", originalPath.c_str(), 1) == 0);
  assert(unsetenv("OMNICON_TEST_DISC_SOURCE") == 0);

  const fs::path iso = fs::current_path() / "encrypted game.ISO";
  std::ofstream(iso) << "encrypted disc image";
  std::ofstream(fs::current_path() / "encrypted game.dkey") << "test key";
  fs::create_directories("saves/ps3/games/encrypted game/PS3_GAME/USRDIR");
  std::ofstream("saves/ps3/games/encrypted game/PS3_GAME/USRDIR/EBOOT.BIN")
      << "invalid cached executable";
  fs::remove("started");
  fs::remove("release");
  assert(ps3.loadRom("encrypted game.ISO"));
  std::thread isoObserver([&]() {
    for (int i = 0; i < 50 && !fs::exists("started"); ++i)
      std::this_thread::sleep_for(100ms);
    std::ofstream("release") << "release";
  });
  ps3.runInteractive();
  isoObserver.join();
  std::ifstream isoArgs("arguments");
  std::getline(isoArgs, line);
  std::getline(isoArgs, line);
  std::getline(isoArgs, line);
  assert(line == iso.string());

  const fs::path plainIso = fs::current_path() / "plain.iso";
  std::ofstream(plainIso) << "disc image";
  assert(ps3.loadRom(plainIso.string()));
  ps3.runInteractive();
  std::ifstream plainArgs("arguments");
  std::getline(plainArgs, line);
  std::getline(plainArgs, line);
  std::getline(plainArgs, line);
  assert(line == plainIso.string());

  const fs::path keys = fs::current_path() /
                        "Misc BIOS/Sony - PlayStation 3 - Disc Keys (test)";
  fs::create_directories(keys);
  const fs::path usaKey = keys / "Example & Friends (USA) (En,Fr).key";
  std::ofstream(usaKey) << "fixture-us";
  std::ofstream(keys / "Example & Friends (Europe) (En,Fr).key")
      << "fixture-eu";
  const fs::path encodedIso =
      fs::current_path() / "Example_20_26_20Friends_20_28USA_29_20_28En_2CFr_29.iso";
  std::ofstream(encodedIso) << "disc image";
  assert(ps3.loadRom(encodedIso.string()));
  ps3.runInteractive();
  fs::path linkedKey = encodedIso;
  linkedKey.replace_extension(".key");
  assert(fs::is_symlink(linkedKey));
  assert(fs::equivalent(linkedKey, usaKey));

  const fs::path unknownIso = fs::current_path() / "Example (Japan).iso";
  std::ofstream(unknownIso) << "disc image";
  assert(ps3.loadRom(unknownIso.string()));
  ps3.runInteractive();
  fs::path unknownKey = unknownIso;
  unknownKey.replace_extension(".key");
  assert(!fs::exists(unknownKey));

  const fs::path anotherKeys = fs::current_path() /
                               "Misc BIOS/Sony - PlayStation 3 - Disc Keys (other)";
  fs::create_directories(anotherKeys);
  std::ofstream(anotherKeys / "Example & Friends (USA) (En,Fr).key")
      << "fixture-duplicate";
  const fs::path ambiguousIso =
      fs::current_path() / "Example & Friends (USA) (En,Fr).iso";
  std::ofstream(ambiguousIso) << "disc image";
  errors.str("");
  errors.clear();
  originalErrors = std::cerr.rdbuf(errors.rdbuf());
  assert(!ps3.loadRom(ambiguousIso.string()));
  std::cerr.rdbuf(originalErrors);
  assert(errors.str().find("Multiple disc keys match") != std::string::npos);
  fs::path ambiguousKey = ambiguousIso;
  ambiguousKey.replace_extension(".key");
  assert(!fs::exists(ambiguousKey));

  const fs::path existingKey = fs::current_path() / "encrypted game.dkey";
  assert(fs::is_regular_file(existingKey) && !fs::is_symlink(existingKey));

  const fs::path brokenIso = fs::current_path() / "broken.iso";
  std::ofstream(brokenIso) << "disc image";
  const fs::path brokenKey = fs::current_path() / "broken.key";
  fs::create_symlink(fs::current_path() / "missing-key", brokenKey);
  errors.str("");
  errors.clear();
  originalErrors = std::cerr.rdbuf(errors.rdbuf());
  assert(!ps3.loadRom(brokenIso.string()));
  std::cerr.rdbuf(originalErrors);
  assert(errors.str().find("Existing disc key") != std::string::npos);
  assert(fs::is_symlink(brokenKey));

  errors.str("");
  errors.clear();
  originalErrors = std::cerr.rdbuf(errors.rdbuf());
  assert(!ps3.loadRom("missing.iso"));
  std::cerr.rdbuf(originalErrors);
  assert(errors.str().find("Cannot access disc image") != std::string::npos);

  const std::string wslPulse = "unix:/mnt/wslg/PulseServer";
  assert(unsetenv("OMNICON_PS3_WSL_D3D12") == 0);
  auto snapArgs =
      ps3LaunchArguments("/snap/bin/rpcs3-emulator", "game 'name.iso", wslPulse);
  assert(snapArgs.front() == "snap");
  assert(ps3LaunchArguments("/usr/bin/rpcs3", "game.iso", wslPulse) ==
         std::vector<std::string>({"/usr/bin/rpcs3", "--no-gui",
                                   "--fullscreen", "game.iso"}));
  assert(ps3LaunchArguments("/snap/bin/rpcs3-emulator", "game.iso", "").front() ==
         "/snap/bin/rpcs3-emulator");

  const fs::path snapRoot = fs::current_path() / "fake snap";
  fs::create_directories(snapRoot / "usr/bin");
  std::ofstream(snapRoot / "usr/bin/rpcs3")
      << "#!/bin/sh\n"
         "printf '%s\\n' \"$QT_QPA_PLATFORM\" \"${WAYLAND_DISPLAY-unset}\" "
         "\"$PULSE_SERVER\" \"$@\" > snap-result\n"
         "printf '%s\\n' \"${LIBGL_ALWAYS_SOFTWARE-unset}\" "
         "\"${MESA_GL_VERSION_OVERRIDE-unset}\" "
         "\"${MESA_GLSL_VERSION_OVERRIDE-unset}\" "
         "\"${MESA_LOADER_DRIVER_OVERRIDE-unset}\" "
         "\"${GALLIUM_DRIVER-unset}\" \"$LD_LIBRARY_PATH\" > snap-environment\n";
  fs::permissions(snapRoot / "usr/bin/rpcs3", fs::perms::owner_all);
  std::ofstream(tools / "snap")
      << "#!/bin/sh\n"
         "shift 4\n"
         "command=$1; shift\n"
         "export QT_QPA_PLATFORM=wayland-egl WAYLAND_DISPLAY=wayland-0 "
         "PULSE_SERVER=unix:/wrong\n"
         "exec /bin/sh -c \"$command\" \"$@\"\n";
  fs::permissions(tools / "snap", fs::perms::owner_all);
  assert(setenv("PATH", (tools.string() + ":" + originalPath).c_str(), 1) == 0);
  assert(setenv("SNAP", snapRoot.c_str(), 1) == 0);
  std::vector<char *> snapArgv;
  for (auto &arg : snapArgs)
    snapArgv.push_back(arg.data());
  snapArgv.push_back(nullptr);
  const pid_t child = fork();
  assert(child >= 0);
  if (child == 0) {
    execvp(snapArgv[0], snapArgv.data());
    _exit(127);
  }
  int childStatus = 0;
  assert(waitpid(child, &childStatus, 0) == child);
  assert(WIFEXITED(childStatus) && WEXITSTATUS(childStatus) == 0);
  std::ifstream snapResult("snap-result");
  for (const std::string &expected :
       std::vector<std::string>{"xcb", "unset", wslPulse, "--no-gui",
                                "--fullscreen", "game 'name.iso"}) {
    std::getline(snapResult, line);
    assert(line == expected);
  }
  std::ifstream snapEnvironment("snap-environment");
  for (int i = 0; i < 4; ++i) {
    std::getline(snapEnvironment, line);
    assert(line == "unset");
  }
  std::getline(snapEnvironment, line);
  const bool hasD3D12 =
      fs::exists("/dev/dxg") && fs::is_regular_file("/usr/lib/wsl/lib/libd3d12.so");
  assert(line == (hasD3D12 ? "d3d12" : "unset"));
  std::getline(snapEnvironment, line);
  if (hasD3D12)
    assert(line.rfind("/usr/lib/wsl/lib", 0) == 0);

  assert(setenv("OMNICON_PS3_WSL_D3D12", "0", 1) == 0);
  const pid_t disabledChild = fork();
  assert(disabledChild >= 0);
  if (disabledChild == 0) {
    execvp(snapArgv[0], snapArgv.data());
    _exit(127);
  }
  assert(waitpid(disabledChild, &childStatus, 0) == disabledChild);
  assert(WIFEXITED(childStatus) && WEXITSTATUS(childStatus) == 0);
  std::ifstream disabledEnvironment("snap-environment");
  for (int i = 0; i < 5; ++i) {
    std::getline(disabledEnvironment, line);
    assert(line == "unset");
  }
  unsetenv("OMNICON_PS3_WSL_D3D12");
  assert(setenv("PATH", originalPath.c_str(), 1) == 0);
  assert(unsetenv("SNAP") == 0);
}
