#include "RetroArchConsoleLauncher.hpp"
#include "ShellMessage.hpp"
#include "top.hpp"

#include <cstring>
#include <cctype>
#include <sstream>

namespace fs = std::filesystem;

namespace {
std::atomic<pid_t> g_lastGamePid{-1};
thread_local const RetroArchNetplaySession *g_retroArchNetplaySession =
    nullptr;

int makeSwappedControllerConfig(const fs::path &path) {
  std::ifstream input(path);
  if (!input) {
    std::cerr << "[NES] Cannot read controller configuration: " << path << "\n";
    return -1;
  }
  std::ostringstream result;
  std::string line;
  while (std::getline(input, line)) {
    const auto start = line.find_first_not_of(" \t");
    const auto end = line.find_first_of(" \t=", start);
    if (start != std::string::npos && end != std::string::npos) {
      const std::string key = line.substr(start, end - start);
      const std::string prefix = "input_player";
      if (key.compare(0, prefix.size(), prefix) == 0) {
        const auto separator = key.find('_', prefix.size());
        if (separator != std::string::npos && separator > prefix.size() &&
            key.find_first_not_of("0123456789", prefix.size()) == separator) {
          const std::string suffix = key.substr(separator);
          if (suffix == "_a_btn" || suffix == "_a_axis")
            line[start + separator + 1] = 'b';
          else if (suffix == "_b_btn" || suffix == "_b_axis")
            line[start + separator + 1] = 'a';
        }
      }
    }
    result << line << '\n';
  }
  if (input.bad()) {
    std::cerr << "[NES] Cannot read controller configuration: " << path << "\n";
    return -1;
  }
  char name[] = "/tmp/omnicon_nes_controls_XXXXXX";
  const int fd = mkstemp(name);
  if (fd < 0) {
    std::cerr << "[NES] Cannot create controller override: "
              << std::strerror(errno) << "\n";
    return -1;
  }
  if (unlink(name) != 0) {
    std::cerr << "[NES] Cannot unlink controller override: "
              << std::strerror(errno) << "\n";
    close(fd);
    return -1;
  }
  const std::string contents = result.str();
  size_t offset = 0;
  while (offset < contents.size()) {
    const ssize_t count =
        write(fd, contents.data() + offset, contents.size() - offset);
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0) {
      std::cerr << "[NES] Cannot write controller override: "
                << std::strerror(errno) << "\n";
      close(fd);
      return -1;
    }
    offset += static_cast<size_t>(count);
  }
  return fd;
}
} // namespace

RetroArchNetplaySessionScope::RetroArchNetplaySessionScope(
    const RetroArchNetplaySession *session) noexcept
    : previous_(g_retroArchNetplaySession) {
  g_retroArchNetplaySession = session;
}

RetroArchNetplaySessionScope::~RetroArchNetplaySessionScope() {
  g_retroArchNetplaySession = previous_;
}

const RetroArchNetplaySession *
RetroArchNetplaySessionScope::current() noexcept {
  return g_retroArchNetplaySession;
}

bool parseRetroArchNetplayAddress(const std::string &input,
                                  std::string &address, uint16_t &port) {
  if (input.empty() ||
      input.find_first_of(" \t\r\n/\\") != std::string::npos)
    return false;

  std::string host;
  std::string portText;
  if (input.front() == '[') {
    const size_t close = input.find(']');
    if (close == std::string::npos || close == 1)
      return false;
    host = input.substr(1, close - 1);
    if (close + 1 < input.size()) {
      if (input[close + 1] != ':')
        return false;
      portText = input.substr(close + 2);
    }
  } else {
    const size_t firstColon = input.find(':');
    const size_t lastColon = input.rfind(':');
    if (firstColon != std::string::npos && firstColon == lastColon) {
      host = input.substr(0, firstColon);
      portText = input.substr(firstColon + 1);
    } else if (firstColon != std::string::npos) {
      return false;
    } else {
      host = input;
    }
  }

  if (host.empty())
    return false;
  for (const unsigned char ch : host)
    if (!(std::isalnum(ch) || ch == '.' || ch == '-' || ch == ':' ||
          ch == '%'))
      return false;

  uint16_t parsedPort = 55435;
  if (!portText.empty()) {
    unsigned value = 0;
    for (const unsigned char ch : portText) {
      if (!std::isdigit(ch))
        return false;
      if (value > 6553 || (value == 6553 && ch > '5'))
        return false;
      value = value * 10 + static_cast<unsigned>(ch - '0');
    }
    if (value == 0)
      return false;
    parsedPort = static_cast<uint16_t>(value);
  } else if (input.back() == ':' || input.back() == ']') {
    if (input.back() == ':')
      return false;
  }

  address = std::move(host);
  port = parsedPort;
  return true;
}

