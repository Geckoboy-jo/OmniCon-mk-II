#include "../source/LibraryReadiness.cpp"
#include "ShellMessage.hpp"
#include "SystemFileRequirements.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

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
      << "system_directory = \"Misc BIOS\"\n"
         "savefile_directory = \":/ra-saves\"\n"
         "savestate_directory = \"~/ra-states\"\n";
  assert(retroArchConfiguredDirectory("savefile_directory", error) ==
             root / ".config/retroarch/ra-saves" &&
         error.empty());
  fs::create_directories(".config/retroarch/ra-saves");
  fs::create_directories("ra-states");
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
  const auto contents = [](const fs::path &path) {
    std::ifstream input(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(input),
                       std::istreambuf_iterator<char>());
  };
  const fs::path settings = "saves/download_settings.json";
  const std::string settingsBefore = "{\"favorites\":[\"keep-this-game\"]}";
  std::ofstream(settings) << settingsBefore;
  fs::permissions(settings, fs::perms::owner_read);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup &&
         checks.front().detail.find("Read-only file: " + settings.string()) !=
             std::string::npos);
  assert(contents(settings) == settingsBefore &&
         fs::status(settings).permissions() == fs::perms::owner_read);
  fs::permissions(settings, fs::perms::owner_all);
  fs::remove(settings);

  const fs::path database = "saves/saves.db";
  const std::string databaseBefore =
      std::string("SAVM\1", 5) + std::string(8, '\0');
  std::ofstream(database, std::ios::binary) << databaseBefore;
  fs::permissions(database, fs::perms::owner_read);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NotChecked &&
         checks.front().detail.find("Linux atomic replacement may work") !=
             std::string::npos);
  assert(contents(database) == databaseBefore &&
         fs::status(database).permissions() == fs::perms::owner_read);
  fs::permissions(database, fs::perms::owner_all);
  const auto staging = database.string() + ".tmp." + std::to_string(getpid());
  fs::create_directory(staging);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup &&
         checks.front().detail.find(staging) != std::string::npos);
  assert(contents(database) == databaseBefore);
  fs::remove(staging);
  fs::remove(database);
  std::ofstream("linked-saves.db", std::ios::binary) << databaseBefore;
  fs::create_symlink(root / "linked-saves.db", database);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NotChecked &&
         checks.front().detail.find("Atomic saving replaces the link") !=
             std::string::npos);
  assert(fs::is_symlink(database) &&
         contents("linked-saves.db") == databaseBefore);
  fs::remove(database);
  fs::remove("linked-saves.db");

  fs::create_symlink(root / "absent-map", "saves/downloaded.json");
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup &&
         checks.front().detail.find("saves/downloaded.json") !=
             std::string::npos);
  fs::remove("saves/downloaded.json");
  assert(mkfifo("saves/download_queue.json", 0600) == 0);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup &&
         checks.front().detail.find("saves/download_queue.json") !=
             std::string::npos);
  fs::remove("saves/download_queue.json");

  const fs::path native = "third_party/libretro/save";
  fs::create_directories(native);
  const fs::path nativeSave = native / "keep.sav";
  std::ofstream(nativeSave) << "native-save-must-not-change";
  fs::permissions(nativeSave, fs::perms::owner_write);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup &&
         checks.front().detail.find("No read permission bits") !=
             std::string::npos);
  fs::permissions(nativeSave, fs::perms::owner_read);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup &&
         checks.front().detail.find(nativeSave.string()) != std::string::npos);
  assert(contents(nativeSave) == "native-save-must-not-change");
  fs::permissions(nativeSave, fs::perms::owner_all);
  fs::remove(nativeSave);
  fs::create_directory("external-native");
  fs::permissions("external-native",
                  fs::perms::owner_read | fs::perms::owner_exec);
  fs::create_directory_symlink(root / "external-native", native / "linked");
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NotChecked &&
         checks.front().detail.find("Linked save directory not scanned") !=
             std::string::npos);
  fs::remove(native / "linked");
  fs::remove("external-native");
  for (int i = 0; i < 1025; ++i)
    std::ofstream(native / (std::to_string(i) + ".sav")) << "fixture";
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NotChecked &&
         checks.front().detail.find("stopped after 1024 entries") !=
             std::string::npos);
  for (int i = 0; i < 1025; ++i)
    fs::remove(native / (std::to_string(i) + ".sav"));
  fs::remove(native);

  const auto directoryPermissions = fs::status("saves").permissions();
  fs::permissions("saves", fs::perms::owner_read | fs::perms::owner_exec);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup);
  fs::permissions("saves", directoryPermissions);
  fs::rename("saves", "preserved-saves");
  fs::create_directory_symlink(root / "absent-save-directory", "saves");
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup &&
         checks.front().detail.find("Broken directory symlink") !=
             std::string::npos);
  fs::remove("saves");
  fs::rename("preserved-saves", "saves");
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::Ready);
  const fs::path retroSave = ".config/retroarch/ra-saves/preserved.srm";
  std::ofstream(retroSave) << "retroarch-save-must-not-change";
  fs::permissions(retroSave, fs::perms::owner_read);
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NeedsSetup &&
         checks.front().detail.find("preserved.srm") != std::string::npos);
  assert(contents(retroSave) == "retroarch-save-must-not-change" &&
         fs::status(retroSave).permissions() == fs::perms::owner_read);
  fs::permissions(retroSave, fs::perms::owner_all);
  fs::remove(retroSave);
  std::ofstream(".config/retroarch/retroarch.cfg", std::ios::app)
      << "savestate_directory = default\n";
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::NotChecked &&
         checks.front().detail.find(
             "No explicit RetroArch savestate_directory") != std::string::npos);
  std::ofstream(".config/retroarch/retroarch.cfg", std::ios::app)
      << "savestate_directory = \"~/ra-states\"\n";
  checks = checkLibraryReadiness("covers", cancel);
  assert(checks.front().state == ReadinessState::Ready);
  for (const auto &entry : fs::directory_iterator("saves"))
    assert(entry.path().filename().string().find(".omnicon_write_probe_") != 0);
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
  assert(modern.size() == 2 && modernProgress == 2);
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
  const fs::path lichiiSave = root / "custom-saves/keep/main";
  fs::create_directories(lichiiSave.parent_path());
  std::ofstream(lichiiSave) << "keep-the-existing-kirby-save";
  std::ofstream(lichiiProfile / "config/qt-config.ini", std::ios::app)
      << "save_directory\\default=false\nsave_directory="
      << lichiiSave.parent_path().parent_path().string() << "\n";
  fs::permissions(lichiiSave, fs::perms::owner_read);
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2}, cancel);
  assert(modern[0].state == ReadinessState::Ready &&
         modern[1].state == ReadinessState::NeedsSetup &&
         modern[1].detail.find(lichiiSave.string()) != std::string::npos);
  assert(contents(lichiiSave) == "keep-the-existing-kirby-save" &&
         fs::status(lichiiSave).permissions() == fs::perms::owner_read);
  fs::permissions(lichiiSave, fs::perms::owner_all);
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2}, cancel);
  assert(modern[1].state == ReadinessState::Ready);
  std::ofstream(lichiiProfile / "config/qt-config.ini", std::ios::app)
      << "save_directory=\n";
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2}, cancel);
  assert(modern[1].state == ReadinessState::NotChecked &&
         modern[1].detail.find("is empty") != std::string::npos);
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
  assert(modern[1].state == ReadinessState::Ready &&
         modern[1].detail.find("windows-nand/user/save") != std::string::npos);
  const fs::path portable = root / "bin/user";
  fs::create_directories(portable / "config");
  std::ofstream(portable / "config/qt-config.ini")
      << "[Data%20Storage]\nnand_directory\\default=true\n"
         "save_directory\\default=true\n";
  fs::create_directories(portable / "nand/user/save");
  std::ofstream(portable / "nand/user/save/keep") << "portable-save";
  fs::permissions(portable / "nand/user/save/keep", fs::perms::owner_read);
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch2}, cancel);
  assert(modern[1].state == ReadinessState::NeedsSetup &&
         modern[1].detail.find((portable / "nand/user/save/keep").string()) !=
             std::string::npos);
  std::ofstream("bin/Ryubing") << "#!/bin/sh\nexit 99\n";
  fs::permissions("bin/Ryubing", fs::perms::owner_all);
  setenv("OMNICON_SWITCH_LAUNCHER", (root / "bin/Ryubing").c_str(), 1);
  fs::create_directories(".config/Ryujinx/bis/user/save");
  std::ofstream(".config/Ryujinx/bis/user/save/keep") << "native-ryubing-save";
  fs::permissions(".config/Ryujinx/bis/user/save/keep", fs::perms::owner_read);
  modern = checkModernConsoleReadiness({SystemType::NintendoSwitch}, cancel);
  assert(modern[1].state == ReadinessState::NeedsSetup &&
         modern[1].detail.find("Ryujinx/bis/user/save/keep") !=
             std::string::npos);
  std::ofstream("bin/shadPS4") << "#!/bin/sh\nexit 99\n";
  fs::permissions("bin/shadPS4", fs::perms::owner_all);
  unsetenv("OMNICON_PS4_LAUNCHER");
  modern = checkModernConsoleReadiness({SystemType::PS4}, cancel);
  assert(modern[0].state == ReadinessState::NotChecked);
  assert(modern[1].state == ReadinessState::NotChecked &&
         modern[1].detail.find("not supported") != std::string::npos);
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
  std::ofstream(".config/rpcs3/vfs.yml", std::ios::app)
      << "/dev_hdd0/: $(EmulatorDir)custom_hdd/\n";
  const fs::path ps3Save =
      ".config/rpcs3/custom_hdd/home/00000001/savedata/keep/PARAM.SFO";
  fs::create_directories(ps3Save.parent_path());
  std::ofstream(ps3Save) << "keep-rpcs3-save";
  fs::permissions(ps3Save, fs::perms::owner_read);
  modern = checkModernConsoleReadiness({SystemType::PS3}, cancel);
  assert(modern[1].state == ReadinessState::NeedsSetup &&
         modern[1].detail.find(ps3Save.string()) != std::string::npos);
  assert(contents(ps3Save) == "keep-rpcs3-save");
  fs::permissions(ps3Save, fs::perms::owner_all);
  fs::create_directories(".config/rpcs3/custom_hdd/game");
  std::ofstream(".config/rpcs3/custom_hdd/game/cache")
      << "do-not-scan-game-cache";
  fs::permissions(".config/rpcs3/custom_hdd/game/cache", fs::perms::owner_read);
  modern = checkModernConsoleReadiness({SystemType::PS3}, cancel);
  assert(modern[1].state == ReadinessState::Ready);
  std::ofstream(".config/rpcs3/vfs.yml", std::ios::app)
      << "/dev_hdd0/: $(Unsupported)/saves\n";
  modern = checkModernConsoleReadiness({SystemType::PS3}, cancel);
  assert(modern[1].state == ReadinessState::NotChecked &&
         modern[1].detail.find("cannot be resolved") != std::string::npos);
  const fs::path pcsx2 = root / ".config/PCSX2";
  fs::create_directories(pcsx2 / "inis");
  fs::create_directories(pcsx2 / "custom-cards");
  fs::create_directories(pcsx2 / "custom-states");
  std::ofstream(pcsx2 / "inis/PCSX2.ini")
      << "[Folders]\nMemoryCards=custom-cards\nSavestates=custom-states\n"
         "[MemoryCards]\nSlot1_Enable=true\nSlot1_Filename=keep.ps2\n"
         "Slot2_Enable=false\nSlot2_Filename=disabled.ps2\n";
  const auto card = pcsx2 / "custom-cards/keep.ps2";
  std::ofstream(card) << "preserve-pcsx2-card";
  std::ofstream(pcsx2 / "custom-cards/disabled.ps2") << "disabled-card";
  fs::permissions(pcsx2 / "custom-cards/disabled.ps2", fs::perms::owner_read);
  const modern_console::Launcher pcsx2Launcher{
      "pcsx2", "PS2", "https://pcsx2.net/docs/category/setup/"};
  auto saves = standaloneSaveCheck(SystemType::PS2, pcsx2Launcher,
                                   "/fixture/pcsx2", cancel);
  assert(saves.state == ReadinessState::Ready &&
         saves.detail.find("custom-states") != std::string::npos);
  fs::permissions(card, fs::perms::owner_read);
  saves = standaloneSaveCheck(SystemType::PS2, pcsx2Launcher, "/fixture/pcsx2",
                              cancel);
  assert(saves.state == ReadinessState::NeedsSetup &&
         saves.detail.find(card.string()) != std::string::npos);
  assert(contents(card) == "preserve-pcsx2-card" &&
         fs::status(card).permissions() == fs::perms::owner_read);
  fs::permissions(card, fs::perms::owner_all);
  std::ofstream(pcsx2 / "inis/PCSX2.ini", std::ios::app)
      << "Slot3_Enable=true\nSlot3_Filename=folder.ps2\n";
  fs::create_directories(pcsx2 / "custom-cards/folder.ps2");
  const auto folderCard = pcsx2 / "custom-cards/folder.ps2/data";
  std::ofstream(folderCard) << "folder-card-save";
  fs::permissions(folderCard, fs::perms::owner_read);
  saves = standaloneSaveCheck(SystemType::PS2, pcsx2Launcher, "/fixture/pcsx2",
                              cancel);
  assert(saves.state == ReadinessState::NeedsSetup &&
         saves.detail.find(folderCard.string()) != std::string::npos &&
         contents(folderCard) == "folder-card-save");
  const modern_console::Launcher customWrapper{
      "custom-launch", "Switch / Ryubing", "https://example.test"};
  saves = standaloneSaveCheck(SystemType::NintendoSwitch, customWrapper,
                              "/fixture/custom-launch", cancel);
  assert(saves.state == ReadinessState::NotChecked &&
         saves.detail.find("cannot be resolved") != std::string::npos);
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
  postShellMessage("Launcher failure: password=private-launcher-value",
                   SystemType::PS4);
  const auto launcherId = shellNotificationHistory().front().id;
  postShellMessage("Provider failure: password=private-provider-value",
                   ShellRecoveryAction::ItchAccount);
  const auto providerId = shellNotificationHistory().front().id;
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
  assert(history[1].id == providerId &&
         history[1].recoveryAction == ShellRecoveryAction::ItchAccount &&
         !history[1].retryDownload &&
         history[1].message.find("private-provider-value") ==
             std::string::npos);
  assert(history[2].id == launcherId &&
         history[2].launcherSetup == SystemType::PS4 &&
         !history[2].recoveryAction && !history[2].retryDownload &&
         history[2].message.find("private-launcher-value") ==
             std::string::npos);
  for (int i = 0; i < 110; ++i)
    postShellMessage("Message " + std::to_string(i));
  history = shellNotificationHistory();
  assert(history.size() == 100);
  assert(history.front().message == "Message 109");
  assert(history.back().message == "Message 10");
}
