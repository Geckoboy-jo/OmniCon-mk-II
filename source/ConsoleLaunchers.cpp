#include "RetroArchConsoleLauncher.hpp"
#include "ShellMessage.hpp"
#include "top.hpp"

#include <cstring>
#include <sstream>

namespace fs = std::filesystem;

namespace {
std::atomic<pid_t> g_lastGamePid{-1};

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