void appendRetroArchNetplayArguments(
    std::vector<std::string> &arguments,
    const RetroArchNetplaySession &session) {
  if (session.mode == RetroArchNetplayMode::Host)
    arguments.push_back("--host");
  else {
    arguments.push_back("--connect");
    arguments.push_back(session.address);
  }
  arguments.push_back("--port");
  arguments.push_back(std::to_string(session.port));
}

bool supportsRetroArchNetplay(SystemType system) {
  switch (system) {
  case SystemType::NES:
  case SystemType::SNES:
  case SystemType::GameBoy:
  case SystemType::GameBoyColor:
  case SystemType::GBA:
  case SystemType::NDS:
  case SystemType::N64:
  case SystemType::Atari2600:
  case SystemType::SegaGenesis:
  case SystemType::Dreamcast:
  case SystemType::SegaMasterSystem:
  case SystemType::GameGear:
  case SystemType::SegaSaturn:
  case SystemType::PS1:
  case SystemType::Atari7800:
  case SystemType::AtariLynx:
  case SystemType::AtariJaguar:
  case SystemType::PCEngine:
  case SystemType::ColecoVision:
  case SystemType::Intellivision:
  case SystemType::VirtualBoy:
  case SystemType::PokemonMini:
  case SystemType::FamicomDiskSystem:
  case SystemType::GameAndWatch:
  case SystemType::Satellaview:
  case SystemType::AtariXEGS:
  case SystemType::SegaCD:
  case SystemType::Sega32X:
  case SystemType::SegaPico:
  case SystemType::SG1000:
  case SystemType::NeoGeoAES:
  case SystemType::NeoGeoMVS:
  case SystemType::NeoGeoCD:
  case SystemType::NeoGeoPocket:
  case SystemType::NeoGeoPocketColor:
  case SystemType::PCFX:
  case SystemType::SuperGrafx:
  case SystemType::PCEngineCD:
  case SystemType::Panasonic3DO:
  case SystemType::AmigaCD32:
  case SystemType::WonderSwan:
  case SystemType::WonderswanColor:
  case SystemType::SwanCrystal:
  case SystemType::FairchildChannelF:
  case SystemType::Vectrex:
  case SystemType::WataraSupervision:
  case SystemType::Atomiswave:
  case SystemType::Naomi:
  case SystemType::Naomi2:
  case SystemType::CPS1:
  case SystemType::CPS2:
  case SystemType::CPS3:
  case SystemType::IGS_PGM:
  case SystemType::SegaSystem16:
  case SystemType::SegaSystem32:
  case SystemType::SegaModel3:
  case SystemType::Arcade:
    return true;
  default:
    return false;
  }
}

std::optional<FreeOnlineServiceGuide>
freeOnlineServiceGuide(SystemType system) {
  switch (system) {
  case SystemType::ThreeDS:
  case SystemType::WiiU:
    return FreeOnlineServiceGuide{"Pretendo Network",
                                  "https://pretendo.network/docs/install"};
  case SystemType::Xbox:
    return FreeOnlineServiceGuide{"Insignia",
                                  "https://insignia.live/"};
  case SystemType::PS2:
  case SystemType::PSP:
  case SystemType::Xbox360:
    return FreeOnlineServiceGuide{"XLink Kai",
                                  "https://www.teamxlink.co.uk/wiki"};
  case SystemType::PS3:
    return FreeOnlineServiceGuide{
        "RPCN",
        "https://wiki.rpcs3.net/index.php?title=Help:Netplay"};
  case SystemType::Wii:
    return FreeOnlineServiceGuide{"Wiimmfi",
                                  "https://wiimmfi.de/patcher"};
  case SystemType::GameCube:
    return FreeOnlineServiceGuide{
        "Dolphin Netplay",
        "https://dolphin-emu.org/docs/guides/netplay-guide/"};
  default:
    return std::nullopt;
  }
}

pid_t lastLaunchedGamePid() { return g_lastGamePid.load(); }
void setLastLaunchedGamePid(pid_t pid) { g_lastGamePid.store(pid); }

