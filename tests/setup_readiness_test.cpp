#include "LibraryReadiness.hpp"
#include "ShellMessage.hpp"
#include "SystemFileRequirements.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sys/wait.h>
#include <thread>

namespace fs = std::filesystem;

int main(int argc, char **argv) {
  assert(argc == 2);
  const fs::path root = fs::absolute(argv[1]);
  fs::current_path(root);
  setenv("HOME", root.c_str(), 1);
  bool seen = true;
  std::string error;
  assert(readSetupSeen(seen, error) && !seen);
  assert(rememberSetupSeen(error));
  assert(readSetupSeen(seen, error) && seen);
  fs::remove(root / ".omnicon" / "setup_seen");
  fs::create_symlink(root / "absent", root / ".omnicon" / "setup_seen");
  assert(!readSetupSeen(seen, error) && !error.empty());
  fs::remove(root / ".omnicon" / "setup_seen");
  assert(rememberSetupSeen(error));

  std::atomic<bool> cancel{false};
  fs::create_directory("saves");
  fs::create_directory("bin");
  fs::create_directories(".config/retroarch");
  fs::create_directories("scripts");
  fs::create_directories("Misc BIOS");
  for (const char *emptyValue : {"", "  # cleared"}) {
    std::ofstream(".config/retroarch/retroarch.cfg")
        << "system_directory = \"Misc BIOS\"\n"
        << "system_directory = " << emptyValue << "\n";
    assert(retroArchSystemDirectory(error).empty() && !error.empty());
  }
  std::ofstream(".config/retroarch/retroarch.cfg")
      << "system_directory = \"Misc BIOS\"\n";
  std::ofstream("scripts/libretro_cores.txt") << "fixture\n";
  std::ofstream("bin/7zz") << "#!/bin/sh\nexit 0\n";
  fs::permissions("bin/7zz", fs::perms::owner_all);
  const std::string oldPath = getenv("PATH") ? getenv("PATH") : "";
  setenv("PATH", (root / "bin").c_str(), 1);
  std::atomic<size_t> progress{0};
  auto checks = checkLibraryReadiness("covers", cancel, &progress);
  assert(checks.size() == 9 && progress == checks.size());
  assert(checks.front().required);
  assert(checks[6].state == ReadinessState::Ready &&
         checks[6].detail.find("7zz") != std::string::npos);
  assert(checks[8].automaticInstall);
  assert(checks[8].detail.find("fixture_libretro.so") != std::string::npos);
  assert(checks[8].detail.find("disksys.rom") != std::string::npos);
  assert(checks[8].detail.find("Misc BIOS/prod.keys") != std::string::npos);
  std::ofstream("Misc BIOS/disksys.rom");
  assert(missingSystemFiles("disksys.rom", "Misc BIOS").size() == 1);
  std::ofstream("Misc BIOS/disksys.rom") << "fixture bios";
  assert(missingSystemFiles("disksys.rom", "Misc BIOS").empty());
  fs::create_directory("Misc BIOS/bios_CD_U.bin");
  assert(
      missingSystemFiles("bios_CD_U.bin|bios_CD_E.bin", "Misc BIOS").size() ==
      1);
  std::ofstream("Misc BIOS/bios_CD_E.bin") << "fixture bios";
  assert(
      missingSystemFiles("bios_CD_U.bin|bios_CD_E.bin", "Misc BIOS").empty());
  fs::create_directories("third_party/libretro");
  std::ofstream("third_party/libretro/fixture_libretro.so", std::ios::binary)
      << "\177ELFfixture";
  checks = checkLibraryReadiness("covers", cancel);
  assert(!checks[8].automaticInstall);
  assert(
      checks[8].detail.find("Famicom Disk System: required files readable") !=
      std::string::npos);
  fs::create_directories("Misc BIOS/Firmware 1.0.0");
  fs::create_directories("Misc BIOS/Firmware 2.0.0");
  for (const char *name :
       {"Firmware 99.0.0.backup", "Firmware -1.0.0",
        "Firmware 999999999999.0.0", "Firmware 3.0.0.1", "Firmware 3.0"}) {
    fs::create_directory(fs::path("Misc BIOS") / name);
  }
  assert(newestSwitchFirmwareDirectory(error) ==
             fs::path("Misc BIOS/Firmware 2.0.0") &&
         error.empty());
  std::ofstream("Misc BIOS/Firmware 1.0.0/fixture.nca") << "older firmware";
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks[8].detail.find("MISSING: readable .nca files in the newest") !=
         std::string::npos);
  std::ofstream("Misc BIOS/Firmware 2.0.0/fixture.nca") << "newer firmware";
  checks = checkLibraryReadiness("covers", cancel);
  assert(
      checks[8].detail.find("Firmware source .nca files found in the newest") !=
      std::string::npos);
  fs::create_directories("Misc BIOS/Firmware 10.0.0");
  assert(newestSwitchFirmwareDirectory(error) ==
             fs::path("Misc BIOS/Firmware 10.0.0") &&
         error.empty());
  std::ofstream("bin/lichii") << "#!/bin/sh\nexit 99\n";
  fs::permissions("bin/lichii", fs::perms::owner_all);
  setenv("OMNICON_SWITCH2_LAUNCHER", (root / "bin/lichii").c_str(), 1);
  const fs::path lichiiProfile = root / ".local/share/lichii";
  fs::create_directories(lichiiProfile / "config");
  fs::create_directories(lichiiProfile / "keys");
  fs::create_directories(lichiiProfile / "nand/system/Contents/registered");
  std::ofstream(lichiiProfile / "nand/system/Contents/registered/old.nca")
      << "old default firmware";
  std::ofstream(lichiiProfile / "config/qt-config.ini")
      << "[Data%20Storage]\nnand_directory\\default=false\nnand_directory="
      << (root / "custom-nand").string() << "\n";
  std::atomic<size_t> modernProgress{0};
  auto modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2,
                                             SystemType::NintendoSwitch2,
                                             SystemType::ItchStore},
                                            cancel, &modernProgress);
  assert(modern.size() == 1 && modernProgress == 1);
  assert(modern[0].state == ReadinessState::NeedsSetup &&
         modern[0].detail.find("prod.keys") != std::string::npos &&
         modern[0].detail.find("custom-nand") != std::string::npos);
  std::ofstream(lichiiProfile / "keys/prod.keys") << "fixture keys";
  const auto content =
      root / "custom-nand/system/Contents/registered/title.nca/00";
  fs::create_directories(content.parent_path());
  std::ofstream(content).close();
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2}, cancel);
  assert(modern[0].state == ReadinessState::NeedsSetup);
  std::ofstream(content) << "installed content";
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2}, cancel);
  assert(modern[0].state == ReadinessState::Ready &&
         modern[0].detail.find(content.string()) != std::string::npos);
  std::ofstream(lichiiProfile / "config/qt-config.ini")
      << "[Data%20Storage]\nnand_directory\\default=true\n"
         "nand_directory=/absent-stale-custom-path\n";
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2}, cancel);
  assert(modern[0].state == ReadinessState::Ready &&
         modern[0].detail.find("old.nca") != std::string::npos);
  std::ofstream("bin/wslpath") << "#!/bin/sh\n[ \"$1\" = -u ] && [ \"$2\" = "
                                  "C:/fixture/nand ] || exit 7\n"
                                  "printf '%s' \"$HOME/windows-nand\"\n";
  fs::permissions("bin/wslpath", fs::perms::owner_all);
  fs::create_directories("windows-nand/system/Contents/registered");
  std::ofstream("windows-nand/system/Contents/registered/fixture.nca")
      << "windows profile content";
  std::ofstream(lichiiProfile / "config/qt-config.ini")
      << "[Data%20Storage]\nnand_directory\\default=false\n"
         "nand_directory=C:/fixture/nand\n";
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2}, cancel);
  assert(modern[0].state == ReadinessState::Ready &&
         modern[0].detail.find("windows-nand") != std::string::npos);
  std::ofstream("bin/shadPS4") << "#!/bin/sh\nexit 99\n";
  fs::permissions("bin/shadPS4", fs::perms::owner_all);
  unsetenv("OMNICON_PS4_LAUNCHER");
  modern = checkModernConsoleReadiness({SystemType::PS4}, cancel);
  assert(modern[0].state == ReadinessState::NotChecked);
  setenv("OMNICON_PS4_LAUNCHER", (root / "absent-shadPS4").c_str(), 1);
  modern = checkModernConsoleReadiness({SystemType::PS4}, cancel);
  assert(modern[0].state == ReadinessState::NeedsSetup &&
         modern[0].detail.find("OMNICON_PS4_LAUNCHER") != std::string::npos);
  std::ofstream("bin/rpcs3") << "#!/bin/sh\nexit 99\n";
  fs::permissions("bin/rpcs3", fs::perms::owner_all);
  setenv("OMNICON_PS3_BIN", (root / "bin/rpcs3").c_str(), 1);
  fs::create_directories(".config/rpcs3/dev_flash/sys/external");
  std::ofstream(".config/rpcs3/dev_flash/sys/external/liblv2.sprx")
      << "wrong default firmware";
  std::ofstream(".config/rpcs3/vfs.yml")
      << "/dev_flash/: $(EmulatorDir)custom_flash/\n";
  modern = checkModernConsoleReadiness({SystemType::PS3}, cancel);
  assert(modern[0].state == ReadinessState::NeedsSetup &&
         modern[0].detail.find("custom_flash") != std::string::npos);
  fs::create_directories(".config/rpcs3/custom_flash/sys/external");
  std::ofstream(".config/rpcs3/custom_flash/sys/external/liblv2.sprx")
      << "installed module";
  modern = checkModernConsoleReadiness({SystemType::PS3}, cancel);
  assert(modern[0].state == ReadinessState::Ready);
  cancel = true;
  assert(checkModernConsoleReadiness({SystemType::PS4}, cancel).empty());
  cancel = false;
  setenv("PATH", oldPath.c_str(), 1);
  std::ofstream("scripts/install_deps.sh")
      << "echo fixture-install-error\nexit 7\n";
  std::string installLog;
  const pid_t installer = startDependencyInstall(installLog, error);
  assert(installer > 0);
  int status;
  assert(waitpid(installer, &status, 0) == installer);
  assert(WIFEXITED(status) && WEXITSTATUS(status) == 7);
  std::ifstream log(installLog);
  std::string line;
  std::getline(log, line);
  assert(line == "fixture-install-error");
  assert((fs::status(installLog).permissions() &
          (fs::perms::group_all | fs::perms::others_all)) == fs::perms::none);
  assert(!checks.empty() && checks.front().state == ReadinessState::Ready);
  assert(!fs::exists("covers"));
  for (const auto &entry : fs::directory_iterator("saves"))
    assert(entry.path().filename().string().find(".omnicon_write_probe_") != 0);
  fs::remove("saves");
  std::ofstream("saves") << "not a directory";
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup);
  assert(checks.front().detail.find("not a directory") != std::string::npos);
  cancel = true;
  assert(checkLibraryReadiness("covers", cancel).empty());

  const std::string safe = redactShellDiagnostics(
      "Authorization: Bearer secret-one\nAuthorization: Basic secret-two\n"
      "access_token=secret-three&refresh_token=secret-four\n"
      "\"password\": \"secret five\"\nORACLE_APP_PASSWORD='secret six'\n"
      "api_key=secret-seven; client_secret=secret-eight\n"
      "\"Authorization\": \"Bearer secret-eleven\"\n"
      "OMNICON_API_TOKEN=secret-twelve\n"
      "https://user:secret-nine@example.test/path?code=secret-ten&game=123");
  for (const char *secret :
       {"secret-one", "secret-two", "secret-three", "secret-four",
        "secret five", "secret six", "secret-seven", "secret-eight",
        "secret-nine", "secret-ten", "secret-eleven", "secret-twelve"})
    assert(safe.find(secret) == std::string::npos);
  assert(safe.find("game=123") != std::string::npos);
  assert(redactShellDiagnostics("HTTP status 404; Download failed.") ==
         "HTTP status 404; Download failed.");

  QueuedDownload retry;
  retry.url = "https://example.test/affected.nes";
  retry.name = "Affected game";
  std::string longMessage = "Download failed: access_token=private-value\n";
  for (int i = 0; i < 100; ++i)
    longMessage += "Full details line " + std::to_string(i) + "\n";
  postShellMessage(longMessage, retry);
  auto history = shellNotificationHistory();
  const uint64_t id = history.front().id;
  assert(history.front().message.find("Full details line 99") !=
         std::string::npos);
  assert(history.front().message.find("private-value") == std::string::npos);
  assert(history.front().retryDownload->url == retry.url);
  std::this_thread::sleep_for(std::chrono::milliseconds(8100));
  std::string message;
  assert(!currentShellMessage(message));
  history = shellNotificationHistory();
  assert(history.front().id == id && history.front().retryDownload);
  for (int i = 0; i < 110; ++i)
    postShellMessage("Message " + std::to_string(i));
  history = shellNotificationHistory();
  assert(history.size() == 100);
  assert(history.front().message == "Message 109");
  assert(history.back().message == "Message 10");
}