static bool launchExternalChecked(const std::vector<std::string> &args,
                                  const std::string &workingDirectory = {},
                                  int inheritedFd = -1) {
  if (args.empty())
    return false;

  int statusPipe[2] = {};
  if (pipe(statusPipe) != 0) {
    std::cerr << "[ConsoleLauncher] Could not create launcher status pipe.\n";
    return false;
  }
  fcntl(statusPipe[1], F_SETFD, fcntl(statusPipe[1], F_GETFD) | FD_CLOEXEC);

  const pid_t pid = fork();
  if (pid < 0) {
    close(statusPipe[0]);
    close(statusPipe[1]);
    std::cerr << "[ConsoleLauncher] Could not fork external launcher.\n";
    return false;
  }
  if (pid == 0) {
    close(statusPipe[0]);
    setsid();
    if (!workingDirectory.empty() && chdir(workingDirectory.c_str()) != 0) {
      const int error = errno;
      (void)!write(statusPipe[1], &error, sizeof(error));
      _exit(127);
    }
    if (inheritedFd >= 0) {
      const int flags = fcntl(inheritedFd, F_GETFD);
      if (flags < 0 || fcntl(inheritedFd, F_SETFD, flags & ~FD_CLOEXEC) < 0) {
        const int error = errno;
        (void)!write(statusPipe[1], &error, sizeof(error));
        _exit(127);
      }
    }
    std::vector<char *> argv;
    argv.reserve(args.size() + 1);
    for (const auto &arg : args)
      argv.push_back(const_cast<char *>(arg.c_str()));
    argv.push_back(nullptr);
    execvp(argv[0], argv.data());
    const int error = errno;
    (void)!write(statusPipe[1], &error, sizeof(error));
    _exit(127);
  }

  close(statusPipe[1]);
  int error = 0;
  const ssize_t bytesRead = read(statusPipe[0], &error, sizeof(error));
  close(statusPipe[0]);
  if (bytesRead == sizeof(error)) {
    waitpid(pid, nullptr, 0);
    std::cerr << "[ConsoleLauncher] Could not start " << args.front() << ": "
              << std::strerror(error) << "\n";
    return false;
  }
  setLastLaunchedGamePid(pid);
  return true;
}

bool ConsoleLauncher::launchExternalApplication(
    const std::string &launcher, const std::vector<std::string> &arguments,
    const std::string &workingDirectory) {
  std::vector<std::string> args;
  args.reserve(arguments.size() + 1);
  args.push_back(launcher);
  args.insert(args.end(), arguments.begin(), arguments.end());
  return launchExternalChecked(args, workingDirectory);
}

bool ConsoleLauncher::launchExternalApplicationWithFd(
    const std::string &launcher, const std::vector<std::string> &arguments,
    int inheritedFd) {
  std::vector<std::string> args;
  args.reserve(arguments.size() + 1);
  args.push_back(launcher);
  args.insert(args.end(), arguments.begin(), arguments.end());
  return launchExternalChecked(args, {}, inheritedFd);
}

bool RetroArchConsoleLauncher::launchRetroArchWithSystemFiles(
    const std::string &systemName, const char *coreEnvironmentVariable,
    const char *defaultCore, const std::string &contentPath,
    const char *requiredFiles, const std::string &additionalConfig) {
  configureGpuEnvironment();
  if (requiredFiles && *requiredFiles) {
    std::string error;
    const fs::path directory = retroArchSystemDirectory(error);
    if (!error.empty()) {
      postShellMessage(systemName + ": " + error);
      std::cerr << "[" << systemName << "] " << error << "\n";
    } else
      for (const auto &entry : missingSystemFiles(requiredFiles, directory)) {
        std::cerr << "[" << systemName << "] Missing system file: " << entry
                  << " (looked in " << directory
                  << ")."
                     " The game may not start without it.\n";
        postShellMessage(systemName + ": missing BIOS/system file " + entry +
                         " (put it in " + directory.string() +
                         "). The game may not start.");
      }
  }
  return launchRetroArch(systemName, coreEnvironmentVariable, defaultCore,
                         contentPath, additionalConfig);
}
void RetroArchConsoleLauncher::configureGpuEnvironment() {
  unsetenv("LIBGL_ALWAYS_SOFTWARE");
  unsetenv("MESA_LOADER_DRIVER_OVERRIDE");
  unsetenv("GALLIUM_DRIVER");

  // Do not hardcode VK_ICD_FILENAMES unless GPU selection is intentional.
  unsetenv("VK_ICD_FILENAMES");
}
bool RetroArchConsoleLauncher::launchRetroArch(
    const std::string &systemName, const char *coreEnvironmentVariable,
    const char *defaultCore, const std::string &contentPath,
    const std::string &additionalConfig, bool swapControllerAB) {
  // Some in-process emulator backends (e.g. GameCube/3DS) set
  // LIBGL_ALWAYS_SOFTWARE=1 for their own software GL context. That variable
  // leaks into the RetroArch child process and forces llvmpipe software
  // rendering (~16 FPS) even on real GPUs. Clear it for every RetroArch
  // launch, not just the ones that go through launchRetroArchWithSystemFiles.
  configureGpuEnvironment();

  const char *configuredCore = std::getenv(coreEnvironmentVariable);
  const std::string core =
      configuredCore && *configuredCore
          ? configuredCore
          : (fs::path("third_party/libretro") / defaultCore).string();
  if (!fs::exists(core)) {
    std::cerr << "[" << systemName << "] RetroArch core not found: " << core
              << "\n"
              << "Set " << coreEnvironmentVariable
              << " to the core's full path.\n";
    postShellMessage(systemName + ": libretro core not found (" +
                     fs::path(core).filename().string() +
                     "). Run scripts/fetch_emulators.sh.");
    return false;
  }

  const char *configuredLauncher = std::getenv("OMNICON_RETROARCH_LAUNCHER");
  const std::string launcher = configuredLauncher && *configuredLauncher
                                   ? configuredLauncher
                                   : "retroarch";
  // The RetroArch AppImage bundles an old libwayland-client that lacks
  // wl_proxy_marshal_flags, which the system NVIDIA EGL library needs. Its
  // AppRun overrides LD_LIBRARY_PATH, so preload the system copy instead.
  // The 3DS backend forces Mesa to advertise GL/GLSL 4.5 in the OmniCon
  // process. Do not pass that software-renderer override to GPU-backed cores:
  // it can make them use features the actual graphics driver lacks.
  std::vector<std::string> command = {"env", "-u", "MESA_GL_VERSION_OVERRIDE",
                                      "-u", "MESA_GLSL_VERSION_OVERRIDE"};
  const std::string systemWayland =
      "/usr/lib/x86_64-linux-gnu/libwayland-client.so.0";
  if (fs::exists(systemWayland))
    command.push_back("LD_PRELOAD=" + systemWayland);
  command.push_back(launcher);
  // RetroArch has no autoconfig profile for the WSL controller bridge pad, so
  // supply the player 1 bindings explicitly.
  std::string appendConfigs;
  auto appendConfig = [&](const fs::path &path) {
    if (!appendConfigs.empty())
      appendConfigs += '|';
    appendConfigs += fs::absolute(path).string();
  };
  const fs::path controllerConfig = fs::absolute("retroarch_controller.cfg");
  int controllerFd = -1;
  if (fs::exists(controllerConfig)) {
    if (swapControllerAB) {
      controllerFd = makeSwappedControllerConfig(controllerConfig);
      if (controllerFd < 0) {
        postShellMessage("NES: could not prepare controller configuration.");
        return false;
      }
      // The unlinked file remains available to RetroArch through its inherited
      // fd.
      appendConfig(fs::path("/proc/self/fd") / std::to_string(controllerFd));
    } else {
      appendConfig(controllerConfig);
    }
  } else if (swapControllerAB) {
    std::cerr
        << "[NES] Controller configuration missing; A/B swap not applied: "
        << controllerConfig << "\n";
    postShellMessage(
        "NES: controller configuration missing; A/B swap not applied.");
  }
  const fs::path gpuConfig = fs::absolute("retroarch_gpu.cfg");
  if (fs::exists(gpuConfig))
    appendConfig(gpuConfig);
  else {
    std::cerr << "[" << systemName
              << "] GPU override config missing: " << gpuConfig
              << " (RetroArch may fall back to software rendering).\n";
  }
  if (!additionalConfig.empty()) {
    if (!fs::is_regular_file(additionalConfig)) {
      std::cerr << "[" << systemName
                << "] Required configuration missing: " << additionalConfig
                << "\n";
      postShellMessage(systemName +
                       ": required RetroArch configuration missing.");
      if (controllerFd >= 0)
        close(controllerFd);
      return false;
    }
    appendConfig(additionalConfig);
  }
  if (!appendConfigs.empty())
    command.insert(command.end(), {"--appendconfig", appendConfigs});
  if (const auto *session = RetroArchNetplaySessionScope::current())
    appendRetroArchNetplayArguments(command, *session);
  command.insert(command.end(), {"-f", "-L", fs::absolute(core).string(),
                                 fs::absolute(contentPath).string()});
  const bool launched = launchExternalChecked(command, {}, controllerFd);
  if (controllerFd >= 0)
    close(controllerFd);
  if (!launched) {
    std::cerr << "[" << systemName
              << "] Failed to start RetroArch. Set "
                 "OMNICON_RETROARCH_LAUNCHER to its executable.\n";
    return false;
  }
  return true;
}
