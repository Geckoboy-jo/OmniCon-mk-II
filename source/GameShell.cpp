#include "GameShell.hpp"
#include "3DS.hpp"
#include "Android.hpp"
#include "Atari2600.hpp"
#include "Atari5200.hpp"
#include "Atari800.hpp"
#include "ConsoleLaunchers.hpp"
#include "DownloadManager.hpp"
#include "EpicGames.hpp"
#include "ExtraSystems.hpp"
#include "GBA.hpp"
#include "GameBoy.hpp"
#include "GameBoyColor.hpp"
#include "GameCube.hpp"
#include "GameSearch.hpp"
#include "Minecraft.hpp"
#include "ModernConsoleLaunch.hpp"
#include "N64.hpp"
#include "NDS.hpp"
#include "NES.hpp"
#include "Odyssey.hpp"
#include "PS1.hpp"
#include "PS1ConsoleLauncher.hpp"
#include "PS2.hpp"
#include "PS3.hpp"
#include "PS4ConsoleLauncher.hpp"
#include "PS5ConsoleLauncher.hpp"
#include "ProviderStores.hpp"
#include "RetroAchievementsLauncher.hpp"
#include "SNES.hpp"
#include "SaveManager.hpp"
#include "SegaGenesis.hpp"
#include "ShellMessage.hpp"
#include "SteamVR.hpp"
#include "Switch2Content.hpp"
#include "TouchHLE.hpp"
#include "ToysToLifeBridge.hpp"
#include "Xbox360Content.hpp"
#include <iterator>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <poll.h>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_map>

namespace fs = std::filesystem;

// ─── Static members
// ───────────────────────────────────────────────────────────

// Grouped by SystemFamily in header tab order (Nintendo, Sega, Sony, Microsoft,
// Atari, NEC, SNK, Arcade, Other) so shoulder-button cycling moves linearly
// across the tabs. kSysAbbrev must stay in the same order.
const SystemType GameShell::kSystems[125] = {
    // Nintendo
    SystemType::NES,
    SystemType::SNES,
    SystemType::GameBoy,
    SystemType::GameBoyColor,
    SystemType::GBA,
    SystemType::NDS,
    SystemType::ThreeDS,
    SystemType::N64,
    SystemType::GameCube,
    SystemType::Wii,
    SystemType::WiiU,
    SystemType::NintendoSwitch,
    SystemType::NintendoSwitch2,
    SystemType::VirtualBoy,
    SystemType::PokemonMini,
    SystemType::FamicomDiskSystem,
    SystemType::GameAndWatch,
    SystemType::Satellaview,
    // Sega
    SystemType::SegaGenesis,
    SystemType::Dreamcast,
    SystemType::SegaMasterSystem,
    SystemType::GameGear,
    SystemType::SegaSaturn,
    SystemType::SegaCD,
    SystemType::Sega32X,
    SystemType::SegaPico,
    SystemType::SG1000,
    // Sony
    SystemType::PS1,
    SystemType::PS2,
    SystemType::PS3,
    SystemType::PS4,
    SystemType::PS5,
    SystemType::PSP,
    SystemType::PSVita,
    // Microsoft
    SystemType::PC,
    SystemType::Steam,
    SystemType::Minecraft,
    SystemType::EpicGames,
    SystemType::SteamStore,
    SystemType::EpicStore,
    SystemType::GOGStore,
    SystemType::EAStore,
    SystemType::UbisoftStore,
    SystemType::ItchStore,
    SystemType::BattleNetStore,
    SystemType::Xbox,
    SystemType::Xbox360,
    SystemType::XboxOne,
    SystemType::XboxSeriesX,
    // Atari
    SystemType::Atari2600,
    SystemType::Atari5200,
    SystemType::Atari800,
    SystemType::Atari7800,
    SystemType::AtariLynx,
    SystemType::AtariJaguar,
    SystemType::AtariXEGS,
    // NEC
    SystemType::PCEngine,
    SystemType::PCFX,
    SystemType::SuperGrafx,
    SystemType::PCEngineCD,
    // SNK
    SystemType::NeoGeoAES,
    SystemType::NeoGeoMVS,
    SystemType::NeoGeoCD,
    SystemType::NeoGeoPocket,
    SystemType::NeoGeoPocketColor,
    // Arcade
    SystemType::Atomiswave,
    SystemType::Naomi,
    SystemType::Naomi2,
    SystemType::CPS1,
    SystemType::CPS2,
    SystemType::CPS3,
    SystemType::IGS_PGM,
    SystemType::SegaSystem16,
    SystemType::SegaSystem32,
    SystemType::SegaModel3,
    SystemType::Arcade,
    SystemType::SegaModel1,
    SystemType::SegaModel2,
    SystemType::NamcoSystem22,
    SystemType::NamcoSystem23,
    SystemType::NamcoSystem246,
    SystemType::NamcoSystem256,
    SystemType::CaveCV1000,
    SystemType::KonamiGX,
    SystemType::IGS_PGM2,
    SystemType::SegaHikaru,
    SystemType::SegaChihiro,
    SystemType::Triforce,
    SystemType::HyperNeoGeo64,
    // Other
    SystemType::Odyssey,
    SystemType::ColecoVision,
    SystemType::Intellivision,
    SystemType::Panasonic3DO,
    SystemType::AmigaCD32,
    SystemType::WonderSwan,
    SystemType::WonderswanColor,
    SystemType::SwanCrystal,
    SystemType::FairchildChannelF,
    SystemType::Vectrex,
    SystemType::WataraSupervision,
    SystemType::Odyssey2,
    SystemType::CDi,
    SystemType::CreatiVision,
    SystemType::CasioLoopy,
    SystemType::ApplePippin,
    SystemType::EpochSuperCassetteVision,
    SystemType::APFM1000,
    SystemType::EmersonArcadia2001,
    SystemType::IntertonVC4000,
    SystemType::BallyAstrocade,
    SystemType::RCAStudioII,
    SystemType::TigerGameCom,
    SystemType::AdventureVision,
    SystemType::BandaiRX78,
    SystemType::SuperACan,
    SystemType::FMM7,
    SystemType::FMTownsMarty,
    SystemType::HartungGameMaster,
    SystemType::GP32,
    SystemType::IOS,
    SystemType::Android,
    // PC VR (SteamVR)
    SystemType::OculusRift,
    SystemType::HTCVive,
    SystemType::ValveIndex,
    SystemType::Pico4,
};

static_assert(sizeof(GameShell::kSystems) / sizeof(GameShell::kSystems[0]) ==
                  GameShell::kNumSystems,
              "kSystems must list every filterable system");

const char *const GameShell::kSysAbbrev[125] = {
    // Nintendo
    "NES", "SNES", "GB", "GBC", "GBA", "NDS", "3DS", "N64", "GCN", "WII",
    "WIIU", "SW", "SW2", "VB", "PMIN", "FDS", "G&W", "BSX",
    // Sega
    "GEN", "DC", "SMS", "GG", "SAT", "SCD", "32X", "PICO", "SG1K",
    // Sony
    "PS1", "PS2", "PS3", "PS4", "PS5", "PSP", "VITA",
    // Microsoft
    "PC", "STM", "MC", "EPIC", "SSTR", "ESTR", "GOG", "EA", "UBI", "ITCH",
    "B.NET", "XBOX", "360", "XONE", "XSX",
    // Atari
    "2600", "5200", "800", "7800", "LYNX", "JAG", "XEGS",
    // NEC
    "PCE", "PCFX", "SGX", "PCCD",
    // SNK
    "AES", "MVS", "NGCD", "NGP", "NGPC",
    // Arcade
    "AW", "NAO", "NAO2", "CPS1", "CPS2", "CPS3", "PGM", "S16", "S32", "MDL3",
    "ARC", "MDL1", "MDL2", "N22", "N23", "N246", "N256", "CV1K", "KGX", "PGM2",
    "HIK", "CHIH", "TRI", "HNG",
    // Other
    "ODY", "COLECO", "INTV", "3DO", "CD32", "WS", "WSC", "CRYS", "CHF", "VECX",
    "SV", "O2", "CDI", "CRV", "LOOP", "PIP", "SCV", "APF", "ARCD", "VC4K",
    "ASTR", "ST2", "GCOM", "ADV", "RX78", "SACN", "FM7", "MRTY", "GMST", "GP32",
    "IOS", "AND",
    // PC VR (SteamVR)
    "RIFT", "VIVE", "INDX", "PICO"};

static_assert(sizeof(GameShell::kSysAbbrev) /
                      sizeof(GameShell::kSysAbbrev[0]) ==
                  GameShell::kNumSystems,
              "kSysAbbrev must list one abbreviation per kSystems entry");

// ─── Colour palette
// ───────────────────────────────────────────────────────────

static const SDL_Color kColorBg = {10, 10, 22, 255};
static const SDL_Color kColorHeader = {8, 8, 18, 255};
static const SDL_Color kColorInfo = {6, 6, 14, 255};
static const SDL_Color kColorBoxNormal = {18, 18, 38, 255};
static const SDL_Color kColorBoxHover = {28, 28, 55, 255};
static const SDL_Color kColorBoxSel = {12, 38, 80, 255};
static const SDL_Color kColorBorderSel = {60, 150, 255, 255};
static const SDL_Color kColorBorderHov = {45, 55, 100, 255};
static const SDL_Color kColorTextPri = {220, 230, 255, 255};
static const SDL_Color kColorTextDim = {100, 110, 155, 255};
static const SDL_Color kColorFiltAct = {50, 120, 210, 255};
static const SDL_Color kColorFiltInact = {22, 22, 48, 255};

static bool launchExternalChecked(const std::vector<std::string> &args) {
  if (args.empty())
    return false;

  int statusPipe[2] = {};
  if (pipe(statusPipe) != 0) {
    std::cerr << "[GameShell] Could not create launcher status pipe.\n";
    return false;
  }
  fcntl(statusPipe[1], F_SETFD, fcntl(statusPipe[1], F_GETFD) | FD_CLOEXEC);

  pid_t pid = fork();
  if (pid < 0) {
    close(statusPipe[0]);
    close(statusPipe[1]);
    std::cerr << "[GameShell] Could not fork external launcher.\n";
    return false;
  }
  if (pid == 0) {
    close(statusPipe[0]);
    setsid();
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
    std::cerr << "[External] Could not start " << args.front() << ": "
              << std::strerror(error) << "\n";
    return false;
  }
  setLastLaunchedGamePid(pid);
  return true;
}

// WSL2 with a Windows Steam install on a /mnt drive: cmd.exe opens steam://
// links there. Native Linux (or WSL using a Linux Steam client) uses xdg-open.
static bool windowsSteamUnderWsl() {
  if (!store::runningInWSL())
    return false;
  std::error_code ec;
  for (const char *drv : {"c", "d", "e", "f"})
    for (const char *s : {"/Program Files (x86)/Steam", "/Program Files/Steam"})
      if (std::filesystem::is_directory(
              std::string("/mnt/") + drv + s + "/steamapps", ec))
        return true;
  return false;
}

static std::string cmdEscapedUrl(const std::string &url) {
  std::string out;
  for (char c : url) {
    if (c == '&' || c == '^' || c == '|' || c == '<' || c == '>')
      out += '^';
    out += c;
  }
  return out;
}

static void openUrlWith(bool useCmd, const std::string &url) {
  if (useCmd)
    launchExternalChecked({"cmd.exe", "/c", "start", "", cmdEscapedUrl(url)});
  else
    launchExternalChecked({"xdg-open", url});
}

static void openSteamUrl(const std::string &url) {
  openUrlWith(windowsSteamUnderWsl(), url);
}

static SystemType probeBinConsole(const std::string &path) {
  std::cerr
      << "[BIN] Probing console backends in order (load-only, no saves).\n";

  {
    PS3Emulation candidate;
    if (candidate.loadRom(path))
      return SystemType::PS3;
  }
  {
    PS2Emulation candidate;
    if (candidate.loadRom(path))
      return SystemType::PS2;
  }
  {
    PS1Emulation candidate;
    if (candidate.loadRom(path))
      return SystemType::PS1;
  }
  {
    Atari2600Emulation candidate;
    if (candidate.loadRom(path))
      return SystemType::Atari2600;
  }
  {
    Atari5200Emulation candidate;
    if (candidate.loadRom(path))
      return SystemType::Atari5200;
  }
  {
    Atari800Emulation candidate;
    if (candidate.loadRom(path))
      return SystemType::Atari800;
  }

  {
    SegaGenesisEmulation candidate;
    if (candidate.loadRom(path))
      return SystemType::SegaGenesis;
  }

  std::cerr << "[BIN] No supported console backend accepted the image.\n";
  return SystemType::Unknown;
}

static SDL_Color sysBadgeColor(SystemType sys) {
  switch (sys) {
  case SystemType::Android:
    return {61, 180, 95, 255};
  case SystemType::NES:
    return {170, 35, 35, 255};
  case SystemType::SNES:
    return {75, 35, 155, 255};
  case SystemType::GameBoy:
    return {35, 130, 35, 255};
  case SystemType::GameBoyColor:
    return {35, 170, 90, 255};
  case SystemType::GBA:
    return {155, 90, 35, 255};
  case SystemType::NDS:
    return {35, 110, 190, 255};
  case SystemType::ThreeDS:
    return {200, 60, 120, 255};
  case SystemType::Atari2600:
    return {190, 140, 35, 255};
  case SystemType::Atari5200:
    return {190, 100, 50, 255};
  case SystemType::Atari800:
    return {140, 170, 50, 255};
  case SystemType::SegaGenesis:
    return {20, 80, 180, 255}; // Sega blue
  case SystemType::N64:
    return {140, 20, 20, 255}; // N64 red
  case SystemType::PS1:
    return {10, 50, 140, 255}; // PS1 navy blue
  case SystemType::PS2:
    return {0, 70, 170, 255}; // PS2 blue
  case SystemType::PS3:
    return {0, 40, 100, 255}; // PS3 dark blue
  case SystemType::PS4:
    return {0, 80, 190, 255};
  case SystemType::PS5:
    return {45, 105, 200, 255};
  case SystemType::GameCube:
    return {88, 76, 168, 255}; // GameCube indigo
  case SystemType::Odyssey:
    return {45, 160, 160, 255}; // teal
  case SystemType::Steam:
    return {23, 134, 192, 255}; // Steam blue
  case SystemType::SegaMasterSystem:
    return {30, 105, 180, 255};
  case SystemType::GameGear:
    return {35, 150, 170, 255};
  case SystemType::SegaSaturn:
    return {130, 130, 135, 255};
  case SystemType::Wii:
    return {50, 155, 190, 255};
  case SystemType::WiiU:
    return {0, 105, 190, 255};
  case SystemType::NintendoSwitch:
  case SystemType::NintendoSwitch2:
    return {210, 40, 55, 255};
  case SystemType::PSP:
    return {25, 85, 175, 255};
  case SystemType::PSVita:
    return {65, 85, 165, 255};
  case SystemType::Xbox:
    return {70, 145, 65, 255};
  case SystemType::Xbox360:
    return {45, 125, 50, 255};
  case SystemType::XboxOne:
    return {16, 124, 16, 255}; // Xbox green
  case SystemType::XboxSeriesX:
    return {14, 100, 14, 255};
  case SystemType::Atari7800:
    return {175, 105, 35, 255};
  case SystemType::AtariLynx:
    return {180, 125, 45, 255};
  case SystemType::AtariJaguar:
    return {150, 145, 45, 255};
  case SystemType::PCEngine:
    return {170, 45, 55, 255};
  case SystemType::ColecoVision:
    return {45, 145, 140, 255};
  case SystemType::Intellivision:
    return {120, 80, 150, 255};
  case SystemType::OculusRift:
    return {30, 30, 35, 255}; // Rift black
  case SystemType::HTCVive:
    return {15, 160, 190, 255}; // Vive teal
  case SystemType::ValveIndex:
    return {120, 60, 180, 255}; // Index purple
  case SystemType::Pico4:
    return {60, 90, 200, 255}; // Pico blue
  case SystemType::Minecraft:
    return {90, 160, 60, 255}; // Minecraft grass green
  case SystemType::EpicGames:
    return {40, 40, 45, 255}; // Epic dark grey
  case SystemType::SteamStore:
    return {27, 40, 56, 255}; // Steam store navy
  case SystemType::EpicStore:
    return {0, 116, 228, 255}; // Epic store blue
  default:
    if (const ProviderStoreInfo *info = providerStoreInfo(sys))
      return {info->color[0], info->color[1], info->color[2], 255};
    if (const ExtraSystemInfo *info = findExtraSystem(sys))
      return {info->color[0], info->color[1], info->color[2], 255};
    return {70, 70, 70, 255};
  }
}

static int sysIndex(SystemType sys) {
  for (int i = 0; i < GameShell::kNumSystems; ++i)
    if (GameShell::kSystems[i] == sys)
      return i;
  return -1;
}

// ─── Font discovery
// ───────────────────────────────────────────────────────────

static const char *findFont() {
  static const char *candidates[] = {
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
      "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
      "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
      "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf", nullptr};
  for (int i = 0; candidates[i]; ++i)
    if (access(candidates[i], R_OK) == 0)
      return candidates[i];
  return nullptr;
}

static bool usesBuiltinEmulator(SystemType sys);

class ReturnToLibraryScreen {
public:
  ReturnToLibraryScreen() {
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
      std::cerr << "[GameShell] Could not initialize return screen: "
                << SDL_GetError() << "\n";
      return;
    }
    videoInitialized_ = true;
    SDL_Rect bounds = {0, 0, 1280, 720};
    SDL_GetDisplayBounds(0, &bounds);
    if (bounds.w <= 0 || bounds.h <= 0)
      bounds = {0, 0, 1280, 720};
    window_ =
        SDL_CreateWindow("Returning to OmniCon", bounds.x, bounds.y, bounds.w,
                         bounds.h, SDL_WINDOW_SHOWN | SDL_WINDOW_BORDERLESS);
    if (!window_) {
      std::cerr << "[GameShell] Could not create return screen: "
                << SDL_GetError() << "\n";
      return;
    }
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer_)
      renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    if (!renderer_) {
      std::cerr << "[GameShell] Could not render return screen: "
                << SDL_GetError() << "\n";
      return;
    }
    SDL_RenderSetLogicalSize(renderer_, 1280, 720);
    SDL_SetRenderDrawColor(renderer_, 2, 8, 13, 255);
    SDL_RenderClear(renderer_);
    if (TTF_Init() == 0) {
      ttfInitialized_ = true;
      const char *fontPath = findFont();
      TTF_Font *font = fontPath ? TTF_OpenFont(fontPath, 32) : nullptr;
      if (font) {
        SDL_Surface *text = TTF_RenderUTF8_Blended(font, "OmniCon - Loading...",
                                                   {218, 255, 239, 255});
        if (text) {
          SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer_, text);
          if (texture) {
            SDL_Rect dest = {640 - text->w / 2, 360 - text->h / 2, text->w,
                             text->h};
            SDL_RenderCopy(renderer_, texture, nullptr, &dest);
            SDL_DestroyTexture(texture);
          }
          SDL_FreeSurface(text);
        }
        TTF_CloseFont(font);
      } else {
        std::cerr << "[GameShell] Could not load return screen font.\n";
      }
    } else {
      std::cerr << "[GameShell] Could not initialize return screen text: "
                << TTF_GetError() << "\n";
    }
    SDL_RenderPresent(renderer_);
  }

  ~ReturnToLibraryScreen() {
    if (renderer_)
      SDL_DestroyRenderer(renderer_);
    if (window_)
      SDL_DestroyWindow(window_);
    if (ttfInitialized_)
      TTF_Quit();
    if (videoInitialized_)
      SDL_QuitSubSystem(SDL_INIT_VIDEO);
  }

  bool ready() const { return renderer_ != nullptr; }

private:
  SDL_Window *window_ = nullptr;
  SDL_Renderer *renderer_ = nullptr;
  bool videoInitialized_ = false;
  bool ttfInitialized_ = false;
};

int GameShell::runReturnScreen(int controlFd, int readyFd) {
  ReturnToLibraryScreen screen;
  const char ready = screen.ready() ? '1' : '0';
  const ssize_t written = write(readyFd, &ready, 1);
  close(readyFd);
  if (written != 1 || !screen.ready()) {
    close(controlFd);
    return 1;
  }
  for (;;) {
    pollfd control = {controlFd, POLLIN, 0};
    const int result = poll(&control, 1, 100);
    if (result > 0) {
      if (control.revents & (POLLERR | POLLNVAL)) {
        std::cerr << "[GameShell] Return screen control pipe failed.\n";
        close(controlFd);
        return 1;
      }
      char byte;
      if (read(controlFd, &byte, 1) <= 0)
        break;
    } else if (result < 0 && errno != EINTR) {
      std::cerr << "[GameShell] Return screen control failed: "
                << std::strerror(errno) << "\n";
      close(controlFd);
      return 1;
    }
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
    }
  }
  close(controlFd);
  return 0;
}

class ReturnScreenProcess {
public:
  ReturnScreenProcess() {
    int control[2];
    if (pipe2(control, O_CLOEXEC) != 0) {
      std::cerr << "[GameShell] Could not create return screen control pipe: "
                << std::strerror(errno) << "\n";
      return;
    }
    int ready[2];
    if (pipe2(ready, O_CLOEXEC) != 0) {
      std::cerr << "[GameShell] Could not create return screen status pipe: "
                << std::strerror(errno) << "\n";
      close(control[0]);
      close(control[1]);
      return;
    }
    const std::string controlFd = std::to_string(control[0]);
    const std::string readyFd = std::to_string(ready[1]);
    pid_ = fork();
    if (pid_ == 0) {
      close(control[1]);
      close(ready[0]);
      if (fcntl(control[0], F_SETFD, 0) < 0 || fcntl(ready[1], F_SETFD, 0) < 0)
        _exit(127);
      execl("/proc/self/exe", "omnicon", "--omnicon-return-screen",
            controlFd.c_str(), readyFd.c_str(), static_cast<char *>(nullptr));
      _exit(127);
    }
    close(control[0]);
    close(ready[1]);
    if (pid_ < 0) {
      std::cerr << "[GameShell] Could not start return screen: "
                << std::strerror(errno) << "\n";
      close(control[1]);
      close(ready[0]);
      return;
    }
    pollfd readyPoll = {ready[0], POLLIN, 0};
    int pollResult;
    do {
      pollResult = poll(&readyPoll, 1, 5000);
    } while (pollResult < 0 && errno == EINTR);
    char status = 0;
    const ssize_t count = pollResult > 0 ? read(ready[0], &status, 1) : -1;
    close(ready[0]);
    if (count != 1 || status != '1') {
      std::cerr << "[GameShell] Return screen could not start.\n";
      close(control[1]);
      if (pollResult <= 0)
        kill(pid_, SIGTERM);
      while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {
      }
      pid_ = -1;
      return;
    }
    controlFd_ = control[1];
  }

  ~ReturnScreenProcess() {
    if (controlFd_ >= 0)
      close(controlFd_);
    if (pid_ > 0)
      while (waitpid(pid_, nullptr, 0) < 0 && errno == EINTR) {
      }
  }

  bool ready() const { return controlFd_ >= 0; }

private:
  pid_t pid_ = -1;
  int controlFd_ = -1;
};

// ─── Lifecycle
// ────────────────────────────────────────────────────────────────

GameShell::~GameShell() {
  cancelXboxSignIn();
  storeCancel_ = true;
  stopCoverWorker();
  for (auto &job : storeJobs_)
    if (job.valid())
      job.wait();
  cleanup();
}

bool GameShell::init(bool startHidden) {
  if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
    std::cerr << "[GameShell] SDL_InitSubSystem: " << SDL_GetError() << "\n";
    return false;
  }
  if (TTF_Init() != 0) {
    std::cerr << "[GameShell] TTF_Init: " << TTF_GetError() << "\n";
    return false;
  }
  if ((IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG) & (IMG_INIT_JPG | IMG_INIT_PNG)) ==
      0) {
    std::cerr << "[GameShell] IMG_Init: " << IMG_GetError() << "\n";
    TTF_Quit();
    return false;
  }

  // Use the actual display bounds rather than SDL_WINDOW_FULLSCREEN_DESKTOP.
  // On WSLg / XWayland (RDP-RAIL mode) the fullscreen state-machine often does
  // not expand the physical window, leaving it at kW×kH while SDL internally
  // records the desktop size.  That mismatch halves every mouse coordinate.
  // Creating a borderless window at the exact display rect is more reliable.
  SDL_Rect dispBounds = {0, 0, kW, kH};
  SDL_GetDisplayBounds(0, &dispBounds);
  if (dispBounds.w <= 0 || dispBounds.h <= 0) {
    dispBounds.w = kW;
    dispBounds.h = kH;
  }
  window_ =
      SDL_CreateWindow("OmniCon \xe2\x80\x94 Game Library", dispBounds.x,
                       dispBounds.y, dispBounds.w, dispBounds.h,
                       (startHidden ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN) |
                           SDL_WINDOW_BORDERLESS);
  if (!window_) {
    std::cerr << "[GameShell] SDL_CreateWindow: " << SDL_GetError() << "\n";
    IMG_Quit();
    TTF_Quit();
    return false;
  }

  renderer_ = SDL_CreateRenderer(
      window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!renderer_)
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
  if (!renderer_) {
    std::cerr << "[GameShell] SDL_CreateRenderer: " << SDL_GetError() << "\n";
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    IMG_Quit();
    TTF_Quit();
    return false;
  }

  // Flush any pending OS/compositor events (e.g. Wayland's async fullscreen
  // configure) so SDL_GetRendererOutputSize returns the actual desktop size
  // before we compute the logical scale.
  SDL_PumpEvents();
  // Scale all rendering to fill the screen while preserving the 1280×720 layout
  SDL_RenderSetLogicalSize(renderer_, kW, kH);

  const char *font = findFont();
  if (!font) {
    std::cerr << "[GameShell] No system font found.\n";
    cleanup();
    return false;
  }

  fontLg_ = TTF_OpenFont(font, 26);
  fontMd_ = TTF_OpenFont(font, 14);
  fontSm_ = TTF_OpenFont(font, 12);
  if (!fontLg_ || !fontMd_ || !fontSm_) {
    std::cerr << "[GameShell] TTF_OpenFont: " << TTF_GetError() << "\n";
    cleanup();
    return false;
  }

  // Load any saved SDL controller mapping so it's active before the first frame
  {
    controllerMappingLoaded_ = false;
    std::ifstream mf("saves/controller_sdlmap.txt");
    std::string line;
    if (std::getline(mf, line) && !line.empty()) {
      if (SDL_GameControllerAddMapping(line.c_str()) >= 0) {
        controllerMappingLoaded_ = true;
        std::cerr << "[GameShell] Controller SDL mapping loaded.\n";
      } else {
        std::cerr << "[GameShell] SDL mapping load failed: " << SDL_GetError()
                  << "\n";
      }
    }
  }

  return true;
}

void GameShell::cleanup() {
  if (dependencyInstallPid_ > 0)
    postShellMessage(
        "Dependency installation continues in the background. Log: " +
        dependencyInstallLog_);
  readinessCancel_ = true;
  if (setupDetailTexture_)
    SDL_DestroyTexture(setupDetailTexture_);
  setupDetailTexture_ = nullptr;
  setupDetailText_.clear();
  stopMacroEngine(); // macros stop when the shell session ends
  clearCoverCache();
  if (fontLg_) {
    TTF_CloseFont(fontLg_);
    fontLg_ = nullptr;
  }
  if (fontMd_) {
    TTF_CloseFont(fontMd_);
    fontMd_ = nullptr;
  }
  if (fontSm_) {
    TTF_CloseFont(fontSm_);
    fontSm_ = nullptr;
  }
  if (renderer_) {
    SDL_DestroyRenderer(renderer_);
    renderer_ = nullptr;
  }
  if (window_) {
    SDL_DestroyWindow(window_);
    window_ = nullptr;
  }
  IMG_Quit();
  TTF_Quit();
}

void GameShell::clearCoverCache() {
  for (auto &[key, tex] : coverCache_)
    if (tex)
      SDL_DestroyTexture(tex);
  coverCache_.clear();
}

// ─── Texture helpers
// ──────────────────────────────────────────────────────────

SDL_Texture *GameShell::loadTexture(const std::string &path) {
  if (path.empty() || !renderer_)
    return nullptr;
  SDL_Surface *surf = IMG_Load(path.c_str());
  if (!surf)
    return nullptr;
  SDL_Texture *tex = SDL_CreateTextureFromSurface(renderer_, surf);
  SDL_FreeSurface(surf);
  return tex;
}

SDL_Texture *GameShell::getCoverTexture(const GameEntry &game) {
  if (game.coverPath.empty())
    return nullptr;
  auto it = coverCache_.find(game.coverPath);
  if (it != coverCache_.end())
    return it->second;
  SDL_Texture *tex = loadTexture(game.coverPath);
  coverCache_[game.coverPath] = tex;
  return tex;
}

// ─── Text rendering
// ───────────────────────────────────────────────────────────

void GameShell::renderText(const std::string &text, int x, int y, SDL_Color col,
                           TTF_Font *font, int maxW) {
  if (!font || !renderer_ || text.empty())
    return;
  SDL_Surface *surf = TTF_RenderUTF8_Blended(font, text.c_str(), col);
  if (!surf)
    return;
  SDL_Texture *tex = SDL_CreateTextureFromSurface(renderer_, surf);
  if (tex) {
    SDL_Rect dst = {x, y, surf->w, surf->h};
    if (maxW > 0 && dst.w > maxW)
      dst.w = maxW;
    SDL_RenderCopy(renderer_, tex, nullptr, &dst);
    SDL_DestroyTexture(tex);
  }
  SDL_FreeSurface(surf);
}

void GameShell::renderCenteredText(const std::string &text, int x, int y, int w,
                                   SDL_Color col, TTF_Font *font) {
  if (!font || !renderer_ || text.empty())
    return;
  int tw = 0, th = 0;
  TTF_SizeUTF8(font, text.c_str(), &tw, &th);
  (void)th;
  int rx = x + (w - std::min(tw, w)) / 2;
  renderText(text, rx, y, col, font, w);
}

// ─── Filter logic
// ─────────────────────────────────────────────────────────────

// romPath sentinel for the Steam "+" tile, which opens the Steam store instead
// of launching a game (real entries hold a numeric AppID).
static constexpr const char *kSteamStoreId = "STEAMSTORE";
static constexpr const char *kFavoritesOnlyPath =
    "saves/library_favorites_only";

bool GameShell::loadFavoritesOnly(bool &enabled, std::string &error) {
  std::error_code ec;
  enabled = fs::exists(kFavoritesOnlyPath, ec);
  if (ec) {
    error = "Cannot inspect library visibility: " + ec.message();
    return false;
  }
  if (enabled && !fs::is_regular_file(kFavoritesOnlyPath, ec)) {
    error = "Invalid library visibility file";
    if (ec)
      error += ": " + ec.message();
    return false;
  }
  error.clear();
  return true;
}

bool GameShell::setFavoritesOnly(bool enabled, std::string &error) {
  bool current = false;
  if (!loadFavoritesOnly(current, error))
    return false;
  if (current == enabled)
    return true;
  std::error_code ec;
  if (enabled) {
    fs::create_directories("saves", ec);
    if (ec) {
      error = "Cannot create library settings directory: " + ec.message();
      return false;
    }
    std::ofstream out(kFavoritesOnlyPath);
    out.close();
    if (!out) {
      error = "Cannot save library visibility";
      return false;
    }
  } else {
    if (!fs::remove(kFavoritesOnlyPath, ec) || ec) {
      error = "Cannot restore library visibility";
      if (ec)
        error += ": " + ec.message();
      return false;
    }
  }
  error.clear();
  return true;
}

void GameShell::rebuildFilter() {
  filteredGames_.clear();
  allFilteredGames_.clear();
  sourceGroups_.clear();
  sourceGroupIndices_.clear();
  providerStoreLinks_.clear();
  for (const ProviderStoreInfo &info : providerStoreInfos()) {
    GameEntry entry;
    entry.displayName = std::string("Open ") + info.name;
    entry.romPath = info.url;
    entry.system = info.system;
    providerStoreLinks_.push_back(std::move(entry));
  }
  itchAccountEntry_.system = SystemType::ItchStore;
  itchAccountEntry_.romPath = "ITCH_ACCOUNT";
  itchAccountEntry_.displayName =
      itchState_ == ItchState::WaitingCode ? "Paste itch.io login code"
      : itchState_ == ItchState::Loading   ? "Loading itch.io library..."
      : itchState_ == ItchState::Ready     ? "Refresh itch.io library"
                                           : "Sign in to itch.io";
  const auto &dm = DownloadManager::instance();

  const GameSearchMatcher search(searchQuery_);
  auto matchesQuery = [&](const GameEntry &ge) {
    return search.matches(ge, GameLibrary::systemName(ge.system));
  };
  refreshOwnedSets();

  if (currentFilter_ < 0 && !favoritesOnly_) {
    requestStoreCatalog(SystemType::SteamStore);
    requestStoreCatalog(SystemType::EpicStore);
  }

  if (storeFilterActive()) {
    const SystemType storeSystem = kSystems[currentFilter_];
    if (storeSystem == SystemType::SteamStore ||
        storeSystem == SystemType::EpicStore) {
      requestStoreCatalog(storeSystem);
      const bool steam = storeSystem == SystemType::SteamStore;
      for (auto &ge : steam ? steamStore_ : epicStore_)
        allFilteredGames_.push_back(&ge);
    } else {
      if (storeSystem == SystemType::ItchStore) {
        for (auto &game : library_->games())
          if (store::isItchOwned(game))
            allFilteredGames_.push_back(&game);
        if (matchesQuery(itchAccountEntry_))
          allFilteredGames_.push_back(&itchAccountEntry_);
      }
      for (auto &entry : providerStoreLinks_)
        if (entry.system == storeSystem && matchesQuery(entry))
          allFilteredGames_.push_back(&entry);
    }
    groupFilteredSources();
    showPage(0);
    return;
  }

  for (auto &ge : library_->games()) {
    if (GameLibrary::isXbox360Addon(ge))
      continue;
    if (favoritesOnly_ && !dm.isFavorite(ge.romPath, ge.downloadUrl))
      continue;
    bool include = false;
    if (currentFilter_ < 0) {
      include = true;
    } else if (currentFilter_ == kNumSystems) {
      // Downloaded tab: local ROM exists on disk
      if (ge.system == SystemType::Android &&
          AndroidConsoleLauncher::isAppId(ge.romPath)) {
        include = true;
      } else if (!ge.romPath.empty() && fs::exists(ge.romPath) &&
                 (ge.system != SystemType::NintendoSwitch2 ||
                  switch2::isLaunchable(ge.romPath))) {
        include = true;
      } else if (!ge.downloadUrl.empty() && dm.isDownloaded(ge.downloadUrl)) {
        // Sync romPath so launch skips re-download
        GameEntry updatedGame = ge;
        updatedGame.romPath = dm.localPath(ge.downloadUrl);
        // Refine system type from the downloaded file's extension if it
        // wasn't determined at load time (e.g. DB entry with blank systemName).
        if (updatedGame.system == SystemType::Unknown) {
          std::string ext = fs::path(updatedGame.romPath).extension().string();
          std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
          SystemType extSys = GameLibrary::systemFromExtension(ext);
          if (extSys != SystemType::Unknown)
            updatedGame.system = extSys;
        }
        std::string error;
        if (!collections_.reconcile(ge, updatedGame, error)) {
          std::cerr << "[GameShell] " << error << "\n";
          postShellMessage("Could not update collection game: " + error);
        }
        ge = std::move(updatedGame);
        include = true;
      }
    } else if (currentFilter_ == kNumSystems + 1) {
      include = collections_.contains(activeCollection_, ge);
    } else {
      include = (ge.system == kSystems[currentFilter_]);
    }

    if (include)
      allFilteredGames_.push_back(&ge);
  }
  if (!favoritesOnly_ &&
      (currentFilter_ < 0 || currentFilter_ == kNumSystems + 1))
    for (auto *storeGames : {&steamStore_, &epicStore_})
      for (auto &ge : *storeGames)
        if ((currentFilter_ < 0 ||
             collections_.contains(activeCollection_, ge)))
          allFilteredGames_.push_back(&ge);
  if (!favoritesOnly_ && currentFilter_ < 0)
    for (auto &entry : providerStoreLinks_)
      if (matchesQuery(entry))
        allFilteredGames_.push_back(&entry);
  if (!favoritesOnly_ && currentFilter_ < 0) {
    if (matchesQuery(itchAccountEntry_))
      allFilteredGames_.push_back(&itchAccountEntry_);
  }
  // XONE / XSX end with a "+" tile that opens Xbox Cloud Gaming and the Xbox
  // Store to add more games.
  if (xboxCloudFilterActive() && searchQuery_.empty()) {
    xboxAddEntry_.romPath = kAddGamesId;
    xboxAddEntry_.displayName = "Add more games";
    xboxAddEntry_.system = kSystems[currentFilter_];
    allFilteredGames_.push_back(&xboxAddEntry_);
  }
  // Steam ends with a "+" tile that opens the Steam store to add more games.
  if (currentFilter_ >= 0 && currentFilter_ < kNumSystems &&
      kSystems[currentFilter_] == SystemType::Steam && searchQuery_.empty()) {
    steamAddEntry_.romPath = kSteamStoreId;
    steamAddEntry_.displayName = "Add more games";
    steamAddEntry_.system = SystemType::Steam;
    allFilteredGames_.push_back(&steamAddEntry_);
  }
  // Minecraft and Epic Games end with a "+" tile that opens the launcher.
  if (currentFilter_ >= 0 && currentFilter_ < kNumSystems &&
      searchQuery_.empty()) {
    const SystemType sys = kSystems[currentFilter_];
    if (sys == SystemType::Minecraft) {
      minecraftEntry_.romPath = kMinecraftLauncherId;
      minecraftEntry_.displayName = "Open launcher";
      minecraftEntry_.system = SystemType::Minecraft;
      allFilteredGames_.push_back(&minecraftEntry_);
    } else if (sys == SystemType::EpicGames) {
      epicEntry_.romPath = kEpicLauncherId;
      epicEntry_.displayName =
          epicState_ == EpicState::SignedOut     ? "Sign in to Epic"
          : epicState_ == EpicState::WaitingCode ? "Paste login code"
          : epicState_ == EpicState::Loading     ? "Loading library..."
                                                 : "Open launcher";
      epicEntry_.system = SystemType::EpicGames;
      allFilteredGames_.push_back(&epicEntry_);
    } else if (sys == SystemType::Android) {
      androidAddEntry_.romPath = kAndroidStoreId;
      androidAddEntry_.displayName = "Add more games";
      androidAddEntry_.system = SystemType::Android;
      allFilteredGames_.push_back(&androidAddEntry_);
    }
  }
  groupFilteredSources();
  showPage(0);
  std::cout << "[Shell] rebuildFilter: " << allFilteredGames_.size()
            << " games match, page 1 of " << pageCount()
            << " (filter=" << currentFilter_
            << ", total in library=" << library_->games().size() << ")\n";
}

void GameShell::groupFilteredSources() {
  sourceGroups_ = groupGameSources(
      allFilteredGames_, [this](const GameEntry &g) { return isGameTile(g); });
  allFilteredGames_.clear();
  sourceGroupIndices_.clear();
  const GameSearchMatcher search(searchQuery_);
  for (size_t i = 0; i < sourceGroups_.size(); ++i) {
    const auto &group = sourceGroups_[i];
    if (std::any_of(group.sources.begin(), group.sources.end(),
                    [&](const GameEntry *game) {
                      return search.matches(
                          *game, GameLibrary::systemName(game->system));
                    })) {
      allFilteredGames_.push_back(group.tile);
      sourceGroupIndices_.emplace(group.tile, i);
    }
  }
}

const GameSourceGroup *GameShell::sourceGroupFor(const GameEntry &game) const {
  const auto found = sourceGroupIndices_.find(&game);
  if (found != sourceGroupIndices_.end())
    return &sourceGroups_[found->second];
  for (const auto &group : sourceGroups_)
    if (group.tile == &game || (group.tile->system == game.system &&
                                group.tile->romPath == game.romPath &&
                                group.tile->downloadUrl == game.downloadUrl))
      return &group;
  return nullptr;
}

int GameShell::pageCount() const {
  return std::max<int>(
      1,
      (static_cast<int>(allFilteredGames_.size()) + kPageSize - 1) / kPageSize);
}

void GameShell::showPage(int page, int selected) {
  page_ = std::max(0, std::min(page, pageCount() - 1));
  const size_t first = static_cast<size_t>(page_) * kPageSize;
  const size_t last = std::min(allFilteredGames_.size(),
                               first + static_cast<size_t>(kPageSize));
  filteredGames_.clear();
  std::vector<store::CoverJob> coverJobs;
  for (size_t i = first; i < last; ++i) {
    GameEntry &game = *allFilteredGames_[i];
    const bool remoteArt = game.system == SystemType::SteamStore ||
                           game.system == SystemType::EpicStore ||
                           !game.coverUrl.empty();
    if (remoteArt && game.coverPath.empty() && isGameTile(game)) {
      // Rechecked on every visit: the cover worker may have saved it since.
      const std::string dest = store::remoteCoverPath(game, coversDir_);
      std::error_code ec;
      if (!dest.empty() && fs::is_regular_file(dest, ec))
        game.coverPath = dest;
      else if (!dest.empty())
        coverJobs.push_back(
            {game.system, game.romPath, store::remoteCoverUrls(game), dest});
      game.coverLookupDone = true;
    } else if (!game.coverLookupDone && isGameTile(game)) {
      GameLibrary::resolveCoverPath(game, coversDir_);
    }
    filteredGames_.push_back(&game);
  }
  queueRemoteCovers(std::move(coverJobs));
  const int n = static_cast<int>(filteredGames_.size());
  selectedIdx_ = n == 0 ? 0 : std::max(0, std::min(selected, n - 1));
  scrollRow_ = 0;
  hoverIdx_ = -1;
  lastClickIdx_ = -1;
  clearCoverCache();
  ensureVisible();
}

void GameShell::moveSelection(int delta) {
  const int n = static_cast<int>(filteredGames_.size());
  const int target = selectedIdx_ + delta;
  if (target >= 0 && target < n) {
    selectedIdx_ = target;
    ensureVisible();
  } else if (target < 0 && page_ > 0) {
    showPage(page_ - 1, kPageSize + target);
  } else if (target >= n && page_ + 1 < pageCount()) {
    showPage(page_ + 1, std::max(0, target - n));
  }
}

void GameShell::reloadAndroidLibrary() {
  postShellMessage("Refreshing Android apps...");
  render();
  const bool ok = library_->scanAndroid();
  rebuildFilter();
  postShellMessage(ok ? "Android library refreshed."
                      : "Android refresh failed; see the terminal.");
}

void GameShell::ensureVisible() {
  if (filteredGames_.empty())
    return;
  int row = selectedIdx_ / kCols;
  if (row < scrollRow_)
    scrollRow_ = row;
  else if (row >= scrollRow_ + 2)
    scrollRow_ = row - 1;
  if (scrollRow_ < 0)
    scrollRow_ = 0;
}

// ─── Filter button layout
// ─────────────────────────────────────────────────────

void GameShell::computeFilterRects() {
  // One row: All, one button per family, Downloaded, Collections.
  const int count = kNumSystemFamilies + 3;
  const int btnH = 32;
  const int marginX = 8;
  const int gapX = 6;
  const int btnW = (kW - 2 * marginX - (count - 1) * gapX) / count;
  const int y = (kHeaderH - btnH) / 2;

  for (int i = 0; i < count; ++i)
    filterBtnRects_[i] = {marginX + i * (btnW + gapX), y, btnW, btnH};
  layoutDropdown();
}

void GameShell::layoutDropdown() {
  dropdownItems_.clear();
  dropdownPanel_ = {0, 0, 0, 0};
  if (openFamily_ < 0)
    return;

  constexpr int itemW = 230, itemH = 26, rowsPerCol = 12, pad = 6;
  std::vector<int> members;
  for (int i = 0; i < kNumSystems; ++i)
    if (static_cast<int>(systemFamily(kSystems[i])) == openFamily_)
      members.push_back(i);
  if (members.empty())
    return;

  const int rows = std::min(rowsPerCol, static_cast<int>(members.size()));
  const int cols =
      (static_cast<int>(members.size()) + rowsPerCol - 1) / rowsPerCol;
  const int panelW = cols * itemW + 2 * pad;
  const int panelH = rows * itemH + 2 * pad;
  const int anchorX = filterBtnRects_[1 + openFamily_].x;
  const int panelX = std::max(0, std::min(anchorX, kW - panelW));
  dropdownPanel_ = {panelX, kHeaderH, panelW, panelH};

  for (std::size_t k = 0; k < members.size(); ++k) {
    const int col = static_cast<int>(k) / rowsPerCol;
    const int row = static_cast<int>(k) % rowsPerCol;
    dropdownItems_.push_back({{panelX + pad + col * itemW,
                               kHeaderH + pad + row * itemH, itemW, itemH},
                              members[k]});
  }
}

// ─── Hit testing
// ──────────────────────────────────────────────────────────────

int GameShell::gameAtMouse(int mx, int my) const {
  if (my < kHeaderH || my >= kH - kInfoH)
    return -1;
  int col = (mx - kGridLeft) / kSlotW;
  if (col < 0 || col >= kCols)
    return -1;
  int visRow = (my - kHeaderH) / kSlotH;
  int idx = (visRow + scrollRow_) * kCols + col;
  if (idx < 0 || idx >= static_cast<int>(filteredGames_.size()))
    return -1;
  return idx;
}

// Returns -3 for Collections, -2 for no hit, -1 for All, kNumSystems for
// Downloaded, and kNumSystems + 1 + family for a family button.
int GameShell::filterBtnAtMouse(int mx, int my) const {
  for (int i = 0; i < kNumSystemFamilies + 3; ++i) {
    const SDL_Rect &r = filterBtnRects_[i];
    if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h) {
      if (i == 0)
        return -1;
      if (i == kNumSystemFamilies + 1)
        return kNumSystems;
      if (i == kNumSystemFamilies + 2)
        return -3;
      return kNumSystems + i;
    }
  }
  return -2;
}

int GameShell::dropdownItemAtMouse(int mx, int my) const {
  for (const auto &item : dropdownItems_) {
    const SDL_Rect &r = item.first;
    if (mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h)
      return item.second;
  }
  return -1;
}

namespace {
constexpr int kCollectionX = 210, kCollectionY = 76;
constexpr int kCollectionW = 860, kCollectionH = 568;
constexpr int kCollectionRowY = 205, kCollectionRowH = 38;
constexpr int kCollectionVisibleRows = 8;
} // namespace

void GameShell::openCollections() {
  if (searchActive_) {
    searchActive_ = false;
    SDL_StopTextInput();
  }
  openFamily_ = -1;
  layoutDropdown();
  collectionsOpen_ = true;
  collectionNaming_ = false;
  collectionMessage_.clear();
  collectionDeleteConfirm_ = -1;
  collectionHasGame_ = !xboxPromptActive() && selectedIdx_ >= 0 &&
                       selectedIdx_ < static_cast<int>(filteredGames_.size()) &&
                       isGameTile(*filteredGames_[selectedIdx_]);
  if (collectionHasGame_)
    collectionGame_ = *filteredGames_[selectedIdx_];
  const auto names = collections_.names();
  const auto active = std::find(names.begin(), names.end(), activeCollection_);
  collectionRow_ =
      active == names.end() ? 0 : static_cast<int>(active - names.begin());
  collectionScroll_ = std::max(0, collectionRow_ - kCollectionVisibleRows + 1);
}

void GameShell::selectCollection() {
  const auto names = collections_.names();
  if (collectionRow_ < 0 || collectionRow_ >= static_cast<int>(names.size()))
    return;
  activeCollection_ = names[collectionRow_];
  currentFilter_ = kNumSystems + 1;
  collectionsOpen_ = false;
  rebuildFilter();
  computeFilterRects();
}

void GameShell::toggleCollectionGame() {
  const auto names = collections_.names();
  if (collectionRow_ < 0 || collectionRow_ >= static_cast<int>(names.size()))
    return;
  if (!collectionHasGame_) {
    collectionMessage_ = "Select a game in the library first.";
    return;
  }
  const std::string &name = names[collectionRow_];
  const bool wasMember = collections_.contains(name, collectionGame_);
  std::string error;
  if (!collections_.toggle(name, collectionGame_, error)) {
    collectionMessage_ = error;
    std::cerr << "[GameShell] " << error << "\n";
    return;
  }
  collectionDeleteConfirm_ = -1;
  collectionMessage_ =
      wasMember ? "Game removed from " + name : "Game added to " + name;
  if (currentFilter_ == kNumSystems + 1 && activeCollection_ == name)
    rebuildFilter();
}

void GameShell::deleteCollection() {
  const auto names = collections_.names();
  if (collectionRow_ < 0 || collectionRow_ >= static_cast<int>(names.size()))
    return;
  if (collectionDeleteConfirm_ != collectionRow_) {
    collectionDeleteConfirm_ = collectionRow_;
    collectionMessage_ =
        "Delete " + names[collectionRow_] + "? Press Delete again to confirm.";
    return;
  }
  const std::string name = names[collectionRow_];
  std::string error;
  if (!collections_.remove(name, error)) {
    collectionMessage_ = error;
    std::cerr << "[GameShell] " << error << "\n";
    return;
  }
  if (currentFilter_ == kNumSystems + 1 && activeCollection_ == name) {
    currentFilter_ = -1;
    activeCollection_.clear();
    rebuildFilter();
  }
  collectionRow_ =
      std::max(0, std::min(collectionRow_, static_cast<int>(names.size()) - 2));
  collectionScroll_ = std::min(collectionScroll_, collectionRow_);
  collectionDeleteConfirm_ = -1;
  collectionMessage_ = "Deleted collection: " + name;
}

void GameShell::finishCollectionName() {
  std::string error;
  if (!collections_.create(collectionNameInput_, error)) {
    collectionMessage_ = error;
    std::cerr << "[GameShell] " << error << "\n";
    return;
  }
  collectionNaming_ = false;
  SDL_StopTextInput();
  collectionRow_ = static_cast<int>(collections_.names().size()) - 1;
  collectionScroll_ = std::max(0, collectionRow_ - kCollectionVisibleRows + 1);
  collectionMessage_ = "Created: " + collectionNameInput_;
  collectionNameInput_.clear();
}

void GameShell::renderCollections() {
  SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 190);
  SDL_Rect backdrop = {0, 0, kW, kH};
  SDL_RenderFillRect(renderer_, &backdrop);
  SDL_Rect panel = {kCollectionX, kCollectionY, kCollectionW, kCollectionH};
  SDL_SetRenderDrawColor(renderer_, 14, 17, 34, 255);
  SDL_RenderFillRect(renderer_, &panel);
  SDL_SetRenderDrawColor(renderer_, 80, 150, 255, 255);
  SDL_RenderDrawRect(renderer_, &panel);
  renderText("Collections", kCollectionX + 24, kCollectionY + 18, kColorTextPri,
             fontLg_);
  renderText(collectionHasGame_
                 ? "Selected game: " + collectionGame_.displayName
                 : "Select a game to add it to a collection.",
             kCollectionX + 24, kCollectionY + 55, kColorTextDim, fontMd_,
             kCollectionW - 48);
  renderText(
      "Click a name to open its tab; Add/Remove changes the selected game.",
      kCollectionX + 24, kCollectionY + 84, kColorTextDim, fontMd_);

  const auto names = collections_.names();
  if (names.empty())
    renderText("No collections yet. Choose New to create one.",
               kCollectionX + 26, kCollectionRowY + 10, kColorTextDim, fontMd_);
  for (int i = 0; i < kCollectionVisibleRows; ++i) {
    const int index = collectionScroll_ + i;
    if (index >= static_cast<int>(names.size()))
      break;
    SDL_Rect row = {kCollectionX + 20, kCollectionRowY + i * kCollectionRowH,
                    kCollectionW - 40, kCollectionRowH - 2};
    SDL_Color bg = index == collectionRow_ ? kColorBoxSel : kColorBoxNormal;
    SDL_SetRenderDrawColor(renderer_, bg.r, bg.g, bg.b, 255);
    SDL_RenderFillRect(renderer_, &row);
    renderText(names[index], row.x + 10, row.y + 10, kColorTextPri, fontMd_,
               520);
    const bool member = collectionHasGame_ &&
                        collections_.contains(names[index], collectionGame_);
    renderCenteredText(member ? "Remove" : "Add", row.x + 570, row.y + 10, 100,
                       member ? SDL_Color{255, 215, 50, 255} : kColorTextDim,
                       fontMd_);
    renderCenteredText(index == collectionDeleteConfirm_ ? "Confirm" : "Delete",
                       row.x + 690, row.y + 10, 110, kColorTextDim, fontMd_);
  }
  if (collectionNaming_) {
    renderText("New name: " + collectionNameInput_ + "_", kCollectionX + 24,
               530, kColorTextPri, fontMd_, kCollectionW - 48);
    renderText("Enter = create    Esc = cancel", kCollectionX + 24, 555,
               kColorTextDim, fontSm_);
  } else {
    renderText("[ New ]", kCollectionX + 24, 530, kColorTextPri, fontMd_);
    renderText("N = New   Enter / A = Open   Space / X = Add or remove",
               kCollectionX + 130, 530, kColorTextDim, fontMd_);
    renderText("Delete / Y = Delete (confirm twice)   Esc / B = Close",
               kCollectionX + 24, 555, kColorTextDim, fontSm_);
  }
  renderText(collectionMessage_, kCollectionX + 24, 588, {255, 215, 120, 255},
             fontMd_, kCollectionW - 48);
  renderText("[ Close ]", kCollectionX + kCollectionW - 100, kCollectionY + 20,
             kColorTextPri, fontMd_);
}

void GameShell::handleCollectionsEvent(const SDL_Event &event) {
  auto beginNaming = [&]() {
    collectionNaming_ = true;
    collectionNameInput_.clear();
    collectionMessage_.clear();
    collectionDeleteConfirm_ = -1;
    SDL_StartTextInput();
  };
  if (collectionNaming_) {
    if (event.type == SDL_TEXTINPUT) {
      if (collectionNameInput_.size() + std::strlen(event.text.text) <= 128)
        collectionNameInput_ += event.text.text;
    } else if (event.type == SDL_KEYDOWN) {
      if (event.key.keysym.sym == SDLK_ESCAPE) {
        collectionNaming_ = false;
        SDL_StopTextInput();
        collectionMessage_.clear();
      } else if (event.key.keysym.sym == SDLK_RETURN ||
                 event.key.keysym.sym == SDLK_KP_ENTER) {
        finishCollectionName();
      } else if (event.key.keysym.sym == SDLK_BACKSPACE &&
                 !collectionNameInput_.empty()) {
        while (collectionNameInput_.size() > 1 &&
               (static_cast<unsigned char>(collectionNameInput_.back()) &
                0xC0) == 0x80)
          collectionNameInput_.pop_back();
        collectionNameInput_.pop_back();
      }
    }
    return;
  }

  const auto names = collections_.names();
  auto moveRow = [&](int delta) {
    if (names.empty())
      return;
    collectionRow_ = std::max(0, std::min(collectionRow_ + delta,
                                          static_cast<int>(names.size()) - 1));
    collectionScroll_ =
        std::max(0, std::min(collectionScroll_, collectionRow_));
    if (collectionRow_ >= collectionScroll_ + kCollectionVisibleRows)
      collectionScroll_ = collectionRow_ - kCollectionVisibleRows + 1;
    collectionDeleteConfirm_ = -1;
  };
  if (event.type == SDL_KEYDOWN) {
    switch (event.key.keysym.sym) {
    case SDLK_ESCAPE:
      collectionsOpen_ = false;
      break;
    case SDLK_n:
      if (!event.key.repeat)
        beginNaming();
      break;
    case SDLK_UP:
      moveRow(-1);
      break;
    case SDLK_DOWN:
      moveRow(1);
      break;
    case SDLK_PAGEUP:
      moveRow(-kCollectionVisibleRows);
      break;
    case SDLK_PAGEDOWN:
      moveRow(kCollectionVisibleRows);
      break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
      selectCollection();
      break;
    case SDLK_SPACE:
      if (!event.key.repeat)
        toggleCollectionGame();
      break;
    case SDLK_DELETE:
      if (!event.key.repeat)
        deleteCollection();
      break;
    default:
      break;
    }
  } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
    switch (event.cbutton.button) {
    case SDL_CONTROLLER_BUTTON_B:
      collectionsOpen_ = false;
      break;
    case SDL_CONTROLLER_BUTTON_A:
      selectCollection();
      break;
    case SDL_CONTROLLER_BUTTON_X:
      toggleCollectionGame();
      break;
    case SDL_CONTROLLER_BUTTON_Y:
      deleteCollection();
      break;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
      moveRow(-1);
      break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
      moveRow(1);
      break;
    default:
      break;
    }
  } else if (event.type == SDL_MOUSEWHEEL) {
    moveRow(-event.wheel.y);
  } else if (event.type == SDL_MOUSEBUTTONDOWN &&
             event.button.button == SDL_BUTTON_LEFT) {
    const int x = event.button.x, y = event.button.y;
    if (x >= kCollectionX + kCollectionW - 110 &&
        x < kCollectionX + kCollectionW && y >= kCollectionY &&
        y < kCollectionY + 55) {
      collectionsOpen_ = false;
    } else if (x >= kCollectionX + 20 && x < kCollectionX + 110 && y >= 520 &&
               y < 555) {
      beginNaming();
    } else if (x >= kCollectionX + 20 && x < kCollectionX + kCollectionW - 20 &&
               y >= kCollectionRowY &&
               y < kCollectionRowY + kCollectionVisibleRows * kCollectionRowH) {
      const int row =
          collectionScroll_ + (y - kCollectionRowY) / kCollectionRowH;
      if (row >= static_cast<int>(names.size()))
        return;
      if (row != collectionRow_)
        collectionDeleteConfirm_ = -1;
      collectionRow_ = row;
      if (x >= kCollectionX + 20 + 690)
        deleteCollection();
      else if (x >= kCollectionX + 20 + 570)
        toggleCollectionGame();
      else
        selectCollection();
    }
  }
}

// ─── Rendering
// ────────────────────────────────────────────────────────────────

void GameShell::renderHeader() {
  SDL_Rect hdr = {0, 0, kW, kHeaderH};
  SDL_SetRenderDrawColor(renderer_, kColorHeader.r, kColorHeader.g,
                         kColorHeader.b, 255);
  SDL_RenderFillRect(renderer_, &hdr);

  // Bottom separator
  SDL_SetRenderDrawColor(renderer_, 30, 30, 65, 255);
  SDL_RenderDrawLine(renderer_, 0, kHeaderH - 1, kW - 1, kHeaderH - 1);

  const int selectedFamily =
      (currentFilter_ >= 0 && currentFilter_ < kNumSystems)
          ? static_cast<int>(systemFamily(kSystems[currentFilter_]))
          : -1;

  for (int i = 0; i < kNumSystemFamilies + 3; ++i) {
    const bool isAll = (i == 0);
    const bool isDownloaded = (i == kNumSystemFamilies + 1);
    const bool isCollections = (i == kNumSystemFamilies + 2);
    const int family = i - 1;
    const bool active = isAll           ? currentFilter_ == -1
                        : isDownloaded  ? currentFilter_ == kNumSystems
                        : isCollections ? currentFilter_ == kNumSystems + 1
                                        : family == selectedFamily;
    const bool open =
        !isAll && !isDownloaded && !isCollections && family == openFamily_;
    const SDL_Rect &r = filterBtnRects_[i];

    SDL_Color bg = isDownloaded && active ? SDL_Color{25, 110, 65, 255}
                   : active               ? kColorFiltAct
                   : open                 ? kColorBoxHover
                                          : kColorFiltInact;
    SDL_SetRenderDrawColor(renderer_, bg.r, bg.g, bg.b, 255);
    SDL_RenderFillRect(renderer_, &r);

    if (active || open) {
      SDL_Color ul = isDownloaded ? SDL_Color{70, 200, 120, 255}
                                  : SDL_Color{100, 180, 255, 255};
      SDL_SetRenderDrawColor(renderer_, ul.r, ul.g, ul.b, 255);
      SDL_Rect ulr = {r.x, r.y + r.h - 2, r.w, 2};
      SDL_RenderFillRect(renderer_, &ulr);
    }

    std::string label;
    if (isAll)
      label = "All";
    else if (isDownloaded)
      label = "Downloaded";
    else if (isCollections)
      label = active ? activeCollection_ : "Collections";
    else {
      label = systemFamilyName(static_cast<SystemFamily>(family));
      if (active)
        label += ": " + std::string(kSysAbbrev[currentFilter_]);
      label += open ? " \xe2\x96\xb4" : " \xe2\x96\xbe";
    }
    SDL_Color tc =
        (active || open) ? SDL_Color{230, 240, 255, 255} : kColorTextDim;
    renderCenteredText(label, r.x, r.y + (r.h - 14) / 2, r.w, tc, fontMd_);
  }
}

void GameShell::renderDropdown() {
  if (openFamily_ < 0 || dropdownItems_.empty())
    return;

  SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer_, 12, 12, 28, 245);
  SDL_RenderFillRect(renderer_, &dropdownPanel_);
  SDL_SetRenderDrawColor(renderer_, 80, 150, 255, 255);
  SDL_RenderDrawRect(renderer_, &dropdownPanel_);

  for (const auto &item : dropdownItems_) {
    const SDL_Rect &r = item.first;
    const SystemType sys = kSystems[item.second];
    const bool selected = item.second == currentFilter_;
    const bool hovered = item.second == hoverDropdown_;
    if (selected || hovered) {
      SDL_Color bg = selected ? kColorBoxSel : kColorBoxHover;
      SDL_SetRenderDrawColor(renderer_, bg.r, bg.g, bg.b, 255);
      SDL_RenderFillRect(renderer_, &r);
    }
    const SDL_Color badge = sysBadgeColor(sys);
    SDL_SetRenderDrawColor(renderer_, badge.r, badge.g, badge.b, 255);
    SDL_Rect swatch = {r.x + 6, r.y + 7, 12, 12};
    SDL_RenderFillRect(renderer_, &swatch);
    renderText(GameLibrary::systemName(sys), r.x + 26, r.y + 6,
               selected ? kColorTextPri : kColorTextDim, fontMd_, r.w - 32);
  }
}

// Five-pointed star vertices (outer/inner alternating, top point first).
static void starVertices(int cx, int cy, int outer, double xs[10],
                         double ys[10]) {
  constexpr double kPi = 3.14159265358979323846;
  for (int i = 0; i < 10; ++i) {
    const double angle = -kPi / 2 + i * kPi / 5;
    const double radius = (i % 2) ? outer * 0.4 : outer;
    xs[i] = cx + radius * std::cos(angle);
    ys[i] = cy + radius * std::sin(angle);
  }
}

// Scanline-fill a five-pointed star with the renderer's current draw colour.
static void fillStar(SDL_Renderer *renderer, int cx, int cy, int outer) {
  double xs[10], ys[10];
  starVertices(cx, cy, outer, xs, ys);
  for (int y = cy - outer; y <= cy + outer; ++y) {
    const double sy = y + 0.5;
    std::vector<double> hits;
    for (int i = 0; i < 10; ++i) {
      const int j = (i + 1) % 10;
      if ((ys[i] <= sy) != (ys[j] <= sy))
        hits.push_back(xs[i] +
                       (sy - ys[i]) * (xs[j] - xs[i]) / (ys[j] - ys[i]));
    }
    std::sort(hits.begin(), hits.end());
    for (size_t k = 0; k + 1 < hits.size(); k += 2)
      SDL_RenderDrawLine(renderer, static_cast<int>(std::lround(hits[k])), y,
                         static_cast<int>(std::lround(hits[k + 1])), y);
  }
}

static void outlineStar(SDL_Renderer *renderer, int cx, int cy, int outer) {
  double xs[10], ys[10];
  starVertices(cx, cy, outer, xs, ys);
  for (int i = 0; i < 10; ++i) {
    const int j = (i + 1) % 10;
    SDL_RenderDrawLine(renderer, static_cast<int>(std::lround(xs[i])),
                       static_cast<int>(std::lround(ys[i])),
                       static_cast<int>(std::lround(xs[j])),
                       static_cast<int>(std::lround(ys[j])));
  }
}

SDL_Rect GameShell::favoriteStarRect(int idx) const {
  const int row = idx / kCols, col = idx % kCols;
  const int coverX = kGridLeft + col * kSlotW + (kSlotW - kCoverW) / 2;
  const int coverY = kHeaderH + (row - scrollRow_) * kSlotH + kCoverPadTop;
  return {coverX + kCoverW - kStarSize - 2, coverY + 2, kStarSize, kStarSize};
}

bool GameShell::starAtMouse(int idx, int mx, int my) const {
  if (idx < 0 || idx >= static_cast<int>(filteredGames_.size()))
    return false;
  const GameEntry &ge = *filteredGames_[idx];
  if (!canFavoriteGame(ge))
    return false;
  const SDL_Rect r = favoriteStarRect(idx);
  return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h;
}

bool GameShell::canFavoriteGame(const GameEntry &ge) const {
  return DownloadManager::instance().isManagedDownload(ge.romPath,
                                                       ge.downloadUrl) ||
         (ge.system == SystemType::NintendoSwitch2 && !ge.romPath.empty() &&
          fs::exists(ge.romPath));
}

bool GameShell::isGameTile(const GameEntry &ge) const {
  return &ge != &xboxAddEntry_ && &ge != &steamAddEntry_ &&
         &ge != &minecraftEntry_ && &ge != &epicEntry_ &&
         &ge != &androidAddEntry_ &&
         (!isProviderStore(ge.system) || store::isItchOwned(ge));
}

SDL_Rect GameShell::progressRect(int idx) const {
  const int row = idx / kCols, col = idx % kCols;
  const int coverX = kGridLeft + col * kSlotW + (kSlotW - kCoverW) / 2;
  const int coverY = kHeaderH + (row - scrollRow_) * kSlotH + kCoverPadTop;
  return {coverX + 2, coverY + 2, kStarSize, kStarSize};
}

bool GameShell::progressAtMouse(int idx, int mx, int my) const {
  if (idx < 0 || idx >= static_cast<int>(filteredGames_.size()) ||
      !isGameTile(*filteredGames_[idx]))
    return false;
  const SDL_Rect r = progressRect(idx);
  return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h;
}

void GameShell::cycleSelectedProgress() {
  if (xboxPromptActive() || selectedIdx_ < 0 ||
      selectedIdx_ >= static_cast<int>(filteredGames_.size()))
    return;
  cycleProgress(*filteredGames_[selectedIdx_]);
}

void GameShell::cycleProgress(const GameEntry &ge) {
  if (!isGameTile(ge))
    return;
  const GameProgress current = progress_.get(ge);
  const GameProgress next =
      current == GameProgress::Unmarked     ? GameProgress::InProgress
      : current == GameProgress::InProgress ? GameProgress::Complete
                                            : GameProgress::Unmarked;
  std::string error;
  if (!progress_.set(ge, next, error)) {
    std::cerr << "[GameShell] " << error << "\n";
    postShellMessage("Could not save game progress: " + error);
    return;
  }
  const char *label = next == GameProgress::InProgress ? "In progress"
                      : next == GameProgress::Complete ? "Complete"
                                                       : "Unmarked";
  postShellMessage(std::string(label) + ": " + ge.displayName);
}

void GameShell::renderGrid() {
  SDL_Rect gridArea = {0, kHeaderH, kW, kGridH};
  SDL_SetRenderDrawColor(renderer_, kColorBg.r, kColorBg.g, kColorBg.b, 255);
  SDL_RenderFillRect(renderer_, &gridArea);

  if (filteredGames_.empty() || xboxPromptActive()) {
    if (xboxPromptActive()) {
      renderXboxPanel();
      return;
    }
    std::string emptyMessage =
        currentFilter_ == kNumSystems + 1 && searchQuery_.empty()
            ? "Collection is empty. Select All to add games via Collections."
            : "No games found";
    if (storeFilterActive() && searchQuery_.empty()) {
      const SystemType storeSystem = kSystems[currentFilter_];
      if (storeSystem == SystemType::SteamStore ||
          storeSystem == SystemType::EpicStore) {
        const bool steam = storeSystem == SystemType::SteamStore;
        const std::string &status =
            steam ? steamStoreStatus_ : epicStoreStatus_;
        const size_t fetched =
            steam ? steamStoreProgress_.load() : epicStoreProgress_.load();
        emptyMessage = status;
        if (fetched > 0)
          emptyMessage += " (" + std::to_string(fetched) + " games so far)";
      } else {
        emptyMessage =
            "Search has no matches. Clear the search to open this store.";
      }
    }
    renderCenteredText(emptyMessage, 0, kHeaderH + kGridH / 2 - 10, kW,
                       kColorTextDim, fontMd_);
    return;
  }

  SDL_RenderSetClipRect(renderer_, &gridArea);

  constexpr int padTop = kCoverPadTop;
  constexpr int gap1 = 5; // cover → name gap
  constexpr int nameH = 16;
  constexpr int gap2 = 3; // name → badge gap
  constexpr int badgeH = 13;

  int n = static_cast<int>(filteredGames_.size());
  int totalRows = (n + kCols - 1) / kCols;
  int visRows = kGridH / kSlotH + 2; // +2 so partial bottom row is rendered

  for (int row = scrollRow_; row < std::min(totalRows, scrollRow_ + visRows);
       ++row) {
    int sy = kHeaderH + (row - scrollRow_) * kSlotH;
    for (int col = 0; col < kCols; ++col) {
      int idx = row * kCols + col;
      if (idx >= n)
        break;

      const GameEntry &ge = *filteredGames_[idx];
      int sx = kGridLeft + col * kSlotW;

      bool selected = (idx == selectedIdx_);
      bool hovered = (idx == hoverIdx_);

      // Slot background
      SDL_Color bg = selected  ? kColorBoxSel
                     : hovered ? kColorBoxHover
                               : kColorBoxNormal;
      SDL_SetRenderDrawColor(renderer_, bg.r, bg.g, bg.b, 255);
      SDL_Rect slotR = {sx, sy, kSlotW, kSlotH};
      SDL_RenderFillRect(renderer_, &slotR);

      // Cover image
      int coverX = sx + (kSlotW - kCoverW) / 2;
      int coverY = sy + padTop;
      SDL_Rect coverR = {coverX, coverY, kCoverW, kCoverH};

      SDL_Texture *tex = getCoverTexture(ge);
      if (tex) {
        SDL_RenderCopy(renderer_, tex, nullptr, &coverR);
      } else if (&ge == &xboxAddEntry_ || &ge == &steamAddEntry_ ||
                 &ge == &minecraftEntry_ || &ge == &epicEntry_ ||
                 &ge == &androidAddEntry_) {
        // "+" tile — colour keyed to the launcher it opens.
        SDL_Color tileBg, tilePlus;
        if (&ge == &steamAddEntry_) {
          tileBg = {18, 32, 54, 255};
          tilePlus = {90, 160, 220, 255}; // Steam blue
        } else if (&ge == &minecraftEntry_) {
          tileBg = {24, 44, 16, 255};
          tilePlus = {110, 180, 70, 255}; // Minecraft green
        } else if (&ge == &epicEntry_) {
          tileBg = {28, 28, 32, 255};
          tilePlus = {160, 160, 170, 255}; // Epic grey
        } else if (&ge == &androidAddEntry_) {
          tileBg = {18, 45, 28, 255};
          tilePlus = {61, 180, 95, 255};
        } else {
          tileBg = {20, 48, 24, 255};
          tilePlus = {80, 190, 90, 255}; // Xbox green
        }
        SDL_SetRenderDrawColor(renderer_, tileBg.r, tileBg.g, tileBg.b, 255);
        SDL_RenderFillRect(renderer_, &coverR);
        SDL_SetRenderDrawColor(renderer_, tilePlus.r, tilePlus.g, tilePlus.b,
                               255);
        const int cx = coverX + kCoverW / 2, cy = coverY + kCoverH / 2;
        SDL_Rect hBar = {cx - 28, cy - 4, 56, 8};
        SDL_Rect vBar = {cx - 4, cy - 28, 8, 56};
        SDL_RenderFillRect(renderer_, &hBar);
        SDL_RenderFillRect(renderer_, &vBar);
      } else {
        // Coloured placeholder
        SDL_Color pc = sysBadgeColor(ge.system);
        SDL_SetRenderDrawColor(renderer_, pc.r / 2, pc.g / 2, pc.b / 2, 255);
        SDL_RenderFillRect(renderer_, &coverR);
        int si = sysIndex(ge.system);
        if (si >= 0)
          renderCenteredText(kSysAbbrev[si], coverX, coverY + kCoverH / 2 - 7,
                             kCoverW, {200, 210, 240, 255}, fontMd_);
      }

      // Favorite stars are available on downloaded games and local Switch 2
      // games: gold when favorited, a faint outline otherwise.
      const auto &downloads = DownloadManager::instance();
      if (canFavoriteGame(ge)) {
        const bool favorite = downloads.isFavorite(ge.romPath, ge.downloadUrl);
        const bool starHovered = hovered && hoverStar_;
        const SDL_Rect starBg = favoriteStarRect(idx);
        const int cx = starBg.x + starBg.w / 2,
                  cy = starBg.y + starBg.h / 2 + 1;
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, 15, 15, 30, starHovered ? 230 : 170);
        SDL_RenderFillRect(renderer_, &starBg);
        if (favorite) {
          SDL_SetRenderDrawColor(renderer_, 250, 200, 40, 255);
          fillStar(renderer_, cx, cy, 10);
          SDL_SetRenderDrawColor(renderer_, 255, 235, 150, 255);
          outlineStar(renderer_, cx, cy, 10);
        } else {
          if (starHovered)
            SDL_SetRenderDrawColor(renderer_, 250, 200, 40, 255);
          else
            SDL_SetRenderDrawColor(renderer_, 200, 205, 225, 220);
          outlineStar(renderer_, cx, cy, 10);
        }
      }

      const GameProgress progress =
          isGameTile(ge) ? progress_.get(ge) : GameProgress::Unmarked;
      if (isGameTile(ge)) {
        const SDL_Rect marker = progressRect(idx);
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, 15, 15, 30, 210);
        SDL_RenderFillRect(renderer_, &marker);
        const SDL_Color markerColor = progress == GameProgress::Complete
                                          ? SDL_Color{70, 220, 100, 255}
                                      : progress == GameProgress::InProgress
                                          ? SDL_Color{255, 215, 50, 255}
                                          : SDL_Color{200, 205, 225, 255};
        renderCenteredText(progress == GameProgress::Complete     ? "C"
                           : progress == GameProgress::InProgress ? "P"
                                                                  : "-",
                           marker.x, marker.y + 4, marker.w, markerColor,
                           fontMd_);
      }

      if (progress != GameProgress::Unmarked) {
        const SDL_Color color = progress == GameProgress::Complete
                                    ? SDL_Color{70, 220, 100, 255}
                                    : SDL_Color{255, 215, 50, 255};
        SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, 255);
        SDL_Rect b1 = {coverX - 1, coverY - 1, kCoverW + 2, kCoverH + 2};
        SDL_Rect b2 = {coverX - 2, coverY - 2, kCoverW + 4, kCoverH + 4};
        SDL_RenderDrawRect(renderer_, &b1);
        SDL_RenderDrawRect(renderer_, &b2);
      }

      // Draw selection outside the progress border so both remain visible.
      if (selected) {
        SDL_SetRenderDrawColor(renderer_, kColorBorderSel.r, kColorBorderSel.g,
                               kColorBorderSel.b, 255);
        const int offset = progress == GameProgress::Unmarked ? 2 : 3;
        SDL_Rect b1 = {coverX - offset, coverY - offset, kCoverW + 2 * offset,
                       kCoverH + 2 * offset};
        SDL_Rect b2 = {coverX - offset - 1, coverY - offset - 1,
                       kCoverW + 2 * offset + 2, kCoverH + 2 * offset + 2};
        SDL_RenderDrawRect(renderer_, &b1);
        SDL_RenderDrawRect(renderer_, &b2);
      } else if (hovered && progress == GameProgress::Unmarked) {
        SDL_SetRenderDrawColor(renderer_, kColorBorderHov.r, kColorBorderHov.g,
                               kColorBorderHov.b, 255);
        SDL_Rect bh = {coverX - 1, coverY - 1, kCoverW + 2, kCoverH + 2};
        SDL_RenderDrawRect(renderer_, &bh);
      }

      // System badge — small coloured pill at bottom-left of slot
      int si = sysIndex(ge.system);
      if (si >= 0) {
        int badgeX = coverX;
        int badgeY = coverY + kCoverH + gap1 + nameH + gap2;
        int tw = 0, th = 0;
        TTF_SizeUTF8(fontMd_, kSysAbbrev[si], &tw, &th);
        (void)th;
        int bw = tw + 8;
        SDL_Color bc = sysBadgeColor(ge.system);
        SDL_SetRenderDrawColor(renderer_, bc.r / 2, bc.g / 2, bc.b / 2, 200);
        SDL_Rect badgeRect = {badgeX, badgeY, bw, badgeH};
        SDL_RenderFillRect(renderer_, &badgeRect);
        renderText(kSysAbbrev[si], badgeX + 4, badgeY + 1, {220, 225, 240, 255},
                   fontMd_);
        if (ownedInStore(ge)) {
          const int ownedX = badgeX + bw + 4;
          int ow = 0, oh = 0;
          TTF_SizeUTF8(fontMd_, "OWNED", &ow, &oh);
          SDL_Rect ownedRect = {ownedX, badgeY, ow + 8, badgeH};
          SDL_SetRenderDrawColor(renderer_, 30, 110, 50, 220);
          SDL_RenderFillRect(renderer_, &ownedRect);
          renderText("OWNED", ownedX + 4, badgeY + 1, {210, 255, 215, 255},
                     fontMd_);
        }
      }

      // Achievement progress bar (Steam / Xbox) under the badge row
      if (ge.achievementPercent >= 0) {
        const int pct = std::min(100, ge.achievementPercent);
        const int barY = sy + kSlotH - 8;
        SDL_Rect track = {coverX, barY, kCoverW, 5};
        SDL_SetRenderDrawColor(renderer_, 40, 44, 60, 255);
        SDL_RenderFillRect(renderer_, &track);
        const SDL_Color fill = pct >= 100 ? SDL_Color{240, 190, 60, 255}
                                          : SDL_Color{80, 190, 90, 255};
        SDL_Rect filled = {coverX, barY, kCoverW * pct / 100, 5};
        SDL_SetRenderDrawColor(renderer_, fill.r, fill.g, fill.b, 255);
        SDL_RenderFillRect(renderer_, &filled);

        // Percentage label, right-aligned on the badge row
        const std::string label = std::to_string(pct) + "%";
        int lw = 0, lh = 0;
        TTF_SizeUTF8(fontMd_, label.c_str(), &lw, &lh);
        (void)lh;
        renderText(label, coverX + kCoverW - lw,
                   coverY + kCoverH + gap1 + nameH + gap2 + 1, fill, fontMd_);
      }

      // Game name (centred, clipped to slot width)
      int nameY = coverY + kCoverH + gap1;
      SDL_Color nc = selected ? kColorTextPri : kColorTextDim;
      renderCenteredText(ge.displayName, sx, nameY, kSlotW, nc, fontSm_);
      if (const auto *group = sourceGroupFor(ge);
          group && group->sources.size() > 1) {
        const std::string count =
            std::to_string(group->sources.size()) + " sources";
        SDL_Rect badge = {coverX + 12, coverY + kCoverH - 24, kCoverW - 24, 20};
        SDL_SetRenderDrawColor(renderer_, 12, 30, 65, 240);
        SDL_RenderFillRect(renderer_, &badge);
        renderCenteredText(count, badge.x, badge.y + 3, badge.w, kColorTextPri,
                           fontMd_);
      }
    }
  }

  SDL_RenderSetClipRect(renderer_, nullptr);
}

void GameShell::renderInfoBar() {
  int barY = kH - kInfoH;
  SDL_Rect bar = {0, barY, kW, kInfoH};
  SDL_SetRenderDrawColor(renderer_, kColorInfo.r, kColorInfo.g, kColorInfo.b,
                         255);
  SDL_RenderFillRect(renderer_, &bar);

  SDL_SetRenderDrawColor(renderer_, 30, 30, 65, 255);
  SDL_RenderDrawLine(renderer_, 0, barY, kW - 1, barY);

  if (!filteredGames_.empty() &&
      selectedIdx_ < static_cast<int>(filteredGames_.size())) {
    const GameEntry &ge = *filteredGames_[selectedIdx_];
    renderText(ge.displayName, 20, barY + 7, kColorTextPri, fontLg_,
               kW / 2 - 30);
    std::string sysName = "\xe2\x80\xa2 " + GameLibrary::systemName(ge.system);
    if (store::isItchOwned(ge))
      sysName += " - Owned; Enter opens game page";
    else if (ge.romPath == "ITCH_ACCOUNT" && !itchStatus_.empty())
      sysName = itchStatus_;
    if (const auto *group = sourceGroupFor(ge);
        group && group->sources.size() > 1)
      sysName =
          std::to_string(group->sources.size()) + " sources - Enter to choose";
    renderText(sysName, kW / 2, barY + 11, kColorTextDim, fontMd_);
  }

  renderText(
      "Arrows: Navigate   Enter / Double-click: Play   PgUp/PgDn: Page   "
      "Ctrl+F: Search   F / Y: Favorite   P / L3: Progress   "
      "N / X: Online   F1: Controller setup   F3 / R3: Collections   "
      "F2: Macros   Esc: Exit",
      20, barY + kInfoH - 16, kColorTextDim, fontSm_, kW - 225);
  const SDL_Rect setupButton = setupButtonRect();
  SDL_SetRenderDrawColor(renderer_, 35, 55, 90, 255);
  SDL_RenderFillRect(renderer_, &setupButton);
  renderText("F4 / Back: Setup & Activity", setupButton.x + 6,
             setupButton.y + 3, kColorTextPri, fontSm_, setupButton.w - 12);

  std::string toast;
  if (currentShellMessage(toast)) {
    SDL_Surface *surface = TTF_RenderUTF8_Blended_Wrapped(
        fontMd_, toast.c_str(), {255, 235, 200, 255}, 780);
    if (surface) {
      SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer_, surface);
      if (texture) {
        const int visibleHeight = std::min(surface->h, 96);
        const bool truncated = surface->h > visibleHeight;
        const int height = visibleHeight + 12 + (truncated ? 20 : 0);
        SDL_Rect tr = {kW / 2 - 400, barY - height - 6, 800, height};
        SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer_, 150, 60, 20, 235);
        SDL_RenderFillRect(renderer_, &tr);
        SDL_Rect sourceRect = {0, 0, surface->w, visibleHeight};
        SDL_Rect textRect = {tr.x + 10, tr.y + 6, surface->w, visibleHeight};
        SDL_RenderCopy(renderer_, texture, &sourceRect, &textRect);
        if (truncated)
          renderText("F4 / Back: read full details in Activity", tr.x + 10,
                     tr.y + visibleHeight + 9, {255, 235, 200, 255}, fontSm_);
        SDL_DestroyTexture(texture);
      } else
        std::cerr << "[GameShell] Could not render notification texture: "
                  << SDL_GetError() << "\n";
      SDL_FreeSurface(surface);
    } else
      std::cerr << "[GameShell] Could not render notification text: "
                << TTF_GetError() << "\n";
  }

  // Controller indicator (right-aligned)
  if (!ctrlName_.empty()) {
    std::string ctrlLabel = "\xf0\x9f\x8e\xae  " + ctrlName_;
    renderText(ctrlLabel, kW - 360, barY + 11, {80, 210, 120, 255}, fontMd_,
               340);
  }
}

void GameShell::requestOnlinePlay(
    const GameEntry &game,
    std::optional<RetroArchNetplaySession> &session) {
  if (supportsRetroArchNetplay(game.system)) {
    session = runNetplayPrompt(game);
    return;
  }

  if (const auto guide = freeOnlineServiceGuide(game.system)) {
    postShellMessage(std::string("Opening ") + guide->name +
                     " instructions; game and emulator support varies.");
    openBrowserPage(guide->url, std::string(guide->name) + " setup guide");
    return;
  }

  postShellMessage("No verified free online-play path is configured for " +
                   GameLibrary::systemName(game.system) + ".");
}

// Returns -1 for the previous-page arrow, 1 for next-page, 0 for no hit.
int GameShell::pageButtonAtMouse(int mx, int my) const {
  if (pageCount() <= 1 || xboxPromptActive())
    return 0;
  const int y = kH - kInfoH - 30;
  const SDL_Rect prev = {10, y, 30, 26};
  const SDL_Rect next = {200, y, 30, 26};
  auto hit = [&](const SDL_Rect &r) {
    return mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h;
  };
  if (hit(prev))
    return -1;
  if (hit(next))
    return 1;
  return 0;
}

void GameShell::renderPageIndicator() {
  if (pageCount() <= 1 || xboxPromptActive())
    return;
  const int y = kH - kInfoH - 30;
  SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
  SDL_Rect panel = {6, y - 2, 228, 30};
  SDL_SetRenderDrawColor(renderer_, 20, 25, 45, 235);
  SDL_RenderFillRect(renderer_, &panel);
  const SDL_Rect prev = {10, y, 30, 26};
  const SDL_Rect next = {200, y, 30, 26};
  const bool hasPrev = page_ > 0;
  const bool hasNext = page_ + 1 < pageCount();
  SDL_SetRenderDrawColor(renderer_, 50, 55, 95, 255);
  SDL_RenderFillRect(renderer_, &prev);
  SDL_RenderFillRect(renderer_, &next);
  renderCenteredText("<", prev.x, prev.y + 3, prev.w,
                     hasPrev ? kColorTextPri : kColorTextDim, fontMd_);
  renderCenteredText(">", next.x, next.y + 3, next.w,
                     hasNext ? kColorTextPri : kColorTextDim, fontMd_);
  renderCenteredText("Page " + std::to_string(page_ + 1) + " of " +
                         std::to_string(pageCount()),
                     prev.x + prev.w, y + 4, next.x - prev.x - prev.w,
                     kColorTextPri, fontMd_);
}

void GameShell::renderDownloadStatus() {
  const auto status = DownloadManager::instance().status();
  if (!status.active && status.waiting == 0)
    return;

  SDL_Rect panel = {kW - 420, kH - kInfoH - 66, 410, 58};
  SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer_, 20, 25, 45, 235);
  SDL_RenderFillRect(renderer_, &panel);
  std::string label = status.active ? (status.total == -2 ? "Assembling: "
                                       : status.total < 0 ? "Extracting: "
                                                          : "Downloading: ") +
                                          status.name
                                    : "Waiting for downloads";
  renderText(label, panel.x + 8, panel.y + 5, kColorTextPri, fontMd_,
             panel.w - 16);
  std::string detail;
  if (status.active && (status.total > 0 || status.total == -1)) {
    SDL_Rect bg = {panel.x + 8, panel.y + 30, 245, 10};
    SDL_SetRenderDrawColor(renderer_, 60, 60, 90, 255);
    SDL_RenderFillRect(renderer_, &bg);
    SDL_Rect fill = bg;
    if (status.total == -1 && status.received < 0) {
      fill.w = bg.w / 4;
      fill.x += static_cast<int>((SDL_GetTicks() / 10) % (bg.w - fill.w + 1));
      detail = "Working...";
    } else {
      const int pct =
          status.total == -1
              ? static_cast<int>(std::min(100LL, status.received))
              : std::max(
                    0, std::min(100, static_cast<int>(100.0 * status.received /
                                                      status.total)));
      detail = std::to_string(pct) + "%";
      fill.w = bg.w * pct / 100;
    }
    SDL_SetRenderDrawColor(renderer_, 80, 140, 240, 255);
    SDL_RenderFillRect(renderer_, &fill);
  } else if (status.active && status.total == 0) {
    detail = std::to_string(status.received / (1024 * 1024)) + " MB";
  }
  if (status.waiting > 0)
    detail += (detail.empty() ? "" : "  |  ") + std::to_string(status.waiting) +
              " queued";
  renderText(detail, panel.x + 260, panel.y + 27, kColorTextDim, fontSm_,
             panel.w - 268);
}

void GameShell::toggleSelectedFavorite() {
  if (selectedIdx_ < 0 ||
      selectedIdx_ >= static_cast<int>(filteredGames_.size()))
    return;
  toggleFavorite(*filteredGames_[selectedIdx_]);
}

void GameShell::toggleFavorite(const GameEntry &ge) {
  auto &downloads = DownloadManager::instance();
  if (!canFavoriteGame(ge)) {
    postShellMessage("Only downloaded games and local Switch 2 games can be "
                     "favorited: " +
                     ge.displayName);
    return;
  }
  const bool favorite = !downloads.isFavorite(ge.romPath, ge.downloadUrl);
  if (!downloads.setFavorite(ge.romPath, ge.downloadUrl, favorite)) {
    postShellMessage("Could not update favorite: " + ge.displayName);
    return;
  }
  postShellMessage(favorite ? "Favorited (never deleted to free space): " +
                                  ge.displayName
                            : "Unfavorited: " + ge.displayName);
  if (favoritesOnly_ && !favorite)
    rebuildFilter();
}

static const char *readinessLabel(ReadinessState state) {
  switch (state) {
  case ReadinessState::Ready:
    return "Ready";
  case ReadinessState::NeedsSetup:
    return "Needs setup";
  case ReadinessState::Optional:
    return "Optional";
  case ReadinessState::NotChecked:
    return "Not checked";
  case ReadinessState::Checking:
    return "Checking";
  case ReadinessState::Waiting:
    return "Waiting for code";
  }
  return "Not checked";
}

SDL_Rect GameShell::setupButtonRect() const {
  return {kW - 200, kH - 24, 190, 22};
}

void GameShell::refreshSetupHistory() {
  const uint64_t selected =
      setupRow_ >= 0 && setupRow_ < static_cast<int>(setupHistory_.size())
          ? setupHistory_[setupRow_].id
          : 0;
  setupHistory_ = shellNotificationHistory();
  if (!setupActivity_)
    return;
  const auto found = std::find_if(setupHistory_.begin(), setupHistory_.end(),
                                  [selected](const ShellNotification &item) {
                                    return item.id == selected;
                                  });
  setupRow_ =
      found != setupHistory_.end()
          ? static_cast<int>(found - setupHistory_.begin())
          : std::clamp(setupRow_, 0,
                       std::max(0, static_cast<int>(setupHistory_.size()) - 1));
}

void GameShell::refreshReadiness() {
  if (readinessJob_.valid()) {
    setupStatus_ = "A check is still running. You can continue browsing.";
    return;
  }
  readinessCancel_ = false;
  readinessProgress_ = 0;
  setupStatus_ = "Checking local readiness in the background...";
  const std::string covers = coversDir_;
  std::vector<SystemType> systems;
  if (setupSource_)
    systems.push_back(*setupSource_);
  else if (selectedIdx_ >= 0 &&
           selectedIdx_ < static_cast<int>(filteredGames_.size())) {
    const auto *game = filteredGames_[selectedIdx_];
    const auto add = [&](const GameEntry &source) {
      if (modern_console::supports(source.system) &&
          std::find(systems.begin(), systems.end(), source.system) ==
              systems.end())
        systems.push_back(source.system);
    };
    if (const auto *group = sourceGroupFor(*game))
      for (const auto *source : group->sources)
        add(*source);
    else
      add(*game);
  }
  readinessTotal_ = kLocalReadinessChecks + 2 * systems.size() + 1;
  const OracleDBConfig database = dbCfg_;
  try {
    readinessJob_ =
        std::async(std::launch::async, [this, covers, systems, database] {
          auto checks = checkLibraryReadiness(covers, readinessCancel_,
                                              &readinessProgress_);
          auto modern = checkModernConsoleReadiness(systems, readinessCancel_,
                                                    &readinessProgress_);
          checks.insert(checks.end(), std::make_move_iterator(modern.begin()),
                        std::make_move_iterator(modern.end()));
          const auto access = checkDatabaseAccess(database, readinessCancel_);
          ReadinessCheck check{
              "Remote library database access (optional)",
              ReadinessState::NotChecked, access.detail,
              "https://github.com/Geckoboy-jo/OmniCon-mk-II#dependencies"};
          switch (access.state) {
          case DatabaseAccessState::Unconfigured:
            check.state = ReadinessState::Optional;
            break;
          case DatabaseAccessState::Ready:
            check.state = ReadinessState::Ready;
            break;
          case DatabaseAccessState::Denied:
          case DatabaseAccessState::Unavailable:
            check.state = ReadinessState::NeedsSetup;
            break;
          case DatabaseAccessState::Unverified:
          case DatabaseAccessState::Cancelled:
            break;
          }
          checks.push_back(std::move(check));
          ++readinessProgress_;
          return checks;
        });
  } catch (const std::system_error &error) {
    setupStatus_ =
        std::string("Cannot start readiness checks: ") + error.what();
    postShellMessage(setupStatus_);
  }
}

void GameShell::pollReadiness() {
  if (!readinessJob_.valid() || readinessJob_.wait_for(std::chrono::seconds(
                                    0)) != std::future_status::ready)
    return;
  try {
    auto checks = readinessJob_.get();
    if (readinessCancel_) {
      if (setupOpen_)
        refreshReadiness();
      return;
    }
    readinessChecks_ = std::move(checks);
    updateProviderReadiness();
    if (!setupActivity_)
      setupRow_ = std::clamp(
          setupRow_, 0,
          std::max(0, static_cast<int>(readinessChecks_.size()) - 1));
    readinessCompletedAt_ = SDL_GetTicks();
    setupStatus_ =
        "Checks complete. Optional services never block local browsing.";
    focusSetupSource();
    const bool missingRuntime = std::any_of(
        readinessChecks_.begin(), readinessChecks_.end(),
        [](const ReadinessCheck &check) { return check.automaticInstall; });
    if (automaticDependencySetup_ && setupOpen_ &&
        !dependencyInstallAttempted_ && missingRuntime)
      installDependencies();
    else if (dependencyInstallAttempted_ && dependencyInstallPid_ <= 0)
      setupStatus_ =
          dependencyInstallStatus_ +
          (missingRuntime
               ? " Dependencies remain missing; select a missing "
                 "tool/core row and retry."
               : " Runtime dependency checks passed. See BIOS/firmware "
                 "details for files you must supply.");
  } catch (const std::exception &error) {
    setupStatus_ = std::string("Readiness check failed: ") + error.what();
    postShellMessage(setupStatus_);
  }
}

void GameShell::installDependencies() {
  if (!automaticDependencySetup_ || dependencyInstallPid_ > 0)
    return;
  dependencyInstallAttempted_ = true;
  dependencyLogOffset_ = 0;
  dependencyPendingLine_.clear();
  dependencyLogError_ = false;
  std::string error;
  dependencyInstallPid_ = startDependencyInstall(dependencyInstallLog_, error);
  if (dependencyInstallPid_ < 0) {
    dependencyInstallStatus_ = error;
    setupStatus_ = error;
    postShellMessage(error);
    return;
  }
  dependencyInstallStatus_ =
      "Installing missing runtime tools and default cores...";
  setupStatus_ = dependencyInstallStatus_;
  postShellMessage(dependencyInstallStatus_ + " Log: " + dependencyInstallLog_);
  for (auto &check : readinessChecks_)
    if (check.automaticInstall)
      check.state = ReadinessState::Checking;
}

void GameShell::pollDependencyInstall() {
  if (dependencyInstallPid_ <= 0)
    return;
  const auto publishProgress = [&](const std::string &text, bool flush) {
    dependencyPendingLine_ += text;
    std::replace(dependencyPendingLine_.begin(), dependencyPendingLine_.end(),
                 '\r', '\n');
    size_t end;
    while ((end = dependencyPendingLine_.find('\n')) != std::string::npos) {
      const std::string line = dependencyPendingLine_.substr(0, end);
      dependencyPendingLine_.erase(0, end + 1);
      if (!line.empty()) {
        dependencyInstallStatus_ = redactShellDiagnostics(line);
        postShellMessage("Dependencies: " + dependencyInstallStatus_);
      }
    }
    if (!dependencyPendingLine_.empty() &&
        (flush || dependencyPendingLine_.size() > 4096)) {
      dependencyInstallStatus_ = redactShellDiagnostics(dependencyPendingLine_);
      postShellMessage("Dependencies: " + dependencyInstallStatus_);
      dependencyPendingLine_.clear();
    }
  };
  const auto readProgress = [&](bool finished) {
    const auto reportError = [&] {
      if (!dependencyLogError_) {
        dependencyLogError_ = true;
        postShellMessage("Cannot read dependency progress log: " +
                         dependencyInstallLog_ + ". See the full log.");
      }
    };
    std::ifstream log(dependencyInstallLog_, std::ios::binary);
    if (!log) {
      reportError();
      return;
    }
    constexpr std::streamoff maxFinalOutput = 64 * 1024;
    bool skipFragment = false;
    bool truncated = false;
    if (finished) {
      log.seekg(0, std::ios::end);
      const std::streamoff size = log.tellg();
      if (size < 0) {
        reportError();
        return;
      }
      if (size - dependencyLogOffset_ > maxFinalOutput) {
        dependencyLogOffset_ = size - maxFinalOutput;
        dependencyPendingLine_.clear();
        skipFragment = true;
        truncated = true;
      }
    }
    log.seekg(dependencyLogOffset_);
    const size_t limit = finished ? maxFinalOutput : 4096;
    size_t read = 0;
    char buffer[4096];
    while (log && read < limit) {
      log.read(buffer, sizeof(buffer));
      const size_t count = static_cast<size_t>(log.gcount());
      dependencyLogOffset_ += count;
      read += count;
      std::string text(buffer, count);
      if (skipFragment) {
        const auto end = text.find_first_of("\r\n");
        if (end == std::string::npos)
          continue;
        text.erase(0, end + 1);
        skipFragment = false;
      }
      publishProgress(text, false);
    }
    if (log.bad() || (log.fail() && !log.eof()))
      reportError();
    if (finished)
      publishProgress("", true);
    if (truncated)
      postShellMessage("Dependency output truncated in Activity; showing the "
                       "last 64 KiB. Full log: " +
                       dependencyInstallLog_);
  };
  readProgress(false);
  int status = 0;
  const pid_t result = waitpid(dependencyInstallPid_, &status, WNOHANG);
  const int waitError = result < 0 ? errno : 0;
  if (result == 0 || waitError == EINTR)
    return;
  readProgress(true);
  if (result < 0)
    dependencyInstallStatus_ = "Cannot read dependency installer status: " +
                               std::string(std::strerror(waitError));
  else if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
    dependencyInstallStatus_ = "Installer finished; rechecking dependencies.";
  else
    dependencyInstallStatus_ =
        WIFEXITED(status)
            ? "Dependency install failed (exit " +
                  std::to_string(WEXITSTATUS(status)) +
                  "). Check network/package permissions; retry the missing row."
            : "Dependency installer was interrupted. Check its log before "
              "retrying.";
  dependencyInstallPid_ = -1;
  setupStatus_ = dependencyInstallStatus_;
  postShellMessage(dependencyInstallStatus_ +
                   " Full log: " + dependencyInstallLog_);
  if (readinessJob_.valid())
    readinessCancel_ = true;
  else
    refreshReadiness();
}

void GameShell::updateProviderReadiness() {
  if (readinessChecks_.empty())
    return;
  const auto update = [&](ReadinessCheck check) {
    const auto found =
        std::find_if(readinessChecks_.begin(), readinessChecks_.end(),
                     [&](const ReadinessCheck &current) {
                       return current.name == check.name;
                     });
    if (found == readinessChecks_.end())
      readinessChecks_.push_back(std::move(check));
    else
      *found = std::move(check);
  };
  update({"Steam library (optional)",
          steamLoading_            ? ReadinessState::Checking
          : steamRefreshFailed_    ? ReadinessState::NeedsSetup
          : ownedSteamIds_.empty() ? ReadinessState::Optional
                                   : ReadinessState::Ready,
          steamLoading_ ? "Steam library refresh is running."
                        : "Imported Steam games: " +
                              std::to_string(ownedSteamIds_.size()) +
                              "\nUse the Steam account tile to connect "
                              "or refresh. No account is required for "
                              "local browsing.\n" +
                              steamAccountStatus_,
          "https://github.com/Geckoboy-jo/OmniCon-mk-II#steam-library", "",
          false, ReadinessAction::SteamAccount});
  update({"Epic / Legendary (optional)",
          epicState_ == EpicState::Loading       ? ReadinessState::Checking
          : epicRefreshFailed_                   ? ReadinessState::NeedsSetup
          : epicState_ == EpicState::Ready       ? ReadinessState::Ready
          : epicState_ == EpicState::WaitingCode ? ReadinessState::Waiting
                                                 : ReadinessState::NeedsSetup,
          epicState_ == EpicState::NoLegendary
              ? "Legendary is not installed. See the README dependency "
                "instructions, then connect through the Epic tile."
          : epicState_ == EpicState::WaitingCode
              ? "Finish sign-in in the browser, copy the returned "
                "page text, then choose Paste Epic code (or Ctrl+V)."
          : epicState_ == EpicState::Loading
              ? "Signing in / fetching your owned Epic library..."
              : "Use the Epic tile for account connection and refresh. "
                "The store catalog is separate from your owned library.\n" +
                    epicStatus_,
          "https://github.com/legendary-gl/legendary#installation",
          epicState_ == EpicState::NoLegendary
              ? "bash scripts/install_deps.sh --runtime"
              : "",
          false, ReadinessAction::EpicAccount});
  update({"itch.io account (optional)",
          itchState_ == ItchState::Loading       ? ReadinessState::Checking
          : itchRefreshFailed_                   ? ReadinessState::NeedsSetup
          : itchState_ == ItchState::Ready       ? ReadinessState::Ready
          : itchState_ == ItchState::WaitingCode ? ReadinessState::Waiting
                                                 : ReadinessState::NeedsSetup,
          itchStatus_.empty()
              ? "A registered OMNICON_ITCH_CLIENT_ID and your own "
                "authorization are required. Use the itch.io account "
                "tile. Owned games open their official pages."
              : itchStatus_,
          "https://itch.io/docs/api/oauth", "", false,
          ReadinessAction::ItchAccount});
  for (const auto &provider : providerStoreInfos())
    update(
        {std::string(provider.name) + " official app", ReadinessState::Optional,
         "Open the official launcher/app setup page to download the supported "
         "client for your desktop. Installation and login happen in that "
         "provider's app, not automatically in OmniCon.\n"
         "This shortcut does not import an owned or installed library. "
         "For itch.io owned games, use the separate itch.io account row.",
         provider.setupUrl});
}

void GameShell::openLauncherSetup(SystemType system) {
  if (!modern_console::supports(system)) {
    setupStatus_ = "Launcher setup is not supported for this console; follow "
                   "the message guidance.";
    postShellMessage(setupStatus_);
    return;
  }
  if (readinessJob_.valid())
    readinessCancel_ = true;
  openSetup(setupOpen_ && setupFirstRun_, system);
}

void GameShell::focusSetupSource() {
  if (!setupSourceFocusPending_ || !setupSource_ || setupActivity_ ||
      readinessJob_.valid())
    return;
  const auto found =
      std::find_if(readinessChecks_.begin(), readinessChecks_.end(),
                   [&](const ReadinessCheck &check) {
                     return check.sourceSystem == setupSource_;
                   });
  if (found == readinessChecks_.end()) {
    setupStatus_ = "Requested launcher diagnostics are unavailable. Refresh "
                   "Setup to retry.";
    postShellMessage(setupStatus_, *setupSource_);
  } else {
    setupRow_ = static_cast<int>(found - readinessChecks_.begin());
    setupDetailScroll_ = 0;
  }
  setupSourceFocusPending_ = false;
}

void GameShell::openSetup(bool firstRun, std::optional<SystemType> source) {
  setupSource_ = source;
  setupSourceFocusPending_ = source.has_value();
  setupOpen_ = true;
  setupFirstRun_ = firstRun;
  setupActivity_ = false;
  setupRow_ = 0;
  setupDetailScroll_ = 0;
  setupStickDirection_ = 0;
  ctrlRepeatBtn_ = -1;
  ctrlStickDir_ = -1;
  openFamily_ = -1;
  if (searchActive_)
    SDL_StopTextInput();
  refreshSetupHistory();
  refreshReadiness();
}

void GameShell::closeSetup() {
  if (setupFirstRun_) {
    std::string error;
    if (!rememberSetupSeen(error))
      postShellMessage("Could not remember first-run setup: " + error);
  }
  setupFirstRun_ = false;
  setupOpen_ = false;
  setupSource_.reset();
  setupSourceFocusPending_ = false;
  readinessCancel_ = true;
  if (setupDetailTexture_)
    SDL_DestroyTexture(setupDetailTexture_);
  setupDetailTexture_ = nullptr;
  setupDetailText_.clear();
  if (searchActive_)
    SDL_StartTextInput();
}

std::string GameShell::setupDetails() const {
  if (setupActivity_) {
    if (setupRow_ < 0 || setupRow_ >= static_cast<int>(setupHistory_.size()))
      return "No activity yet. New messages remain here after their "
             "notifications expire.";
    const auto &item = setupHistory_[setupRow_];
    std::string detail = item.message;
    if (item.retryDownload)
      detail += "\n\nRecovery: Enter / A retries this exact download.\nGame: " +
                item.retryDownload->name +
                "\nSystem: " + item.retryDownload->system +
                "\nURL: " + item.retryDownload->url;
    else if (item.recoveryAction)
      detail += "\n\nRecovery: Enter / A: " + setupActionLabel() +
                "\nTargets this message's provider using its current account "
                "state, not the selected game. Loading actions are disabled.";
    else if (item.launcherSetup)
      detail +=
          "\n\nRecovery: Enter / A: " + setupActionLabel() +
          "\nRechecks this console and focuses its launcher/firmware row, "
          "regardless of the selected game. No game or emulator is started.";
    else
      detail += "\n\nNo direct retry action. Follow the message guidance or "
                "return to the affected provider/game.";
    return redactShellDiagnostics(detail);
  }
  if (setupSourceFocusPending_ && setupSource_)
    return "Launcher setup for " + GameLibrary::systemName(*setupSource_) +
           (readinessJob_.valid()
                ? " is being checked. Its launcher/firmware row will be "
                  "selected when checks finish. "
                : " checks are unavailable; Refresh to retry. ") +
           "You can close this panel without waiting; no emulator is started.";
  if (setupRow_ < 0 || setupRow_ >= static_cast<int>(readinessChecks_.size()))
    return "Local checks are running. You can close this panel and browse "
           "without waiting.";
  const auto &check = readinessChecks_[setupRow_];
  return redactShellDiagnostics(
      check.name + "\nStatus: " + readinessLabel(check.state) + "\n\n" +
      (check.required ? "Required for saving.\n"
                      : "Optional/advisory; does not block browsing.\n") +
      check.detail +
      (check.setupCommand.empty()
           ? ""
           : "\n\nSetup command (manual, from the repository):\n" +
                 check.setupCommand) +
      (check.helpUrl.empty() ? "" : "\n\nDocumentation: " + check.helpUrl) +
      "\n\nEnter / A: " + setupActionLabel());
}

std::optional<ReadinessAction> GameShell::selectedSetupAction() const {
  if (setupActivity_) {
    if (setupRow_ < 0 || setupRow_ >= static_cast<int>(setupHistory_.size()) ||
        !setupHistory_[setupRow_].recoveryAction)
      return std::nullopt;
    switch (*setupHistory_[setupRow_].recoveryAction) {
    case ShellRecoveryAction::SteamLibrary:
      return ReadinessAction::SteamAccount;
    case ShellRecoveryAction::EpicAccount:
      return ReadinessAction::EpicAccount;
    case ShellRecoveryAction::ItchAccount:
      return ReadinessAction::ItchAccount;
    }
    return std::nullopt;
  }
  return setupRow_ < 0 || setupRow_ >= static_cast<int>(readinessChecks_.size())
             ? std::nullopt
             : std::optional<ReadinessAction>{
                   readinessChecks_[setupRow_].action};
}

std::string GameShell::setupActionLabel() const {
  if (!setupActivity_ && setupSourceFocusPending_)
    return readinessJob_.valid() ? "Checking launcher..." : "Refresh checks: R";
  if (setupActivity_ && setupRow_ >= 0 &&
      setupRow_ < static_cast<int>(setupHistory_.size()) &&
      setupHistory_[setupRow_].launcherSetup) {
    const auto system = *setupHistory_[setupRow_].launcherSetup;
    return modern_console::supports(system)
               ? "Open " + GameLibrary::systemName(system) + " setup"
               : "Launcher setup unavailable";
  }
  if (setupActivity_ && setupRow_ >= 0 &&
      setupRow_ < static_cast<int>(setupHistory_.size()) &&
      setupHistory_[setupRow_].retryDownload)
    return "Retry download";
  const auto action = selectedSetupAction();
  if (!action)
    return setupActivity_ ? "No direct retry" : "Checking...";
  switch (*action) {
  case ReadinessAction::SteamAccount:
    return steamLoading_            ? "Loading Steam..."
           : ownedSteamIds_.empty() ? "Load Steam library"
                                    : "Refresh Steam library";
  case ReadinessAction::EpicAccount:
    switch (epicState_) {
    case EpicState::NoLegendary:
      return "Installation help";
    case EpicState::SignedOut:
      return "Sign in to Epic";
    case EpicState::WaitingCode:
      return "Paste Epic code";
    case EpicState::Loading:
      return "Loading Epic...";
    case EpicState::Ready:
      return "Refresh Epic library";
    }
    break;
  case ReadinessAction::ItchAccount:
    switch (itchState_) {
    case ItchState::SignedOut:
      return "Sign in to itch.io";
    case ItchState::WaitingCode:
      return "Paste itch.io code";
    case ItchState::Loading:
      return "Loading itch.io...";
    case ItchState::Ready:
      return "Refresh itch.io library";
    }
    break;
  case ReadinessAction::Documentation:
    return readinessChecks_[setupRow_].helpUrl.empty() ? "No setup action"
                                                       : "Open setup help";
  case ReadinessAction::RuntimeDependencies:
    return dependencyInstallPid_ > 0   ? "Installing dependencies..."
           : automaticDependencySetup_ ? "Retry dependency install"
                                       : "Open setup help";
  }
  return "No setup action";
}

bool GameShell::setupActionAvailable() const {
  if (!setupActivity_ && setupSourceFocusPending_)
    return false;
  if (setupActivity_ && setupRow_ >= 0 &&
      setupRow_ < static_cast<int>(setupHistory_.size()) &&
      setupHistory_[setupRow_].launcherSetup)
    return modern_console::supports(*setupHistory_[setupRow_].launcherSetup);
  if (setupActivity_ && setupRow_ >= 0 &&
      setupRow_ < static_cast<int>(setupHistory_.size()) &&
      setupHistory_[setupRow_].retryDownload)
    return true;
  const auto action = selectedSetupAction();
  if (!action)
    return false;
  switch (*action) {
  case ReadinessAction::SteamAccount:
    return !steamLoading_;
  case ReadinessAction::EpicAccount:
    return epicState_ != EpicState::Loading;
  case ReadinessAction::ItchAccount:
    return itchState_ != ItchState::Loading;
  case ReadinessAction::Documentation:
    return !readinessChecks_[setupRow_].helpUrl.empty();
  case ReadinessAction::RuntimeDependencies:
    return dependencyInstallPid_ <= 0;
  }
  return false;
}

void GameShell::copySetupCommand() {
  if (!setupActivity_ && setupSourceFocusPending_) {
    setupStatus_ = "Wait for the requested launcher checks before copying "
                   "a setup command.";
    return;
  }
  if (setupActivity_ || setupRow_ < 0 ||
      setupRow_ >= static_cast<int>(readinessChecks_.size()) ||
      readinessChecks_[setupRow_].setupCommand.empty()) {
    setupStatus_ =
        "No setup command for this item; use its details/documentation.";
    return;
  }
  if (SDL_SetClipboardText(readinessChecks_[setupRow_].setupCommand.c_str()) !=
      0) {
    setupStatus_ = std::string("Cannot copy setup command: ") + SDL_GetError();
    postShellMessage(setupStatus_);
  } else
    setupStatus_ = "Setup command copied. Run it manually from the repository, "
                   "then Refresh; nothing was installed automatically.";
}

void GameShell::openSetupDocumentation() {
  if (!setupActivity_ && setupSourceFocusPending_) {
    setupStatus_ = "Wait for the requested launcher checks before opening its "
                   "documentation.";
    return;
  }
  if (setupActivity_ || setupRow_ < 0 ||
      setupRow_ >= static_cast<int>(readinessChecks_.size()) ||
      readinessChecks_[setupRow_].helpUrl.empty()) {
    setupStatus_ = "No documentation link for this item; see its details.";
    return;
  }
  const auto check = readinessChecks_[setupRow_];
  openBrowserPage(check.helpUrl, check.name + " setup page");
}

void GameShell::postBrowserStatus(const std::string &message,
                                  BrowserPurpose purpose) {
  if (purpose == BrowserPurpose::EpicSignIn)
    postShellMessage(message, ShellRecoveryAction::EpicAccount);
  else if (purpose == BrowserPurpose::ItchSignIn)
    postShellMessage(message, ShellRecoveryAction::ItchAccount);
  else
    postShellMessage(message);
}

bool GameShell::openBrowserPage(const std::string &url,
                                const std::string &label,
                                BrowserPurpose purpose) {
  if (browserRequests_.size() >= 8) {
    setupStatus_ = "Several browser handoffs are still running; wait or "
                   "close the browser before opening another page.";
    postBrowserStatus(setupStatus_, purpose);
    return false;
  }
  std::string error;
  const pid_t pid = browser_handoff::open(url, error);
  if (pid < 0) {
    browserStatus_ = error;
    setupStatus_ = error;
    postBrowserStatus(error, purpose);
    return false;
  }
  browserRequests_.push_back({pid, label, purpose});
  browserStatus_ = "Opening " + label + " in your default browser...";
  setupStatus_ = "OmniCon will minimize for the browser. Return via Alt+Tab "
                 "or the taskbar; your setup/library selection is preserved.";
  postBrowserStatus(browserStatus_, purpose);
  render();
  refreshAfterBrowser_ = true;
  SDL_MinimizeWindow(window_);
  return true;
}

void GameShell::pollBrowserPages() {
  for (auto it = browserRequests_.begin(); it != browserRequests_.end();) {
    std::string error;
    const auto status = browser_handoff::poll(it->pid, error);
    if (status == browser_handoff::Status::Opening) {
      ++it;
      continue;
    }
    if (status == browser_handoff::Status::Failed) {
      browserStatus_ = it->label + ": " + error;
      setupStatus_ = browserStatus_;
      if (it->purpose == BrowserPurpose::EpicSignIn &&
          epicState_ == EpicState::WaitingCode) {
        epicState_ = EpicState::SignedOut;
        epicStatus_ = browserStatus_;
        epicRefreshFailed_ = true;
      }
      if (it->purpose == BrowserPurpose::ItchSignIn &&
          itchState_ == ItchState::WaitingCode) {
        itchState_ = ItchState::SignedOut;
        itchAuthorization_ = {};
        itchStatus_ = browserStatus_;
        itchRefreshFailed_ = true;
      }
      SDL_RestoreWindow(window_);
      SDL_RaiseWindow(window_);
    } else
      browserStatus_ =
          "Browser accepted " + it->label + ". Return to OmniCon when ready.";
    postBrowserStatus(browserStatus_, it->purpose);
    it = browserRequests_.erase(it);
  }
}

void GameShell::copySetupDetails() {
  const std::string text = setupDetails();
  if (SDL_SetClipboardText(text.c_str()) != 0) {
    setupStatus_ = std::string("Cannot copy diagnostics: ") + SDL_GetError();
    postShellMessage(setupStatus_);
  } else
    setupStatus_ =
        "Copied selected details (recognized credential fields redacted).";
}

void GameShell::activateSetupRow() {
  if (setupActivity_) {
    if (setupRow_ < 0 || setupRow_ >= static_cast<int>(setupHistory_.size()))
      return;
    const auto launcherSetup = setupHistory_[setupRow_].launcherSetup;
    if (launcherSetup) {
      openLauncherSetup(*launcherSetup);
      return;
    }
    const auto retry = setupHistory_[setupRow_].retryDownload;
    if (retry) {
      auto &downloads = DownloadManager::instance();
      if (downloads.isDownloaded(retry->url)) {
        setupStatus_ =
            "This game is already downloaded; select it in the library.";
        return;
      }
      downloads.enqueue(*retry);
      setupStatus_ = "Retry queued: " + retry->name;
      postShellMessage(setupStatus_);
      return;
    }
  }
  const auto action = selectedSetupAction();
  if (!action) {
    setupStatus_ = "No direct recovery for this item; follow its guidance.";
    return;
  }
  {
    if (!setupActionAvailable()) {
      setupStatus_ = "This action is unavailable while loading; wait or "
                     "use the item details.";
      return;
    }
    switch (*action) {
    case ReadinessAction::SteamAccount:
      loadSteamAccount();
      setupStatus_ =
          steamLoading_ ? "Loading Steam library..." : steamAccountStatus_;
      break;
    case ReadinessAction::EpicAccount:
      if (epicState_ == EpicState::NoLegendary)
        openBrowserPage(
            "https://github.com/legendary-gl/legendary#installation",
            "Legendary installation help");
      else if (epicState_ == EpicState::Ready)
        loadEpicOwnedAsync();
      else
        epicTileAction();
      break;
    case ReadinessAction::ItchAccount:
      itchAccountAction();
      setupStatus_ = itchStatus_;
      break;
    case ReadinessAction::Documentation:
      openSetupDocumentation();
      break;
    case ReadinessAction::RuntimeDependencies:
      if (automaticDependencySetup_)
        installDependencies();
      else
        openSetupDocumentation();
      break;
    }
    updateProviderReadiness();
  }
}

void GameShell::renderSetup() {
  SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 205);
  SDL_Rect backdrop = {0, 0, kW, kH};
  SDL_RenderFillRect(renderer_, &backdrop);
  SDL_Rect panel = {80, 50, 1120, 610};
  SDL_SetRenderDrawColor(renderer_, 14, 17, 34, 255);
  SDL_RenderFillRect(renderer_, &panel);
  SDL_SetRenderDrawColor(renderer_, 80, 150, 255, 255);
  SDL_RenderDrawRect(renderer_, &panel);
  renderText("Setup & Activity", 105, 68, kColorTextPri, fontLg_);
  renderText(setupFirstRun_ ? "Welcome! Close anytime to browse."
                            : "Optional services never block browsing.",
             105, 108, kColorTextDim, fontMd_, 355);
  size_t ready = 0, required = 0, optional = 0, unverified = 0;
  for (const auto &check : readinessChecks_) {
    if (check.state == ReadinessState::Ready)
      ++ready;
    else if (check.state == ReadinessState::NeedsSetup ||
             check.state == ReadinessState::Optional)
      check.required ? ++required : ++optional;
    else
      ++unverified;
  }
  renderText(std::to_string(ready) + " ready  |  " + std::to_string(required) +
                 " required actions  |  " + std::to_string(optional) +
                 " optional actions  |  " + std::to_string(unverified) +
                 " pending/unverified",
             485, 106, required ? SDL_Color{255, 180, 100, 255} : kColorTextDim,
             fontMd_, 690);
  const size_t done = std::min(readinessProgress_.load(), readinessTotal_);
  const bool checking = readinessJob_.valid();
  const bool installing = dependencyInstallPid_ > 0;
  const std::string checkStatus =
      installing ? "Installing: " + dependencyInstallStatus_
      : checking ? std::string((SDL_GetTicks() / 300) % 2 ? "Checking."
                                                          : "Checking...") +
                       " " + std::to_string(done) + "/" +
                       std::to_string(readinessTotal_) +
                       " local/source/database checks"
      : readinessCompletedAt_
          ? "Local checks complete; updated " +
                std::to_string((SDL_GetTicks() - readinessCompletedAt_) /
                               1000) +
                "s ago. Provider states update live."
          : "Local checks not started.";
  renderText(checkStatus, 485, 140, kColorTextDim, fontSm_, 690);
  SDL_Rect track = {485, 162, 690, 5};
  SDL_SetRenderDrawColor(renderer_, 40, 50, 75, 255);
  SDL_RenderFillRect(renderer_, &track);
  SDL_Rect completed = track;
  if (installing) {
    completed.x += static_cast<int>((SDL_GetTicks() / 5) % 570);
    completed.w = 120;
  } else
    completed.w = static_cast<int>(690 * done / readinessTotal_);
  SDL_SetRenderDrawColor(renderer_, 80, 180, 220, 255);
  SDL_RenderFillRect(renderer_, &completed);
  renderText(setupActivity_ ? "[ Setup ]     [ ACTIVITY ]"
                            : "[ SETUP ]     [ Activity ]",
             105, 140, kColorTextPri, fontMd_);
  const int count = setupActivity_ ? static_cast<int>(setupHistory_.size())
                                   : static_cast<int>(readinessChecks_.size());
  const int first = std::max(0, setupRow_ - 6);
  for (int i = 0; i < 7 && first + i < count; ++i) {
    const int index = first + i;
    SDL_Rect row = {105, 180 + i * 48, 355, 46};
    const auto color = index == setupRow_ ? kColorBoxSel : kColorBoxNormal;
    SDL_SetRenderDrawColor(renderer_, color.r, color.g, color.b, 255);
    SDL_RenderFillRect(renderer_, &row);
    const std::string label =
        setupActivity_ ? "#" + std::to_string(setupHistory_[index].id) + " " +
                             setupHistory_[index].message.substr(
                                 0, setupHistory_[index].message.find('\n'))
                       : readinessChecks_[index].name;
    renderText(label, row.x + 8, row.y + 6, kColorTextPri, fontMd_, row.w - 16);
    const ReadinessState state = setupActivity_ ? ReadinessState::Optional
                                                : readinessChecks_[index].state;
    const SDL_Color statusColor =
        state == ReadinessState::Ready        ? SDL_Color{100, 220, 140, 255}
        : state == ReadinessState::NeedsSetup ? SDL_Color{255, 190, 100, 255}
                                              : SDL_Color{140, 190, 240, 255};
    renderText(
        setupActivity_
            ? (setupHistory_[index].retryDownload ? "Download retry available"
               : setupHistory_[index].recoveryAction
                   ? "Provider recovery available"
               : setupHistory_[index].launcherSetup ? "Launcher setup available"
                                                    : "Message")
            : std::string(readinessLabel(state)) +
                  (readinessChecks_[index].required ? " - required"
                                                    : " - advisory"),
        row.x + 8, row.y + 26, statusColor, fontSm_, row.w - 16);
  }
  SDL_Rect detailClip = {485, 180, 690, 340};
  const std::string detail = setupDetails();
  if (!setupDetailTexture_ || detail != setupDetailText_) {
    if (setupDetailTexture_)
      SDL_DestroyTexture(setupDetailTexture_);
    setupDetailTexture_ = nullptr;
    setupDetailText_ = detail;
    SDL_Surface *surface = TTF_RenderUTF8_Blended_Wrapped(
        fontMd_, detail.c_str(), kColorTextPri, detailClip.w - 16);
    if (surface) {
      setupDetailTexture_ = SDL_CreateTextureFromSurface(renderer_, surface);
      setupDetailWidth_ = surface->w;
      setupDetailHeight_ = surface->h;
      SDL_FreeSurface(surface);
      if (!setupDetailTexture_)
        std::cerr << "[GameShell] Cannot render setup details: "
                  << SDL_GetError() << "\n";
    } else
      std::cerr << "[GameShell] Cannot render setup details: " << TTF_GetError()
                << "\n";
  }
  setupDetailScroll_ = std::clamp(
      setupDetailScroll_, 0, std::max(0, setupDetailHeight_ - detailClip.h));
  if (setupDetailTexture_) {
    SDL_RenderSetClipRect(renderer_, &detailClip);
    SDL_Rect textRect = {detailClip.x + 8, detailClip.y - setupDetailScroll_,
                         setupDetailWidth_, setupDetailHeight_};
    SDL_RenderCopy(renderer_, setupDetailTexture_, nullptr, &textRect);
    SDL_RenderSetClipRect(renderer_, nullptr);
    if (setupDetailHeight_ > detailClip.h) {
      SDL_Rect rail = {detailClip.x + detailClip.w - 5, detailClip.y, 4,
                       detailClip.h};
      SDL_SetRenderDrawColor(renderer_, 45, 55, 80, 255);
      SDL_RenderFillRect(renderer_, &rail);
      const int thumbHeight =
          std::max(16, detailClip.h * detailClip.h / setupDetailHeight_);
      SDL_Rect thumb = {rail.x,
                        rail.y + setupDetailScroll_ * (rail.h - thumbHeight) /
                                     (setupDetailHeight_ - detailClip.h),
                        rail.w, thumbHeight};
      SDL_SetRenderDrawColor(renderer_, 120, 180, 240, 255);
      SDL_RenderFillRect(renderer_, &thumb);
    }
  }
  renderText("PgUp/PgDn or wheel over details: scroll full text", 485, 530,
             kColorTextDim, fontSm_);
  const auto button = [&](const std::string &label, int x, int width,
                          bool enabled) {
    SDL_Rect rect = {x, 550, width, 34};
    SDL_SetRenderDrawColor(renderer_, enabled ? 40 : 25, enabled ? 65 : 30,
                           enabled ? 105 : 45, 255);
    SDL_RenderFillRect(renderer_, &rect);
    SDL_SetRenderDrawColor(renderer_, enabled ? 100 : 45, enabled ? 150 : 55,
                           enabled ? 220 : 70, 255);
    SDL_RenderDrawRect(renderer_, &rect);
    renderText(label, x + 8, 560, enabled ? kColorTextPri : kColorTextDim,
               fontMd_, width - 16);
  };
  if (!setupActivity_ && !setupSourceFocusPending_ && setupRow_ >= 0 &&
      setupRow_ < static_cast<int>(readinessChecks_.size()) &&
      !readinessChecks_[setupRow_].setupCommand.empty())
    renderText("[ Copy setup command: K / L3 ]", 105, 530, kColorTextPri,
               fontMd_, 355);
  button(!setupActivity_ && checking ? "Checking..." : "Refresh", 105, 145,
         setupActivity_ || !checking);
  button("Copy details", 270, 195, true);
  button(setupActionLabel(), 485, 235, setupActionAvailable());
  if (!setupActivity_)
    button("Documentation: D", 740, 200,
           !setupSourceFocusPending_ && setupRow_ >= 0 &&
               setupRow_ < static_cast<int>(readinessChecks_.size()) &&
               !readinessChecks_[setupRow_].helpUrl.empty());
  button("Close", 1050, 120, true);
  renderText(redactShellDiagnostics(setupStatus_), 105, 594,
             {255, 215, 120, 255}, fontMd_, 1060);
  renderText(redactShellDiagnostics(browserStatus_), 105, 614,
             {140, 195, 255, 255}, fontSm_, 1060);
  renderText("Left/Right / LB/RB: Tabs   Up/Down: Select   Enter/A: Action   "
             "R/Y: Refresh   C/X: Copy   Esc/B: Close",
             105, 630, kColorTextDim, fontSm_, 1060);
}

void GameShell::handleSetupEvent(const SDL_Event &event) {
  auto switchTab = [&] {
    setupActivity_ = !setupActivity_;
    setupRow_ = 0;
    setupDetailScroll_ = 0;
    setupHistory_.clear();
    refreshSetupHistory();
    focusSetupSource();
  };
  auto move = [&](int delta) {
    const int count = setupActivity_
                          ? static_cast<int>(setupHistory_.size())
                          : static_cast<int>(readinessChecks_.size());
    setupRow_ = std::clamp(setupRow_ + delta, 0, std::max(0, count - 1));
    setupDetailScroll_ = 0;
  };
  auto refresh = [&] {
    if (setupActivity_) {
      setupRow_ = 0;
      setupDetailScroll_ = 0;
      setupHistory_.clear();
      refreshSetupHistory();
      setupStatus_ = "Activity refreshed.";
    } else
      refreshReadiness();
  };
  if (event.type == SDL_KEYDOWN) {
    switch (event.key.keysym.sym) {
    case SDLK_ESCAPE:
    case SDLK_F4:
      closeSetup();
      break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
      switchTab();
      break;
    case SDLK_UP:
      move(-1);
      break;
    case SDLK_DOWN:
      move(1);
      break;
    case SDLK_PAGEUP:
      setupDetailScroll_ -= 250;
      break;
    case SDLK_PAGEDOWN:
      setupDetailScroll_ += 250;
      break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
      activateSetupRow();
      break;
    case SDLK_c:
      copySetupDetails();
      break;
    case SDLK_k:
      copySetupCommand();
      break;
    case SDLK_d:
      openSetupDocumentation();
      break;
    case SDLK_v:
      if ((event.key.keysym.mod & KMOD_CTRL) &&
          ((selectedSetupAction() == ReadinessAction::EpicAccount &&
            epicState_ == EpicState::WaitingCode) ||
           (selectedSetupAction() == ReadinessAction::ItchAccount &&
            itchState_ == ItchState::WaitingCode)))
        activateSetupRow();
      break;
    case SDLK_r:
      refresh();
      break;
    default:
      break;
    }
  } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
    switch (event.cbutton.button) {
    case SDL_CONTROLLER_BUTTON_B:
    case SDL_CONTROLLER_BUTTON_BACK:
      closeSetup();
      break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:
      switchTab();
      break;
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
      move(-1);
      break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
      move(1);
      break;
    case SDL_CONTROLLER_BUTTON_A:
    case SDL_CONTROLLER_BUTTON_START:
      activateSetupRow();
      break;
    case SDL_CONTROLLER_BUTTON_X:
      copySetupDetails();
      break;
    case SDL_CONTROLLER_BUTTON_Y:
      refresh();
      break;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK:
      copySetupCommand();
      break;
    default:
      break;
    }
  } else if (event.type == SDL_CONTROLLERAXISMOTION &&
             event.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) {
    const int direction = event.caxis.value < -12000  ? -1
                          : event.caxis.value > 12000 ? 1
                                                      : 0;
    if (direction && direction != setupStickDirection_)
      move(direction);
    setupStickDirection_ = direction;
  } else if (event.type == SDL_CONTROLLERAXISMOTION &&
             event.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY) {
    if (event.caxis.value < -12000)
      setupDetailScroll_ -= 50;
    else if (event.caxis.value > 12000)
      setupDetailScroll_ += 50;
  } else if (event.type == SDL_MOUSEWHEEL) {
    int x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    if (x >= 485)
      setupDetailScroll_ -= event.wheel.y * 50;
    else
      move(-event.wheel.y);
  } else if (event.type == SDL_MOUSEBUTTONDOWN &&
             event.button.button == SDL_BUTTON_LEFT) {
    const int x = event.button.x, y = event.button.y;
    if (y >= 132 && y < 165 && x >= 105 && x < 340) {
      if ((x >= 200) != setupActivity_)
        switchTab();
    } else if (x >= 105 && x < 460 && y >= 526 && y < 550)
      copySetupCommand();
    else if (x >= 105 && x < 460 && y >= 180 && y < 516) {
      const int first = std::max(0, setupRow_ - 6);
      const int count = setupActivity_
                            ? static_cast<int>(setupHistory_.size())
                            : static_cast<int>(readinessChecks_.size());
      const int row = first + (y - 180) / 48;
      if (row < count) {
        setupRow_ = row;
        setupDetailScroll_ = 0;
        if (event.button.clicks >= 2)
          activateSetupRow();
      }
    } else if (y >= 550 && y < 585) {
      if (x >= 105 && x < 250)
        refresh();
      else if (x >= 270 && x < 465)
        copySetupDetails();
      else if (x >= 485 && x < 720)
        activateSetupRow();
      else if (x >= 740 && x < 940)
        openSetupDocumentation();
      else if (x >= 1050 && x < 1170)
        closeSetup();
    }
  }
}

void GameShell::render() {
  if (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED) {
    SDL_Delay(16);
    return;
  }
  // Re-apply logical size every frame as the definitive safety net for the
  // async Wayland fullscreen race: by the time the first frame actually draws,
  // the compositor will have delivered the fullscreen size.
  SDL_RenderSetLogicalSize(renderer_, kW, kH);

  SDL_SetRenderDrawColor(renderer_, kColorBg.r, kColorBg.g, kColorBg.b, 255);
  SDL_RenderClear(renderer_);
  renderHeader();
  renderGrid();
  renderPageIndicator();
  renderInfoBar();
  renderDownloadStatus();
  renderDropdown();
  if (searchActive_)
    renderSearchBox();
  if (collectionsOpen_)
    renderCollections();
  if (setupOpen_)
    renderSetup();
  SDL_RenderPresent(renderer_);
}

void GameShell::renderSearchBox() {
  constexpr int boxW = 440, boxH = 34;
  const int boxX = (kW - boxW) / 2;
  const int boxY = kHeaderH + 8;

  // Semi-transparent backdrop
  SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 160);
  SDL_Rect backdrop = {boxX - 4, boxY - 4, boxW + 8, boxH + 8};
  SDL_RenderFillRect(renderer_, &backdrop);

  // Box background
  SDL_SetRenderDrawColor(renderer_, 14, 14, 30, 240);
  SDL_Rect bg = {boxX, boxY, boxW, boxH};
  SDL_RenderFillRect(renderer_, &bg);

  // Border
  SDL_SetRenderDrawColor(renderer_, 80, 150, 255, 255);
  SDL_RenderDrawRect(renderer_, &bg);

  // "Search: " label + query + blinking cursor
  bool showCursor = (SDL_GetTicks() % 800) < 420;
  std::string display = "Search: " + searchQuery_;
  if (showCursor)
    display += "|";
  renderText(display, boxX + 10, boxY + (boxH - 14) / 2, {210, 225, 255, 255},
             fontMd_, boxW - 20);

  // Result count across all pages (right-aligned inside box)
  std::string count = std::to_string(allFilteredGames_.size()) + " result" +
                      (allFilteredGames_.size() == 1 ? "" : "s");
  int tw = 0, th = 0;
  TTF_SizeUTF8(fontMd_, count.c_str(), &tw, &th);
  (void)th;
  renderText(count, boxX + boxW - tw - 10, boxY + (boxH - 14) / 2,
             kColorTextDim, fontMd_);
}

// ─── Xbox Cloud Gaming sign-in
// ────────────────────────────────────────────────

bool GameShell::xboxSignedIn() {
  const char *custom = std::getenv("OMNICON_XBOX_TOKENS");
  if (custom && *custom)
    return fs::exists(custom);
  const char *home = std::getenv("HOME");
  return home && *home &&
         fs::exists(fs::path(home) / ".omnicon" / "xbox_cloud_tokens.json");
}

bool GameShell::xboxCloudFilterActive() const {
  if (currentFilter_ < 0 || currentFilter_ >= kNumSystems)
    return false;
  const SystemType sys = kSystems[currentFilter_];
  return sys == SystemType::XboxOne || sys == SystemType::XboxSeriesX;
}

bool GameShell::xboxPromptActive() const {
  if (!xboxCloudFilterActive() || !searchQuery_.empty())
    return false;
  // Nothing to show except (at most) the "+" tile.
  return allFilteredGames_.empty() || (allFilteredGames_.size() == 1 &&
                                       allFilteredGames_[0] == &xboxAddEntry_);
}

bool GameShell::xboxSignInWaiting() {
  std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
  return xboxSignIn_.state == XboxSignIn::State::Waiting;
}

void GameShell::cancelXboxSignIn() {
  {
    std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
    if (xboxSignIn_.state == XboxSignIn::State::Waiting)
      xboxSignIn_.state = XboxSignIn::State::Idle;
    if (xboxSignIn_.pid > 0)
      kill(xboxSignIn_.pid, SIGTERM);
  }
  // Joined outside the lock: the worker takes it when its pipe closes.
  if (xboxSignIn_.worker.joinable())
    xboxSignIn_.worker.join();
}

void GameShell::startXboxSignIn() {
  cancelXboxSignIn();

  auto fail = [&](const std::string &message) {
    std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
    xboxSignIn_.state = XboxSignIn::State::Failed;
    xboxSignIn_.message = message;
  };

  int fds[2] = {};
  if (pipe(fds) != 0) {
    fail("Could not start the sign-in helper.");
    return;
  }
  const pid_t pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    fail("Could not start the sign-in helper.");
    return;
  }
  if (pid == 0) {
    close(fds[0]);
    dup2(fds[1], STDOUT_FILENO);
    close(fds[1]);
    execlp("python3", "python3", "scripts/xcloud_library.py", "login",
           "--machine", static_cast<char *>(nullptr));
    _exit(127);
  }
  close(fds[1]);

  {
    std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
    xboxSignIn_.state = XboxSignIn::State::Waiting;
    xboxSignIn_.code.clear();
    xboxSignIn_.url.clear();
    xboxSignIn_.message.clear();
    xboxSignIn_.pid = pid;
  }

  const int readFd = fds[0];
  xboxSignIn_.worker = std::thread([this, readFd, pid]() {
    using State = XboxSignIn::State;
    FILE *in = fdopen(readFd, "r");
    char buf[512];
    while (in && fgets(buf, sizeof(buf), in)) {
      std::string line(buf);
      while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
        line.pop_back();
      std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
      if (xboxSignIn_.state != State::Waiting)
        continue;
      if (line.rfind("CODE ", 0) == 0) {
        std::istringstream fields(line.substr(5));
        fields >> xboxSignIn_.code >> xboxSignIn_.url;
      } else if (line == "OK") {
        xboxSignIn_.state = State::Done;
      } else if (line.rfind("FAIL", 0) == 0) {
        xboxSignIn_.state = State::Failed;
        xboxSignIn_.message =
            line.size() > 5 ? line.substr(5) : "Sign-in failed.";
      }
    }
    if (in)
      fclose(in);
    else
      close(readFd);
    waitpid(pid, nullptr, 0);
    std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
    xboxSignIn_.pid = -1;
    if (xboxSignIn_.state == State::Waiting) {
      xboxSignIn_.state = State::Failed;
      xboxSignIn_.message =
          "The sign-in helper stopped unexpectedly (is python3 installed?).";
    }
  });
}

void GameShell::reloadXboxLibrary() {
  if (!library_)
    return;
  // The fetch blocks for a few seconds, so draw the loading message first.
  xboxLoading_ = true;
  render();
  library_->scanXboxCloud("saves/xbox_cloud_library.json", coversDir_, true);
  xboxLoading_ = false;

  const std::size_t count =
      library_->gamesForSystem(SystemType::XboxOne).size() +
      library_->gamesForSystem(SystemType::XboxSeriesX).size();
  rebuildFilter();
  computeFilterRects();
  postShellMessage(
      count > 0 ? "Xbox Cloud: " + std::to_string(count) + " game(s) loaded."
                : "Xbox Cloud: no playable games found for this account.");
}

void GameShell::pollXboxSignIn() {
  bool done = false;
  {
    std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
    if (xboxSignIn_.state == XboxSignIn::State::Done) {
      xboxSignIn_.state = XboxSignIn::State::Idle;
      done = true;
    }
  }
  if (!done)
    return;
  if (xboxSignIn_.worker.joinable())
    xboxSignIn_.worker.join();
  reloadXboxLibrary();
}

void GameShell::xboxPromptAction() {
  if (xboxLoading_ || xboxSignInWaiting())
    return;
  {
    std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
    if (xboxSignIn_.state == XboxSignIn::State::Failed)
      xboxSignIn_.state = XboxSignIn::State::Idle;
  }
  if (xboxSignedIn())
    reloadXboxLibrary();
  else
    startXboxSignIn();
}

void GameShell::renderXboxPanel() {
  const SDL_Color accent = {80, 190, 90, 255};
  const SDL_Color warn = {255, 170, 110, 255};
  const int cy = kHeaderH + kGridH / 2;

  XboxSignIn::State state;
  std::string code, url, message;
  {
    std::lock_guard<std::mutex> lock(xboxSignIn_.mutex);
    state = xboxSignIn_.state;
    code = xboxSignIn_.code;
    url = xboxSignIn_.url;
    message = xboxSignIn_.message;
  }

  const bool onePlatform = kSystems[currentFilter_] == SystemType::XboxOne;
  renderCenteredText(onePlatform
                         ? "Xbox One \xe2\x80\x94 Xbox Cloud Gaming"
                         : "Xbox Series X|S \xe2\x80\x94 Xbox Cloud Gaming",
                     0, cy - 110, kW, accent, fontLg_);

  if (xboxLoading_) {
    renderCenteredText("Loading your Xbox Cloud Gaming library...", 0, cy - 30,
                       kW, kColorTextPri, fontMd_);
  } else if (state == XboxSignIn::State::Waiting) {
    if (code.empty()) {
      renderCenteredText("Contacting Microsoft...", 0, cy - 30, kW,
                         kColorTextPri, fontMd_);
    } else {
      renderCenteredText(
          "On any phone or PC, open " + url + " and enter this code:", 0,
          cy - 60, kW, kColorTextPri, fontMd_);
      renderCenteredText(code, 0, cy - 25, kW, {255, 255, 255, 255}, fontLg_);
      renderCenteredText(
          "Waiting for you to finish signing in...    Esc / B = Cancel", 0,
          cy + 25, kW, kColorTextDim, fontMd_);
    }
  } else if (state == XboxSignIn::State::Failed) {
    renderCenteredText(message.empty() ? "Sign-in failed." : message, 0,
                       cy - 40, kW, warn, fontMd_);
    renderCenteredText("Enter / A = Try again", 0, cy, kW, kColorTextDim,
                       fontMd_);
  } else if (!xboxSignedIn()) {
    renderCenteredText("Sign in with your Microsoft account to see your Xbox "
                       "Cloud Gaming library.",
                       0, cy - 50, kW, kColorTextPri, fontMd_);
    renderCenteredText("Enter / A / Click = Sign in", 0, cy - 10, kW, accent,
                       fontMd_);
    renderCenteredText(
        "Needs an Xbox profile; most games also need Game Pass Ultimate.", 0,
        cy + 30, kW, kColorTextDim, fontMd_);
  } else {
    renderCenteredText("No cloud games found for this account.", 0, cy - 50, kW,
                       kColorTextPri, fontMd_);
    renderCenteredText("Enter / A / Click = Refresh      S / Y = Sign in again",
                       0, cy - 10, kW, accent, fontMd_);
    renderCenteredText("Most games need Game Pass Ultimate.", 0, cy + 30, kW,
                       kColorTextDim, fontMd_);
  }
}

void GameShell::loadSteamAccount() {
  if (steamLoading_)
    return;
  steamLoading_ = true;
  steamRefreshFailed_ = false;
  steamAccountStatus_ = "Loading Steam library...";
  steamCancel_ = false;
  steamInitialApplied_ = false;
  {
    std::lock_guard<std::mutex> lock(steamPendingMutex_);
    steamPendingReady_ = false;
  }
  try {
    steamLoad_ = std::async(
        std::launch::async,
        [snapshot = *library_, covers = coversDir_, cancel = &steamCancel_,
         mutex = &steamPendingMutex_, pending = &steamPending_,
         ready = &steamPendingReady_]() mutable {
          auto &games = snapshot.games();
          games.erase(std::remove_if(games.begin(), games.end(),
                                     [](const GameEntry &game) {
                                       return game.system !=
                                                  SystemType::Steam ||
                                              game.dbId <= 0;
                                     }),
                      games.end());
          std::string info;
          bool fetchOwned = true;
          if (!snapshot.configureSteamAccount()) {
            fetchOwned = false;
            info = "No recent account found; sign in to Steam and restart "
                   "OmniCon.";
          } else if (!snapshot.hasSteamApiKey("~/.omnicon/steam.conf")) {
            fetchOwned = false;
            info = "No Steam API key found; configure ~/.omnicon/steam.conf.";
          }
          std::string error;
          const bool loaded =
              !fetchOwned ||
              snapshot.scanSteamOwned("~/.omnicon/steam.conf", "", error);
          auto publish = [&](const std::string &message) {
            SteamLoadResult update;
            update.replace = fetchOwned && loaded;
            update.message = !error.empty()  ? "Steam: " + error
                             : !info.empty() ? "Steam: " + info
                                             : message;
            for (const auto &game : games)
              if (game.system == SystemType::Steam)
                update.games.push_back(game);
            std::lock_guard<std::mutex> lock(*mutex);
            *pending = std::move(update);
            *ready = true;
          };
          publish("Steam library loaded; checking installed games.");
          if (!cancel->load()) {
            snapshot.scanSteam();
            publish("Steam library loaded; fetching artwork.");
          }
          if (!cancel->load()) {
            snapshot.resolveCoverPaths(covers);
            snapshot.fetchSteamCovers(covers, cancel);
            if (fetchOwned && loaded)
              snapshot.fetchSteamAchievements("saves/steam_achievements.tsv",
                                              cancel);
          }
          snapshot.resolveCoverPaths(covers);
          SteamLoadResult result;
          result.replace = fetchOwned && loaded;
          result.message = !error.empty()   ? "Steam: " + error
                           : !info.empty()  ? "Steam: " + info
                           : cancel->load() ? "Steam artwork loading stopped."
                           : fetchOwned     ? "Steam library loaded."
                                            : "Steam shortcuts loaded.";
          for (auto &game : games)
            if (game.system == SystemType::Steam)
              result.games.push_back(std::move(game));
          return result;
        });
  } catch (const std::system_error &error) {
    steamLoading_ = false;
    const std::string message =
        std::string("Could not start Steam library loading: ") + error.what();
    std::cerr << "[Steam] " << message << "\n";
    steamAccountStatus_ = message;
    steamRefreshFailed_ = true;
    postShellMessage(message, ShellRecoveryAction::SteamLibrary);
  }
}

void GameShell::refreshRetroAchievements() {
  if (retroAchievementsLoad_.valid()) {
    retroAchievementsRefresh_ = true;
    return;
  }
  retroAchievementsRefresh_ = false;
  try {
    retroAchievementsLoad_ =
        std::async(std::launch::async, [games = library_->games(),
                                        cancel = &retroAchievementsCancel_]() {
          return fetchRetroAchievementProgress(games, cancel);
        });
  } catch (const std::system_error &error) {
    std::cerr << "[RetroAchievements] Could not start progress loading: "
              << error.what() << "\n";
    postShellMessage("Could not start RetroAchievements progress loading.");
  }
}

void GameShell::pollRetroAchievements() {
  if (!retroAchievementsLoad_.valid() ||
      retroAchievementsLoad_.wait_for(std::chrono::seconds(0)) !=
          std::future_status::ready)
    return;
  RetroAchievementResult result;
  try {
    result = retroAchievementsLoad_.get();
  } catch (const std::exception &error) {
    result.error = std::string("Progress loading failed: ") + error.what();
  }
  if (!result.error.empty())
    std::cerr << "[RetroAchievements] " << result.error << "\n";
  std::map<std::pair<SystemType, std::string>, int> progress;
  for (const auto &game : result.games)
    progress[{game.system, game.romPath}] = game.percent;
  for (auto &game : library_->games()) {
    const auto found = progress.find({game.system, game.romPath});
    if (found != progress.end())
      game.achievementPercent = found->second;
    else if (result.error.empty() && isRetroAchievementSystem(game.system))
      game.achievementPercent = -1;
  }
  if (retroAchievementsRefresh_)
    refreshRetroAchievements();
}

void GameShell::applySteamResult(SteamLoadResult result, bool refreshOnly) {
  if (!result.replace)
    result.message += " Previous library entries kept; refresh to retry.";
  steamAccountStatus_ = result.message;
  steamRefreshFailed_ = !result.replace;
  GameEntry selected;
  const bool hadSelectedGame =
      selectedIdx_ >= 0 &&
      selectedIdx_ < static_cast<int>(filteredGames_.size()) &&
      isGameTile(*filteredGames_[selectedIdx_]);
  if (hadSelectedGame)
    selected = *filteredGames_[selectedIdx_];
  const int previousPage = page_;
  auto &games = library_->games();
  filteredGames_.clear();
  allFilteredGames_.clear();
  if (!refreshOnly && result.replace)
    games.erase(std::remove_if(games.begin(), games.end(),
                               [](const GameEntry &game) {
                                 return game.system == SystemType::Steam &&
                                        game.dbId <= 0;
                               }),
                games.end());
  std::map<std::pair<int, std::string>, size_t> steamEntries;
  for (size_t i = 0; i < games.size(); ++i)
    if (games[i].system == SystemType::Steam)
      steamEntries.emplace(
          std::make_pair(games[i].dbId,
                         games[i].dbId > 0 ? std::string() : games[i].romPath),
          i);
  for (auto &game : result.games) {
    const auto key =
        std::make_pair(game.dbId, game.dbId > 0 ? std::string() : game.romPath);
    const auto existing = steamEntries.find(key);
    if (existing != steamEntries.end()) {
      if (!game.coverPath.empty())
        games[existing->second].coverPath = std::move(game.coverPath);
      if (game.achievementPercent >= 0)
        games[existing->second].achievementPercent = game.achievementPercent;
    } else if (!refreshOnly && game.dbId <= 0) {
      steamEntries.emplace(key, games.size());
      games.push_back(std::move(game));
    }
  }
  rebuildFilter();
  computeFilterRects();
  bool restored = false;
  if (hadSelectedGame) {
    for (size_t i = 0; i < allFilteredGames_.size(); ++i)
      if (allFilteredGames_[i]->system == selected.system &&
          allFilteredGames_[i]->romPath == selected.romPath &&
          allFilteredGames_[i]->dbId == selected.dbId) {
        showPage(static_cast<int>(i) / kPageSize,
                 static_cast<int>(i) % kPageSize);
        restored = true;
        break;
      }
  }
  if (!restored && previousPage > 0)
    showPage(previousPage);
  postShellMessage(result.message, ShellRecoveryAction::SteamLibrary);
}

void GameShell::pollSteamAccount() {
  if (!steamLoading_ || !steamLoad_.valid())
    return;
  SteamLoadResult initial;
  bool ready = false;
  {
    std::lock_guard<std::mutex> lock(steamPendingMutex_);
    if (steamPendingReady_) {
      initial = std::move(steamPending_);
      steamPendingReady_ = false;
      ready = true;
    }
  }
  if (ready) {
    applySteamResult(std::move(initial), false);
    steamInitialApplied_ = true;
  }
  if (steamLoad_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
    return;
  SteamLoadResult result;
  try {
    result = steamLoad_.get();
  } catch (const std::exception &error) {
    steamLoading_ = false;
    const std::string message =
        std::string("Steam library loading failed: ") + error.what();
    std::cerr << "[Steam] " << message << "\n";
    steamAccountStatus_ = message;
    steamRefreshFailed_ = true;
    postShellMessage(message, ShellRecoveryAction::SteamLibrary);
    return;
  }
  steamLoading_ = false;
  applySteamResult(std::move(result), steamInitialApplied_);
}

void GameShell::pollSteamCovers() {
  if (!steamCoversLoad_.valid() ||
      steamCoversLoad_.wait_for(std::chrono::seconds(0)) !=
          std::future_status::ready)
    return;
  try {
    GameLibrary loaded = steamCoversLoad_.get();
    std::unordered_map<std::string, std::string> covers;
    for (const auto &game : loaded.games())
      if (game.system == SystemType::Steam && !game.coverPath.empty())
        covers.emplace(game.romPath, game.coverPath);
    bool changed = false;
    for (auto &game : library_->games()) {
      if (game.system != SystemType::Steam || !game.coverPath.empty())
        continue;
      const auto cover = covers.find(game.romPath);
      if (cover != covers.end()) {
        game.coverPath = cover->second;
        changed = true;
      }
    }
    if (changed)
      clearCoverCache();
  } catch (const std::exception &error) {
    std::cerr << "[Steam] Could not load cover art: " << error.what() << "\n";
    postShellMessage("Steam cover loading failed; see the terminal.");
  }
}

// ─── Epic library and store catalogs
// ──────────────────────────────────────────

static const char *kSteamCatalogCache = "saves/steam_store_catalog.tsv";
static const char *kEpicCatalogCache = "saves/epic_store_catalog.tsv";
static const char *kEpicConf = "~/.omnicon/epic.conf";
static const char *kEpicLoginUrl = "https://legendary.gl/epiclogin";

bool GameShell::storeFilterActive() const {
  return currentFilter_ >= 0 && currentFilter_ < kNumSystems &&
         (kSystems[currentFilter_] == SystemType::SteamStore ||
          kSystems[currentFilter_] == SystemType::EpicStore ||
          isProviderStore(kSystems[currentFilter_]));
}

void GameShell::refreshOwnedSets() {
  ownedSteamIds_.clear();
  ownedEpicByNamespace_.clear();
  if (!library_)
    return;
  for (const auto &game : library_->games()) {
    if (game.system == SystemType::Steam)
      ownedSteamIds_.insert(game.romPath);
    else if (game.system == SystemType::EpicGames &&
             game.romPath.find(':') != std::string::npos)
      ownedEpicByNamespace_.emplace(store::epicNamespace(game.romPath),
                                    game.romPath);
  }
}

bool GameShell::ownedInStore(const GameEntry &game) const {
  if (store::isItchOwned(game))
    return true;
  if (game.system == SystemType::SteamStore)
    return ownedSteamIds_.count(game.romPath) != 0;
  if (game.system == SystemType::EpicStore)
    return ownedEpicByNamespace_.count(store::epicNamespace(game.romPath)) != 0;
  return false;
}

bool GameShell::startStoreJob(std::function<void()> job) {
  storeJobs_.erase(std::remove_if(storeJobs_.begin(), storeJobs_.end(),
                                  [](std::future<void> &f) {
                                    return !f.valid() ||
                                           f.wait_for(std::chrono::seconds(
                                               0)) == std::future_status::ready;
                                  }),
                   storeJobs_.end());
  try {
    storeJobs_.push_back(std::async(std::launch::async, [job = std::move(job)] {
      try {
        job();
      } catch (const std::exception &error) {
        std::cerr << "[Store] " << error.what() << "\n";
      }
    }));
    return true;
  } catch (const std::system_error &error) {
    std::cerr << "[Store] Could not start a background job: " << error.what()
              << "\n";
    postShellMessage("Could not start a background job; see the terminal.");
    return false;
  }
}

void GameShell::publishStoreResult(StoreResult result) {
  std::lock_guard<std::mutex> lock(storeMutex_);
  storeResults_.push_back(std::move(result));
}

void GameShell::requestStoreCatalog(SystemType storeSystem) {
  const bool steam = storeSystem == SystemType::SteamStore;
  bool &requested = steam ? steamStoreRequested_ : epicStoreRequested_;
  if (requested)
    return;
  requested = true;
  (steam ? steamStoreStatus_ : epicStoreStatus_) =
      steam ? "Loading Steam catalog..." : "Loading Epic catalog...";
  auto *progress = steam ? &steamStoreProgress_ : &epicStoreProgress_;
  progress->store(0);
  startStoreJob([this, steam, progress] {
    const auto kind = steam ? StoreResult::Kind::SteamCatalog
                            : StoreResult::Kind::EpicCatalog;
    const std::string cacheFile =
        steam ? kSteamCatalogCache : kEpicCatalogCache;
    const SystemType system =
        steam ? SystemType::SteamStore : SystemType::EpicStore;
    double ageHours = 0;
    auto cached = store::readCatalogCache(cacheFile, system, ageHours);
    const bool haveCache = !cached.empty();
    if (haveCache) {
      StoreResult result{kind, std::move(cached), "", "", true};
      publishStoreResult(std::move(result));
    }
    if (haveCache && ageHours < (steam ? 24.0 : 72.0))
      return;

    std::string key;
    if (steam) {
      GameLibrary account;
      account.configureSteamAccount();
      key = account.steamApiKey("~/.omnicon/steam.conf");
    } else {
      key = store::readEpicCatalogKey(kEpicConf);
    }
    if (key.empty()) {
      const std::string message =
          steam ? "Steam Store needs a Steam Web API key in "
                  "~/.omnicon/steam.conf."
                : "Epic Store needs egdata_api_key=... in ~/.omnicon/epic.conf "
                  "(free key at https://devs.egdata.app).";
      publishStoreResult({kind, {}, message, "", false});
      return;
    }
    std::string error;
    auto games =
        steam ? store::fetchSteamCatalog(key, error, &storeCancel_, progress)
              : store::fetchEpicCatalog(key, error, &storeCancel_, progress);
    if (storeCancel_)
      return;
    if (games.empty()) {
      publishStoreResult(
          {kind,
           {},
           (steam ? "Steam catalog: " : "Epic catalog: ") +
               (error.empty() ? std::string("no games returned.") : error),
           "",
           false});
      return;
    }
    if (!store::writeCatalogCache(cacheFile, games))
      std::cerr << "[Store] Could not write " << cacheFile << "\n";
    const std::string message =
        std::to_string(games.size()) + (steam ? " Steam" : " Epic") +
        " store games loaded." + (error.empty() ? "" : " (" + error + ")");
    publishStoreResult({kind, std::move(games), message, "", true});
  });
}

void GameShell::loadEpicOwnedAsync(const std::string &authCode) {
  if (epicState_ == EpicState::Loading)
    return;
  epicState_ = EpicState::Loading;
  epicRefreshFailed_ = false;
  epicStatus_ = "Loading Epic library...";
  const bool started = startStoreJob([this, authCode] {
    try {
      std::string error;
      if (!authCode.empty() && !store::epicSignIn(authCode, error)) {
        publishStoreResult({StoreResult::Kind::EpicOwned,
                            {},
                            "Epic sign-in failed: " + error,
                            "",
                            false});
        return;
      }
      auto games = store::loadEpicOwned(error);
      if (storeCancel_)
        return;
      if (!error.empty() && games.empty()) {
        publishStoreResult({StoreResult::Kind::EpicOwned,
                            {},
                            "Epic library: " + error,
                            "",
                            false});
        return;
      }
      const std::string message =
          std::to_string(games.size()) + " Epic game(s) in your library.";
      publishStoreResult(
          {StoreResult::Kind::EpicOwned, std::move(games), message, "", true});
    } catch (const std::exception &error) {
      std::cerr << "[Epic] " << error.what() << "\n";
      publishStoreResult(
          {StoreResult::Kind::EpicOwned,
           {},
           "Epic library loading failed; retry sign-in or refresh "
           "(see terminal).",
           "",
           false});
    }
  });
  if (!started) {
    epicState_ =
        store::epicSignedIn() ? EpicState::Ready : EpicState::SignedOut;
    epicRefreshFailed_ = true;
    epicStatus_ = "Could not start Epic library loading; select to retry.";
    postShellMessage(epicStatus_, ShellRecoveryAction::EpicAccount);
  }
}

void GameShell::pollStoreResults() {
  std::vector<StoreResult> results;
  {
    std::lock_guard<std::mutex> lock(storeMutex_);
    results.swap(storeResults_);
  }
  if (results.empty())
    return;

  GameEntry selected;
  const bool hadSelected =
      !filteredGames_.empty() &&
      selectedIdx_ < static_cast<int>(filteredGames_.size());
  if (hadSelected)
    selected = *filteredGames_[selectedIdx_];
  const int previousPage = page_;
  bool rebuild = false;

  for (auto &result : results) {
    if (!result.replace && (result.kind == StoreResult::Kind::EpicOwned ||
                            result.kind == StoreResult::Kind::ItchOwned))
      result.message += " Previous library entries kept.";
    switch (result.kind) {
    case StoreResult::Kind::SteamCatalog:
    case StoreResult::Kind::EpicCatalog: {
      const bool steam = result.kind == StoreResult::Kind::SteamCatalog;
      if (result.replace) {
        filteredGames_.clear();
        allFilteredGames_.clear();
        (steam ? steamStore_ : epicStore_) = std::move(result.games);
        rebuild = true;
      }
      std::string &status = steam ? steamStoreStatus_ : epicStoreStatus_;
      if (!result.message.empty())
        status = result.message;
      else if (result.replace)
        status.clear();
      break;
    }
    case StoreResult::Kind::EpicOwned:
      epicStatus_ = result.message;
      epicRefreshFailed_ = !result.replace;
      if (result.replace) {
        std::set<std::string> ownedApps;
        for (const auto &game : result.games)
          ownedApps.insert(store::epicAppName(game.romPath));
        filteredGames_.clear();
        allFilteredGames_.clear();
        auto &games = library_->games();
        games.erase(std::remove_if(
                        games.begin(), games.end(),
                        [&](const GameEntry &game) {
                          return game.system == SystemType::EpicGames &&
                                 (game.romPath.find(':') != std::string::npos ||
                                  ownedApps.count(game.romPath) != 0);
                        }),
                    games.end());
        for (auto &game : result.games)
          games.push_back(std::move(game));
        epicState_ = EpicState::Ready;
      } else {
        epicState_ =
            store::epicSignedIn() ? EpicState::Ready : EpicState::SignedOut;
      }
      rebuild = true;
      break;
    case StoreResult::Kind::ItchOwned:
      itchRefreshFailed_ = !result.replace;
      filteredGames_.clear();
      allFilteredGames_.clear();
      if (result.replace) {
        auto &games = library_->games();
        games.erase(
            std::remove_if(games.begin(), games.end(), store::isItchOwned),
            games.end());
        for (auto &game : result.games)
          games.push_back(std::move(game));
        itchState_ = ItchState::Ready;
      } else {
        itchState_ = result.signInRequired || !store::itchSignedIn()
                         ? ItchState::SignedOut
                         : ItchState::Ready;
      }
      itchAuthorization_ = {};
      itchStatus_ = result.message;
      rebuild = true;
      break;
    case StoreResult::Kind::Message:
      break;
    }
    if (!result.url.empty())
      openBrowserPage(result.url, "Provider page");
    if (!result.message.empty()) {
      if (result.kind == StoreResult::Kind::EpicOwned)
        postShellMessage(result.message, ShellRecoveryAction::EpicAccount);
      else if (result.kind == StoreResult::Kind::ItchOwned)
        postShellMessage(result.message, ShellRecoveryAction::ItchAccount);
      else
        postShellMessage(result.message);
      if (setupOpen_ && !setupActivity_ && setupRow_ >= 0 &&
          setupRow_ < static_cast<int>(readinessChecks_.size()) &&
          ((result.kind == StoreResult::Kind::EpicOwned &&
            readinessChecks_[setupRow_].action ==
                ReadinessAction::EpicAccount) ||
           (result.kind == StoreResult::Kind::ItchOwned &&
            readinessChecks_[setupRow_].action ==
                ReadinessAction::ItchAccount)))
        setupStatus_ = result.message;
    }
  }
  if (!rebuild)
    return;
  rebuildFilter();
  computeFilterRects();
  if (hadSelected) {
    for (size_t i = 0; i < allFilteredGames_.size(); ++i)
      if (allFilteredGames_[i]->system == selected.system &&
          allFilteredGames_[i]->romPath == selected.romPath) {
        showPage(static_cast<int>(i) / kPageSize,
                 static_cast<int>(i) % kPageSize);
        return;
      }
  }
  if (previousPage > 0)
    showPage(previousPage);
}

void GameShell::epicTileAction() {
  switch (epicState_) {
  case EpicState::NoLegendary:
    postShellMessage("Install Legendary (scripts/install_deps.sh) to show "
                     "your Epic library.");
    EpicGamesConsoleLauncher().launch(kEpicLauncherId);
    break;
  case EpicState::Ready:
    postShellMessage("Opening the Epic Games launcher.");
    EpicGamesConsoleLauncher().launch(kEpicLauncherId);
    break;
  case EpicState::SignedOut:
    if (!openBrowserPage(kEpicLoginUrl, "Epic sign-in",
                         BrowserPurpose::EpicSignIn))
      break;
    epicState_ = EpicState::WaitingCode;
    epicRefreshFailed_ = false;
    setupStatus_ = "Log in to Epic in the browser, copy the page text, then "
                   "press Ctrl+V or choose Paste Epic code.";
    epicStatus_ = setupStatus_;
    postShellMessage(setupStatus_, ShellRecoveryAction::EpicAccount);
    rebuildFilter();
    break;
  case EpicState::WaitingCode:
    pasteEpicCode();
    break;
  case EpicState::Loading:
    postShellMessage("Your Epic library is still loading.");
    break;
  }
}

static std::string readLoginClipboard(bool epicCode = false) {
  std::string text;
  if (char *clip = SDL_GetClipboardText()) {
    text = clip;
    SDL_free(clip);
  }
  if ((text.empty() ||
       (epicCode && store::extractEpicAuthCode(text).empty())) &&
      store::runningInWSL()) {
    if (FILE *pipe = popen("powershell.exe -NoProfile -Command Get-Clipboard "
                           "2>/dev/null",
                           "r")) {
      text.clear();
      char buf[4096];
      size_t n;
      while ((n = fread(buf, 1, sizeof(buf), pipe)) > 0)
        text.append(buf, n);
      pclose(pipe);
    }
  }
  return text;
}

void GameShell::pasteEpicCode() {
  const std::string text = readLoginClipboard(true);
  const std::string code = store::extractEpicAuthCode(text);
  if (code.empty()) {
    setupStatus_ = "No Epic login code on the clipboard. Copy the text from " +
                   std::string(kEpicLoginUrl) + " and try again.";
    postShellMessage(setupStatus_, ShellRecoveryAction::EpicAccount);
    return;
  }
  setupStatus_ = "Signing in to Epic...";
  postShellMessage(setupStatus_, ShellRecoveryAction::EpicAccount);
  loadEpicOwnedAsync(code);
  rebuildFilter();
}

void GameShell::itchAccountAction() {
  if (itchState_ == ItchState::Loading) {
    postShellMessage("Your itch.io library is still loading.");
    return;
  }
  if (itchState_ == ItchState::WaitingCode) {
    pasteItchCode();
    return;
  }
  if (itchState_ == ItchState::Ready) {
    loadItchOwnedAsync();
    return;
  }
  std::string error;
  if (!store::beginItchAuthorization(itchAuthorization_, error)) {
    itchStatus_ = error;
    itchRefreshFailed_ = true;
    postShellMessage(error, ShellRecoveryAction::ItchAccount);
    return;
  }
  if (!openBrowserPage(itchAuthorization_.url, "itch.io authorization",
                       BrowserPurpose::ItchSignIn)) {
    itchStatus_ = browserStatus_;
    itchAuthorization_ = {};
    return;
  }
  itchState_ = ItchState::WaitingCode;
  itchRefreshFailed_ = false;
  itchStatus_ = "Authorize in your browser; copy the code, then select this "
                "tile or press Ctrl+V.";
  postShellMessage(itchStatus_, ShellRecoveryAction::ItchAccount);
  rebuildFilter();
}

void GameShell::pasteItchCode() {
  std::string code = readLoginClipboard();
  const size_t start = code.find_first_not_of(" \t\r\n");
  if (start == std::string::npos) {
    postShellMessage("No itch.io authorization code on the clipboard.",
                     ShellRecoveryAction::ItchAccount);
    return;
  }
  code = code.substr(start, code.find_last_not_of(" \t\r\n") - start + 1);
  loadItchOwnedAsync(code);
}

void GameShell::loadItchOwnedAsync(const std::string &code) {
  if (itchState_ == ItchState::Loading)
    return;
  itchState_ = ItchState::Loading;
  itchRefreshFailed_ = false;
  itchStatus_ = "Loading purchased/claimed itch.io games...";
  const auto authorization = itchAuthorization_;
  const bool started = startStoreJob([this, code, authorization] {
    std::string error;
    try {
      if (!code.empty() &&
          !store::completeItchAuthorization(authorization, code, error)) {
        publishStoreResult({StoreResult::Kind::ItchOwned,
                            {},
                            "itch.io sign-in failed: " + error,
                            "",
                            false,
                            true});
        return;
      }
      bool signInRequired = false;
      auto games = store::loadItchOwned(error, &storeCancel_, &signInRequired);
      if (storeCancel_)
        return;
      if (!error.empty()) {
        publishStoreResult({StoreResult::Kind::ItchOwned,
                            {},
                            "itch.io library: " + error,
                            "",
                            false,
                            signInRequired});
        return;
      }
      const std::string message =
          std::to_string(games.size()) +
          " purchased/claimed itch.io game(s). Enter opens the game page.";
      publishStoreResult(
          {StoreResult::Kind::ItchOwned, std::move(games), message, "", true});
    } catch (const std::exception &error) {
      std::cerr << "[itch.io] " << error.what() << "\n";
      publishStoreResult({StoreResult::Kind::ItchOwned,
                          {},
                          "itch.io library loading failed; retry sign-in or "
                          "refresh (see terminal).",
                          "",
                          false});
    }
  });
  if (!started) {
    itchState_ =
        store::itchSignedIn() ? ItchState::Ready : ItchState::SignedOut;
    itchRefreshFailed_ = true;
    itchStatus_ = "Could not start itch.io loading; select to retry.";
    postShellMessage(itchStatus_, ShellRecoveryAction::ItchAccount);
  }
  rebuildFilter();
}

void GameShell::openEpicStorePage(const GameEntry &game) {
  postShellMessage("Opening Epic store: " + game.displayName);
  startStoreJob([this, game] {
    const std::string key = store::readEpicCatalogKey(kEpicConf);
    publishStoreResult({StoreResult::Kind::Message,
                        {},
                        "",
                        store::epicStoreUrl(game, key),
                        false});
  });
}

void GameShell::queueRemoteCovers(std::vector<store::CoverJob> jobs) {
  {
    std::lock_guard<std::mutex> lock(coverMutex_);
    coverQueue_ = std::move(jobs);
    if (coverQueue_.empty() || coverThread_.joinable()) {
      coverCv_.notify_one();
      return;
    }
  }
  coverStop_ = false;
  coverThread_ = std::thread([this] {
    for (;;) {
      std::vector<store::CoverJob> batch;
      {
        std::unique_lock<std::mutex> lock(coverMutex_);
        coverCv_.wait(lock,
                      [this] { return coverStop_ || !coverQueue_.empty(); });
        if (coverStop_)
          return;
        const size_t n = std::min<size_t>(24, coverQueue_.size());
        batch.assign(std::make_move_iterator(coverQueue_.begin()),
                     std::make_move_iterator(coverQueue_.begin() + n));
        coverQueue_.erase(coverQueue_.begin(), coverQueue_.begin() + n);
      }
      auto done = store::downloadCovers(std::move(batch), &coverStop_);
      std::lock_guard<std::mutex> lock(coverMutex_);
      for (auto &job : done)
        coverDone_.push_back(std::move(job));
    }
  });
}

void GameShell::pollRemoteCovers() {
  std::vector<store::CoverJob> done;
  {
    std::lock_guard<std::mutex> lock(coverMutex_);
    done.swap(coverDone_);
  }
  for (const auto &job : done)
    for (const GameEntry *game : filteredGames_)
      if (game->system == job.system && game->romPath == job.romPath)
        const_cast<GameEntry *>(game)->coverPath = job.dest;
}

void GameShell::stopCoverWorker() {
  {
    std::lock_guard<std::mutex> lock(coverMutex_);
    coverStop_ = true;
    coverQueue_.clear();
    coverDone_.clear();
  }
  coverCv_.notify_all();
  if (coverThread_.joinable())
    coverThread_.join();
}

void GameShell::handleControllerDeviceEvent(const SDL_Event &event) {
  if (event.type == SDL_CONTROLLERDEVICEADDED && !ctrl_) {
    ctrl_ = SDL_GameControllerOpen(event.cdevice.which);
    if (ctrl_)
      ctrlName_ = SDL_GameControllerName(ctrl_);
  }
  if (event.type == SDL_CONTROLLERDEVICEREMOVED && ctrl_ &&
      SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(ctrl_)) ==
          event.cdevice.which) {
    SDL_GameControllerClose(ctrl_);
    ctrl_ = nullptr;
    ctrlName_.clear();
  }
  if (event.type == SDL_CONTROLLERDEVICEREMOVED)
    ctrlRepeatBtn_ = -1;
}

GameShell::SourceChoice
GameShell::chooseLaunchSource(GameEntry &game,
                              const std::function<void()> &refreshControllers) {
  const auto *group = sourceGroupFor(game);
  if (!group || group->sources.size() < 2)
    return SourceChoice::Selected;
  std::vector<GameEntry> sources;
  for (const auto *source : group->sources)
    sources.push_back(*source);

  constexpr int x = 180, y = 80, width = 920, height = 560;
  constexpr int rowY = 180, rowH = 68, visibleRows = 6;
  int selected = 0, first = 0, stickDirection = 0;
  Uint32 stickNext = 0;
  auto move = [&](int delta) {
    selected =
        std::clamp(selected + delta, 0, static_cast<int>(sources.size()) - 1);
    first =
        std::clamp(first, std::max(0, selected - visibleRows + 1), selected);
  };
  auto finish = [&](SourceChoice choice) {
    game = sources[selected];
    return choice;
  };
  auto actionName = [&](const GameEntry &source) -> std::string {
    if (source.system == SystemType::SteamStore ||
        source.system == SystemType::EpicStore)
      return ownedInStore(source) ? "Launch owned game" : "Open store";
    if (store::isItchOwned(source))
      return "Open owned game page";
    if (!source.downloadUrl.empty()) {
      std::error_code ec;
      if (source.romPath.empty() || !fs::exists(source.romPath, ec))
        return "Download";
    }
    return "Launch";
  };
  while (true) {
    SDL_Event event{};
    while (SDL_PollEvent(&event)) {
      handleControllerDeviceEvent(event);
      if (event.type == SDL_CONTROLLERDEVICEADDED ||
          event.type == SDL_CONTROLLERDEVICEREMOVED)
        refreshControllers();
      if (event.type == SDL_QUIT)
        return SourceChoice::Quit;
      if (event.type == SDL_KEYDOWN) {
        switch (event.key.keysym.sym) {
        case SDLK_ESCAPE:
          return SourceChoice::Cancelled;
        case SDLK_UP:
          move(-1);
          break;
        case SDLK_DOWN:
          move(1);
          break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
          return finish(SourceChoice::Selected);
        case SDLK_f:
          if (!event.key.repeat)
            toggleFavorite(sources[selected]);
          break;
        case SDLK_p:
          if (!event.key.repeat)
            cycleProgress(sources[selected]);
          break;
        case SDLK_F3:
          return finish(SourceChoice::Collections);
        default:
          break;
        }
      } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
        switch (event.cbutton.button) {
        case SDL_CONTROLLER_BUTTON_B:
          return SourceChoice::Cancelled;
        case SDL_CONTROLLER_BUTTON_A:
          return finish(SourceChoice::Selected);
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
          move(-1);
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
          move(1);
          break;
        case SDL_CONTROLLER_BUTTON_Y:
          toggleFavorite(sources[selected]);
          break;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:
          cycleProgress(sources[selected]);
          break;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK:
          return finish(SourceChoice::Collections);
        default:
          break;
        }
      } else if (event.type == SDL_MOUSEWHEEL) {
        move(-event.wheel.y);
      } else if (event.type == SDL_MOUSEBUTTONDOWN &&
                 event.button.button == SDL_BUTTON_LEFT) {
        const int mx = event.button.x, my = event.button.y;
        if (mx < x || mx >= x + width || my < y || my >= y + height)
          return SourceChoice::Cancelled;
        if (mx >= x + 18 && mx < x + width - 18 && my >= rowY &&
            my < rowY + rowH * visibleRows) {
          const int hit = first + (my - rowY) / rowH;
          if (hit < static_cast<int>(sources.size())) {
            selected = hit;
            if (event.button.clicks >= 2)
              return finish(SourceChoice::Selected);
          }
        }
      }
    }
    if (ctrl_) {
      const int axis =
          SDL_GameControllerGetAxis(ctrl_, SDL_CONTROLLER_AXIS_LEFTY);
      const int direction = axis < -16000 ? -1 : axis > 16000 ? 1 : 0;
      const Uint32 now = SDL_GetTicks();
      if (direction && (direction != stickDirection || now >= stickNext)) {
        move(direction);
        stickNext = now + (direction != stickDirection ? 400 : 150);
      }
      stickDirection = direction;
    }
    SDL_RenderSetLogicalSize(renderer_, kW, kH);
    SDL_SetRenderDrawColor(renderer_, kColorBg.r, kColorBg.g, kColorBg.b, 255);
    SDL_RenderClear(renderer_);
    renderGrid();
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 190);
    SDL_RenderFillRect(renderer_, nullptr);
    SDL_Rect panel = {x, y, width, height};
    SDL_SetRenderDrawColor(renderer_, 15, 22, 42, 255);
    SDL_RenderFillRect(renderer_, &panel);
    renderText("Choose a source", x + 24, y + 18, kColorTextPri, fontLg_);
    renderText(game.displayName, x + 24, y + 56, kColorTextPri, fontMd_,
               width - 48);
    for (int i = first;
         i < std::min(first + visibleRows, static_cast<int>(sources.size()));
         ++i) {
      const GameEntry &source = sources[i];
      SDL_Rect row = {x + 18, rowY + (i - first) * rowH, width - 36, rowH - 4};
      SDL_SetRenderDrawColor(renderer_, i == selected ? 25 : 18,
                             i == selected ? 65 : 30, i == selected ? 110 : 50,
                             255);
      SDL_RenderFillRect(renderer_, &row);
      std::string label =
          GameLibrary::systemName(source.system) + " - " + actionName(source);
      if (DownloadManager::instance().isFavorite(source.romPath,
                                                 source.downloadUrl))
        label += " - Favorite";
      renderText(label, row.x + 12, row.y + 9, kColorTextPri, fontMd_,
                 row.w - 24);
      const std::string detail = !source.storeUrl.empty()  ? source.storeUrl
                                 : !source.romPath.empty() ? source.romPath
                                                           : source.downloadUrl;
      renderText(detail, row.x + 12, row.y + 34, kColorTextDim, fontSm_,
                 row.w - 24);
    }
    renderText("Enter / A / Double-click: Choose   Esc / B: Cancel   "
               "F / Y: Favorite   P / L3: Progress   F3 / R3: Collections",
               x + 24, y + height - 26, kColorTextPri, fontSm_, width - 48);
    renderDownloadStatus();
    SDL_RenderPresent(renderer_);
    SDL_Delay(16);
  }
}

// ─── Main loop
// ────────────────────────────────────────────────────────────────

void GameShell::run(GameLibrary &library, const std::string &coversDir,
                    bool autoLoadSteam, bool offerFirstRunSetup,
                    bool automaticDependencySetup) {
  library_ = &library;
  coversDir_ = coversDir;
  const char *autoSetup = std::getenv("OMNICON_AUTO_SETUP");
  automaticDependencySetup_ =
      automaticDependencySetup && !(autoSetup && std::string(autoSetup) == "0");
  std::string visibilityError;
  if (!loadFavoritesOnly(favoritesOnly_, visibilityError)) {
    std::cerr << "[GameShell] " << visibilityError << "\n";
    postShellMessage("Could not load library visibility: " + visibilityError);
  }
  steamLoading_ = false;
  steamCancel_ = false;
  steamCoversCancel_ = false;
  retroAchievementsCancel_ = false;
  retroAchievementsRefresh_ = false;
  refreshRetroAchievements();
  try {
    GameLibrary steamGames;
    for (const auto &game : library.games())
      if (game.system == SystemType::Steam)
        steamGames.games().push_back(game);
    steamCoversLoad_ =
        std::async(std::launch::async,
                   [snapshot = std::move(steamGames), covers = coversDir,
                    cancel = &steamCoversCancel_]() mutable {
                     snapshot.fetchSteamCovers(covers, cancel);
                     return snapshot;
                   });
  } catch (const std::system_error &error) {
    std::cerr << "[Steam] Could not start cover loading: " << error.what()
              << "\n";
    postShellMessage("Could not start Steam cover loading; see the terminal.");
  }
  std::string progressError;
  if (!progress_.load("saves/game_progress.txt", progressError)) {
    std::cerr << "[GameShell] " << progressError << "\n";
    postShellMessage("Could not load game progress: " + progressError);
  }
  std::string collectionError;
  if (!collections_.load("saves/game_collections.txt", collectionError) ||
      !collections_.refreshAliases(library.games(), collectionError)) {
    std::cerr << "[GameShell] " << collectionError << "\n";
    postShellMessage("Could not load collections: " + collectionError);
  }
  collectionsOpen_ = false;
  collectionNaming_ = false;
  activeCollection_.clear();
  currentFilter_ = -1;
  storeCancel_ = false;
  coverStop_ = false;
  steamStoreRequested_ = false;
  epicStoreRequested_ = false;
  itchState_ = ItchState::SignedOut;
  itchAuthorization_ = {};
  itchStatus_.clear();
  if (store::itchSignedIn())
    loadItchOwnedAsync();
  if (store::legendaryCommand().empty())
    epicState_ = EpicState::NoLegendary;
  else if (store::epicSignedIn())
    loadEpicOwnedAsync();
  else
    epicState_ = EpicState::SignedOut;
  rebuildFilter();
  computeFilterRects();

  if (!SaveManager::instance().init("saves/saves.db")) {
    std::cerr << "[GameShell] Save DB unavailable; existing save states are "
                 "protected. See the preceding error.\n";
    postShellMessage("Save states unavailable; check the terminal.");
  }

  ctrl_ = nullptr;
  ctrlName_.clear();
  for (int i = 0; i < SDL_NumJoysticks(); ++i) {
    if (SDL_IsGameController(i)) {
      ctrl_ = SDL_GameControllerOpen(i);
      if (ctrl_)
        ctrlName_ = SDL_GameControllerName(ctrl_);
      break;
    }
  }

  // Wait for the bridge only when first-time controller setup may be needed.
  // Otherwise the main event loop handles controllers that arrive later.
  if (!ctrl_ && !controllerMappingLoaded_) {
    bool wsl2 = false;
    {
      std::ifstream pv("/proc/version");
      std::string line;
      if (std::getline(pv, line))
        wsl2 = line.find("icrosoft") != std::string::npos;
    }
    if (wsl2) {
      Uint32 deadline = SDL_GetTicks() + 4000;
      while (SDL_GetTicks() < deadline && !ctrl_) {
        SDL_Delay(50);
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
          if (ev.type == SDL_CONTROLLERDEVICEADDED && !ctrl_) {
            ctrl_ = SDL_GameControllerOpen(ev.cdevice.which);
            if (ctrl_)
              ctrlName_ = SDL_GameControllerName(ctrl_);
          }
        }
      }
      if (ctrl_)
        std::cerr << "[GameShell] Controller ready: " << ctrlName_ << "\n";
    }
  }

  // Re-apply after library load – by now the Wayland compositor has almost
  // certainly delivered its fullscreen configure.  This is also the fallback
  // if SDL_PumpEvents() in init() wasn't enough.
  SDL_RenderSetLogicalSize(renderer_, kW, kH);

  // On WSLg/XWayland (RDP-RAIL), SDL pointer events are delivered in the
  // X11 logical coordinate space, which equals the compositor's logical
  // resolution (1280×720 = kW×kH here).  SDL_GetWindowSize() however returns
  // physical pixels (2560×1440 on a 2560×1440 display) because XWayland
  // exposes the window at physical size.  Any division by winW/winH or by
  // the render scale would therefore halve the coords and restrict interaction
  // to the top-left quadrant.  The raw coords are already in kW×kH space, so
  // pass them through unchanged.
  auto toLogical = [](int wx, int wy, int *lx, int *ly) {
    *lx = wx;
    *ly = wy;
  };

  bool quit = false;

  if (ctrl_ && !controllerMappingLoaded_) {
    std::cerr << "[GameShell] Launching controller setup.\n";
    runRebindScreen();
    rebuildFilter();
    computeFilterRects();
  } else if (!ctrl_ && !controllerMappingLoaded_) {
    std::cerr << "[GameShell] No controller detected; skipping setup.\n";
  }
  if (autoLoadSteam)
    loadSteamAccount();
  if (offerFirstRunSetup) {
    bool seen = false;
    std::string error;
    if (!readSetupSeen(seen, error))
      postShellMessage(error);
    if (!seen)
      openSetup(true);
  }

  std::vector<SDL_GameController *> additionalControllers;
  auto closeAdditionalControllers = [&]() {
    for (SDL_GameController *controller : additionalControllers)
      SDL_GameControllerClose(controller);
    additionalControllers.clear();
  };
  auto refreshAdditionalControllers = [&]() {
    for (auto it = additionalControllers.begin();
         it != additionalControllers.end();) {
      if (!SDL_GameControllerGetAttached(*it)) {
        SDL_GameControllerClose(*it);
        it = additionalControllers.erase(it);
      } else {
        ++it;
      }
    }
    if (!ctrl_ && !additionalControllers.empty()) {
      ctrl_ = additionalControllers.front();
      additionalControllers.erase(additionalControllers.begin());
      ctrlName_ = SDL_GameControllerName(ctrl_);
    }
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
      if (!SDL_IsGameController(i))
        continue;
      SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
      if (ctrl_ &&
          SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(ctrl_)) == id)
        continue;
      bool alreadyOpen = false;
      for (SDL_GameController *controller : additionalControllers) {
        if (SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller)) ==
            id) {
          alreadyOpen = true;
          break;
        }
      }
      if (!alreadyOpen) {
        SDL_GameController *controller = SDL_GameControllerOpen(i);
        if (controller && !ctrl_) {
          ctrl_ = controller;
          ctrlName_ = SDL_GameControllerName(ctrl_);
        } else if (controller) {
          additionalControllers.push_back(controller);
        } else {
          std::cerr << "[GameShell] Could not open additional controller: "
                    << SDL_GetError() << "\n";
        }
      }
    }
  };
  refreshAdditionalControllers();

  // Global F2 hotkey: opens the Macro Studio even while an emulator window
  // has focus (XInput2 raw key listener; no-op on pure Wayland).
  startMacroHotkeyListener();

  std::future<std::string> xbox360Install;
  GameEntry xbox360InstallTarget;
  std::vector<pid_t> externalGamePids;
  std::set<pid_t> playstationGamePids;
  std::map<pid_t, int> playstationReadyPipes;
  std::set<pid_t> fullscreenGamePids;
  bool gameLibraryHidden = false;
  std::set<pid_t> retroAchievementGamePids;
  while (!quit) {
    SDL_Event ev;
    bool pendingLaunch = false;
    GameEntry launchTarget;
    std::optional<RetroArchNetplaySession> pendingNetplaySession;

    for (auto it = playstationReadyPipes.begin();
         it != playstationReadyPipes.end();) {
      char ready = 0;
      const ssize_t count = read(it->second, &ready, 1);
      if (count < 0 &&
          (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)) {
        ++it;
        continue;
      }
      if (count == 1 && ready == 'R') {
        if (!gameLibraryHidden) {
          SDL_HideWindow(window_);
          gameLibraryHidden = true;
        }
      } else if (count != 0) {
        std::cerr
            << "[PlayStation] Could not read the game launch notification.\n";
        postShellMessage(
            "PlayStation: could not switch away from the library.");
      }
      close(it->second);
      it = playstationReadyPipes.erase(it);
    }

    for (auto it = externalGamePids.begin(); it != externalGamePids.end();) {
      int status = 0;
      const pid_t result = waitpid(*it, &status, WNOHANG);
      if (result == *it || (result < 0 && errno == ECHILD)) {
        if (retroAchievementGamePids.erase(*it))
          refreshRetroAchievements();
        if (playstationGamePids.erase(*it)) {
          const auto ready = playstationReadyPipes.find(*it);
          if (ready != playstationReadyPipes.end()) {
            close(ready->second);
            playstationReadyPipes.erase(ready);
          }
          if (result == *it && (!WIFEXITED(status) || WEXITSTATUS(status) != 0))
            postShellMessage(
                "PlayStation process failed; see terminal for details.");
        }
        fullscreenGamePids.erase(*it);
        if (playstationGamePids.empty() && fullscreenGamePids.empty() &&
            gameLibraryHidden) {
          SDL_ShowWindow(window_);
          SDL_RaiseWindow(window_);
          gameLibraryHidden = false;
        }
        if (lastLaunchedGamePid() == *it)
          setLastLaunchedGamePid(-1);
        it = externalGamePids.erase(it);
      } else {
        if (result < 0 && errno != EINTR)
          std::cerr << "[GameShell] Could not collect emulator process " << *it
                    << ": " << std::strerror(errno) << "\n";
        ++it;
      }
    }

    if (androidLaunchPid_ > 0) {
      int status = 0;
      const pid_t result = waitpid(androidLaunchPid_, &status, WNOHANG);
      if (result == androidLaunchPid_) {
        androidLaunchPid_ = -1;
        if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
          postShellMessage("Android ready. Press F5 or X to refresh apps.");
        else
          postShellMessage(
              "Android launch failed; see the terminal for details.");
      } else if (result < 0 && errno != EINTR) {
        std::cerr << "[Android] Could not collect launcher status: "
                  << std::strerror(errno) << "\n";
        androidLaunchPid_ = -1;
        postShellMessage("Android: could not read launcher status.");
      }
    }

    for (const auto &result : DownloadManager::instance().takeResults()) {
      if (result.path.empty()) {
        std::cerr << "[DL] " << result.entry.name << ": " << result.error
                  << "\n";
        if (result.error.rfind(DownloadManager::kStorageLimitError, 0) == 0)
          postShellMessage("Download cancelled: " + result.entry.name +
                               " - not enough space. Unfavorite games or raise "
                               "the limit (REPL: storage-limit <GB>)",
                           result.entry);
        else
          postShellMessage(
              std::string(result.entry.xbox360Addon ? "Add-on download failed: "
                                                    : "Download failed: ") +
                  (result.error.empty()
                       ? "No failure reason was reported; see log."
                       : result.error) +
                  "\n" + result.entry.name +
                  (result.entry.xbox360Addon ? " - select its game to retry."
                                             : " - select to retry."),
              result.entry);
        continue;
      }
      bool collectionUpdateFailed = false;
      for (auto &game : library_->games()) {
        if (game.downloadUrl != result.entry.url)
          continue;
        GameEntry updatedGame = game;
        updatedGame.romPath = result.path;
        if (!result.resolvedUrl.empty())
          updatedGame.downloadUrl = result.resolvedUrl;
        if (updatedGame.system == SystemType::Unknown)
          updatedGame.system = GameLibrary::systemFromExtension(
              fs::path(result.path).extension().string());
        std::string error;
        if (!collections_.reconcile(game, updatedGame, error)) {
          std::cerr << "[GameShell] " << error << "\n";
          collectionUpdateFailed = true;
        }
        game = std::move(updatedGame);
      }
      rebuildFilter();
      if (!result.error.empty()) {
        std::cerr << "[DL] " << result.entry.name << ": " << result.error
                  << "\n";
        postShellMessage(collectionUpdateFailed
                             ? "Download complete, but temporary cleanup and "
                               "collection update failed; see log."
                             : "Download complete, but temporary files could "
                               "not be removed; see log.");
      } else if (collectionUpdateFailed)
        postShellMessage(
            "Download complete, but collection update failed; see log.");
      else if (result.entry.xbox360Addon)
        postShellMessage("Add-on downloaded: " + result.entry.name);
      else if (GameLibrary::systemFromName(result.entry.system) ==
               SystemType::Xbox360)
        postShellMessage("Game downloaded: " + result.entry.name +
                         " (select to check add-ons)");
      else
        postShellMessage("Download complete: " + result.entry.name +
                         " (select to play)");
    }

    // Global hotkey fired while another window had focus: open the studio.
    if (macroHotkeyPending_.exchange(false)) {
      runMacroStudio();
      rebuildFilter();
      computeFilterRects();
    }

    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) {
        quit = true;
        break;
      }

      // ── Window resize (e.g. display change or async fullscreen settle) ─
      if (ev.type == SDL_WINDOWEVENT &&
          (ev.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
           ev.window.event == SDL_WINDOWEVENT_RESIZED)) {
        SDL_RenderSetLogicalSize(renderer_, kW, kH);
      }
      if (ev.type == SDL_WINDOWEVENT && refreshAfterBrowser_ &&
          (ev.window.event == SDL_WINDOWEVENT_RESTORED ||
           ev.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)) {
        refreshAfterBrowser_ = false;
        if (setupOpen_ && !setupActivity_)
          refreshReadiness();
      }

      if (setupOpen_) {
        handleControllerDeviceEvent(ev);
        if (ev.type == SDL_CONTROLLERDEVICEADDED ||
            ev.type == SDL_CONTROLLERDEVICEREMOVED)
          refreshAdditionalControllers();
        handleSetupEvent(ev);
        continue;
      }

      if ((ev.type == SDL_CONTROLLERBUTTONDOWN ||
           ev.type == SDL_CONTROLLERBUTTONUP) &&
          !(SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS))
        continue;

      if (collectionsOpen_) {
        handleCollectionsEvent(ev);
        continue;
      }

      // ── Keyboard ─────────────────────────────────────────────────────
      if (ev.type == SDL_KEYDOWN) {
        switch (ev.key.keysym.sym) {
        case SDLK_F1:
          // Open the interactive controller-rebind screen.
          closeAdditionalControllers();
          runRebindScreen();
          refreshAdditionalControllers();
          rebuildFilter();
          computeFilterRects();
          break;
        case SDLK_F2:
          // Open the "Create Macro" studio (pauses a running game).
          if (!searchActive_) {
            runMacroStudio();
            rebuildFilter();
            computeFilterRects();
          }
          break;
        case SDLK_F3:
          if (!searchActive_ && !ev.key.repeat)
            openCollections();
          break;
        case SDLK_F4:
          if (!ev.key.repeat)
            openSetup();
          break;
        case SDLK_ESCAPE:
          if (searchActive_) {
            if (!searchQuery_.empty()) {
              searchQuery_.clear();
            } else {
              searchActive_ = false;
              SDL_StopTextInput();
            }
            rebuildFilter();
            computeFilterRects();
          } else if (xboxSignInWaiting()) {
            cancelXboxSignIn();
          } else {
            quit = true;
          }
          break;
        case SDLK_BACKSPACE:
          if (searchActive_ && !searchQuery_.empty()) {
            // Remove last UTF-8 code point
            while (searchQuery_.size() > 1 &&
                   (static_cast<unsigned char>(searchQuery_.back()) & 0xC0) ==
                       0x80)
              searchQuery_.pop_back();
            searchQuery_.pop_back();
            rebuildFilter();
            computeFilterRects();
          }
          break;
        case SDLK_f:
          if (ev.key.keysym.mod & KMOD_CTRL) {
            searchActive_ = true;
            SDL_StartTextInput();
          } else if (!searchActive_) {
            toggleSelectedFavorite();
          }
          break;
        case SDLK_m:
          // Ctrl+M — same as F2: open the "Create Macro" studio.
          if (!searchActive_ && (ev.key.keysym.mod & KMOD_CTRL)) {
            runMacroStudio();
            rebuildFilter();
            computeFilterRects();
          }
          break;
        case SDLK_v:
          // Ctrl+V in the Epic Games tab: paste the Epic login code.
          if (!searchActive_ && (ev.key.keysym.mod & KMOD_CTRL) &&
              currentFilter_ >= 0 && currentFilter_ < kNumSystems &&
              kSystems[currentFilter_] == SystemType::EpicGames &&
              epicState_ == EpicState::WaitingCode)
            pasteEpicCode();
          else if (!searchActive_ && (ev.key.keysym.mod & KMOD_CTRL) &&
                   itchState_ == ItchState::WaitingCode &&
                   (currentFilter_ == -1 ||
                    (currentFilter_ >= 0 && currentFilter_ < kNumSystems &&
                     kSystems[currentFilter_] == SystemType::ItchStore)))
            pasteItchCode();
          break;
        case SDLK_p:
          if (!searchActive_ && !ev.key.repeat &&
              !(ev.key.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)))
            cycleSelectedProgress();
          break;
        case SDLK_n:
          if (!searchActive_ && !ev.key.repeat &&
              !(ev.key.keysym.mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) &&
              !filteredGames_.empty())
            requestOnlinePlay(*filteredGames_[selectedIdx_],
                              pendingNetplaySession);
          if (pendingNetplaySession) {
            launchTarget = *filteredGames_[selectedIdx_];
            pendingLaunch = true;
          }
          break;
        case SDLK_LEFT:
          moveSelection(-1);
          break;
        case SDLK_RIGHT:
          moveSelection(1);
          break;
        case SDLK_UP:
          moveSelection(-kCols);
          break;
        case SDLK_DOWN:
          moveSelection(kCols);
          break;
        case SDLK_PAGEUP:
          if (!xboxPromptActive() && page_ > 0)
            showPage(page_ - 1);
          break;
        case SDLK_PAGEDOWN:
          if (!xboxPromptActive() && page_ + 1 < pageCount())
            showPage(page_ + 1);
          break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
          if (xboxPromptActive()) {
            xboxPromptAction();
          } else if (!filteredGames_.empty()) {
            launchTarget = *filteredGames_[selectedIdx_];
            pendingLaunch = true;
          }
          break;
        case SDLK_F6:
          // Pick up cover images downloaded while the shell is open.
          for (const GameEntry *game : filteredGames_)
            if (game->coverPath.empty())
              const_cast<GameEntry *>(game)->coverLookupDone = false;
          showPage(page_, selectedIdx_);
          break;
        case SDLK_F5:
          if (currentFilter_ >= 0 && currentFilter_ < kNumSystems &&
              kSystems[currentFilter_] == SystemType::ItchStore &&
              itchState_ == ItchState::Ready)
            loadItchOwnedAsync();
          else if (xboxCloudFilterActive() && !xboxSignInWaiting() &&
                   !xboxLoading_ && xboxSignedIn())
            reloadXboxLibrary();
          else if (currentFilter_ >= 0 && currentFilter_ < kNumSystems &&
                   kSystems[currentFilter_] == SystemType::Android)
            reloadAndroidLibrary();
          break;
        case SDLK_s:
          if (!searchActive_ && xboxPromptActive() && !xboxSignInWaiting() &&
              !xboxLoading_)
            startXboxSignIn();
          break;
        // 0 = All, 1-9 = system filter (disabled while search is active)
        case SDLK_0:
          if (!searchActive_) {
            currentFilter_ = -1;
            rebuildFilter();
            computeFilterRects();
          }
          break;
        case SDLK_1:
        case SDLK_2:
        case SDLK_3:
        case SDLK_4:
        case SDLK_5:
        case SDLK_6:
        case SDLK_7:
        case SDLK_8:
        case SDLK_9: {
          if (!searchActive_) {
            int fi = ev.key.keysym.sym - SDLK_1;
            if (fi < kNumSystems) {
              currentFilter_ = fi;
              rebuildFilter();
              computeFilterRects();
            }
          }
          break;
        }
        default:
          break;
        }
      }

      // ── Mouse motion ─────────────────────────────────────────────────
      if (ev.type == SDL_MOUSEMOTION) {
        int lx, ly;
        toLogical(ev.motion.x, ev.motion.y, &lx, &ly);
        hoverIdx_ = gameAtMouse(lx, ly);
        hoverStar_ = !xboxPromptActive() && starAtMouse(hoverIdx_, lx, ly);
        hoverDropdown_ = dropdownItemAtMouse(lx, ly);
      }

      // ── Text input (search) ───────────────────────────────────────────
      if (ev.type == SDL_TEXTINPUT && searchActive_) {
        searchQuery_ += ev.text.text;
        rebuildFilter();
        computeFilterRects();
      }

      // ── Mouse button ─────────────────────────────────────────────────
      if (ev.type == SDL_MOUSEBUTTONDOWN &&
          ev.button.button == SDL_BUTTON_LEFT) {
        int mx, my;
        toLogical(ev.button.x, ev.button.y, &mx, &my);
        const SDL_Rect setupButton = setupButtonRect();
        if (mx >= setupButton.x && mx < setupButton.x + setupButton.w &&
            my >= setupButton.y && my < setupButton.y + setupButton.h) {
          openSetup();
          continue;
        }
        // DEBUG: print raw and logical coords so we can tune the transform
        {
          int ww, wh, ow, oh;
          SDL_GetWindowSize(window_, &ww, &wh);
          SDL_GetRendererOutputSize(renderer_, &ow, &oh);
          std::cerr << "[Click] raw=(" << ev.button.x << "," << ev.button.y
                    << ") logical=(" << mx << "," << my << ") winSize=" << ww
                    << "x" << wh << " outSize=" << ow << "x" << oh
                    << " kW=" << kW << " kH=" << kH
                    << " gameAtMouse=" << gameAtMouse(mx, my) << "\n";
        }
        int fi = filterBtnAtMouse(mx, my);
        int di = dropdownItemAtMouse(mx, my);
        const int pageBtn = pageButtonAtMouse(mx, my);
        if (fi == -3) {
          openCollections();
        } else if (di >= 0) {
          currentFilter_ = di;
          openFamily_ = -1;
          rebuildFilter();
          computeFilterRects();
        } else if (fi >= kNumSystems + 1) {
          int fam = fi - kNumSystems - 1;
          openFamily_ = (openFamily_ == fam) ? -1 : fam;
          layoutDropdown();
        } else if (fi >= -1) {
          openFamily_ = -1;
          currentFilter_ = fi;
          rebuildFilter();
          computeFilterRects();
        } else if (openFamily_ >= 0) {
          openFamily_ = -1;
          layoutDropdown();
        } else if (pageBtn != 0) {
          const int target = page_ + pageBtn;
          if (target >= 0 && target < pageCount())
            showPage(target);
        } else {
          // Game grid clicked
          int gi = gameAtMouse(mx, my);
          if (xboxPromptActive()) {
            xboxPromptAction();
          } else if (starAtMouse(gi, mx, my)) {
            // Star clicked: toggle favorite without launching the game.
            selectedIdx_ = gi;
            lastClickIdx_ = -1;
            toggleFavorite(*filteredGames_[gi]);
          } else if (progressAtMouse(gi, mx, my)) {
            selectedIdx_ = gi;
            lastClickIdx_ = -1;
            cycleProgress(*filteredGames_[gi]);
          } else if (gi >= 0) {
            Uint32 now = SDL_GetTicks();
            if (gi == lastClickIdx_ && now - lastClickMs_ < 400) {
              // Double-click → launch
              launchTarget = *filteredGames_[gi];
              pendingLaunch = true;
              lastClickIdx_ = -1;
            } else {
              selectedIdx_ = gi;
              lastClickIdx_ = gi;
              lastClickMs_ = now;
            }
          }
        }
      }

      // ── Mouse wheel ──────────────────────────────────────────────────
      if (ev.type == SDL_MOUSEWHEEL) {
        int totalRows =
            (static_cast<int>(filteredGames_.size()) + kCols - 1) / kCols;
        scrollRow_ -= ev.wheel.y;
        int maxRow = std::max(0, totalRows - 2);
        scrollRow_ = std::max(0, std::min(scrollRow_, maxRow));
      }

      // ── Controller ───────────────────────────────────────────────────
      if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
        switch (ev.cbutton.button) {
        case SDL_CONTROLLER_BUTTON_BACK:
          openSetup();
          break;
        case SDL_CONTROLLER_BUTTON_B:
          if (xboxSignInWaiting())
            cancelXboxSignIn();
          else
            quit = true;
          break;
        case SDL_CONTROLLER_BUTTON_X:
          if (xboxCloudFilterActive()) {
            if (!xboxSignInWaiting() && !xboxLoading_ && xboxSignedIn())
              reloadXboxLibrary();
          } else if (currentFilter_ >= 0 && currentFilter_ < kNumSystems &&
                     kSystems[currentFilter_] == SystemType::Android)
            reloadAndroidLibrary();
          else if (!filteredGames_.empty()) {
            requestOnlinePlay(*filteredGames_[selectedIdx_],
                              pendingNetplaySession);
            if (pendingNetplaySession) {
              launchTarget = *filteredGames_[selectedIdx_];
              pendingLaunch = true;
            }
          }
          break;
        case SDL_CONTROLLER_BUTTON_Y:
          if (xboxPromptActive()) {
            if (!xboxSignInWaiting() && !xboxLoading_)
              startXboxSignIn();
          } else {
            toggleSelectedFavorite();
          }
          break;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:
          cycleSelectedProgress();
          break;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK:
          openCollections();
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
          moveSelection(-1);
          ctrlRepeatBtn_ = SDL_CONTROLLER_BUTTON_DPAD_LEFT;
          ctrlRepeatNext_ = SDL_GetTicks() + 400;
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
          moveSelection(1);
          ctrlRepeatBtn_ = SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
          ctrlRepeatNext_ = SDL_GetTicks() + 400;
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
          moveSelection(-kCols);
          ctrlRepeatBtn_ = SDL_CONTROLLER_BUTTON_DPAD_UP;
          ctrlRepeatNext_ = SDL_GetTicks() + 400;
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
          moveSelection(kCols);
          ctrlRepeatBtn_ = SDL_CONTROLLER_BUTTON_DPAD_DOWN;
          ctrlRepeatNext_ = SDL_GetTicks() + 400;
          break;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: {
          // Cycle filter backwards (All → systems → Downloaded → All)
          int idx =
              currentFilter_ == kNumSystems + 1
                  ? 0
                  : (currentFilter_ + 1 + kNumSystems + 1) % (kNumSystems + 2);
          currentFilter_ = idx - 1;
          rebuildFilter();
          computeFilterRects();
          break;
        }
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: {
          // Cycle filter forwards (All → systems → Downloaded → All)
          int idx = currentFilter_ == kNumSystems + 1
                        ? 0
                        : (currentFilter_ + 2) % (kNumSystems + 2);
          currentFilter_ = idx - 1;
          rebuildFilter();
          computeFilterRects();
          break;
        }
        case SDL_CONTROLLER_BUTTON_A:
        case SDL_CONTROLLER_BUTTON_START:
          if (xboxPromptActive()) {
            xboxPromptAction();
          } else if (!filteredGames_.empty()) {
            launchTarget = *filteredGames_[selectedIdx_];
            pendingLaunch = true;
          }
          break;
        default:
          break;
        }
      }

      if (ev.type == SDL_CONTROLLERBUTTONUP) {
        if (ev.cbutton.button == static_cast<Uint8>(ctrlRepeatBtn_))
          ctrlRepeatBtn_ = -1;
      }

      handleControllerDeviceEvent(ev);
      if (ev.type == SDL_CONTROLLERDEVICEADDED ||
          ev.type == SDL_CONTROLLERDEVICEREMOVED)
        refreshAdditionalControllers();
    }

    // ── Controller: D-pad auto-repeat ─────────────────────────────────────
    const bool libraryFocused =
        (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0;
    if (!libraryFocused) {
      ctrlRepeatBtn_ = -1;
      ctrlStickDir_ = -1;
    }
    if (libraryFocused && !setupOpen_ && ctrlRepeatBtn_ >= 0) {
      Uint32 now = SDL_GetTicks();
      if (now >= ctrlRepeatNext_) {
        switch (ctrlRepeatBtn_) {
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
          moveSelection(-1);
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
          moveSelection(1);
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
          moveSelection(-kCols);
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
          moveSelection(kCols);
          break;
        }
        ctrlRepeatNext_ = now + 150;
      }
    }

    // ── Controller: left analogue stick navigation ────────────────────────
    if (libraryFocused && !setupOpen_ && ctrl_) {
      constexpr Sint16 kThresh = 12000;
      Sint16 lx = SDL_GameControllerGetAxis(ctrl_, SDL_CONTROLLER_AXIS_LEFTX);
      Sint16 ly = SDL_GameControllerGetAxis(ctrl_, SDL_CONTROLLER_AXIS_LEFTY);
      if (std::abs(lx) < kThresh && std::abs(ly) < kThresh) {
        for (SDL_GameController *controller : additionalControllers) {
          Sint16 otherX =
              SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTX);
          Sint16 otherY =
              SDL_GameControllerGetAxis(controller, SDL_CONTROLLER_AXIS_LEFTY);
          if (std::abs(otherX) >= kThresh || std::abs(otherY) >= kThresh) {
            lx = otherX;
            ly = otherY;
            break;
          }
        }
      }
      // Diagonal: prefer the dominant axis
      int stickDir = -1;
      if (std::abs(lx) >= std::abs(ly)) {
        if (lx < -kThresh)
          stickDir = SDL_CONTROLLER_BUTTON_DPAD_LEFT;
        else if (lx > kThresh)
          stickDir = SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
      } else {
        if (ly < -kThresh)
          stickDir = SDL_CONTROLLER_BUTTON_DPAD_UP;
        else if (ly > kThresh)
          stickDir = SDL_CONTROLLER_BUTTON_DPAD_DOWN;
      }

      Uint32 now = SDL_GetTicks();
      if (stickDir != ctrlStickDir_) {
        ctrlStickDir_ = stickDir;
        if (stickDir >= 0) {
          // Fire immediately on first entry into a new direction
          switch (stickDir) {
          case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
            moveSelection(-1);
            break;
          case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
            moveSelection(1);
            break;
          case SDL_CONTROLLER_BUTTON_DPAD_UP:
            moveSelection(-kCols);
            break;
          case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
            moveSelection(kCols);
            break;
          }
          ctrlStickNext_ = now + 400;
        }
      } else if (stickDir >= 0 && now >= ctrlStickNext_) {
        switch (stickDir) {
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
          moveSelection(-1);
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:
          moveSelection(1);
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:
          moveSelection(-kCols);
          break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
          moveSelection(kCols);
          break;
        }
        ctrlStickNext_ = now + 150;
      }
    }

    bool xbox360Ready = false;
    if (!quit && xbox360Install.valid() &&
        xbox360Install.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
      try {
        const std::string error = xbox360Install.get();
        if (error.empty()) {
          launchTarget = xbox360InstallTarget;
          pendingLaunch = true;
          xbox360Ready = true;
        } else {
          std::cerr << "[Xbox 360] " << error << "\n";
          postShellMessage("Xbox 360 add-on setup failed: " + error);
          pendingLaunch = false;
        }
      } catch (const std::exception &error) {
        std::cerr << "[Xbox 360] Add-on setup failed: " << error.what() << "\n";
        postShellMessage(std::string("Xbox 360 add-on setup failed: ") +
                         error.what());
        pendingLaunch = false;
      }
    }

    if (pendingLaunch && !quit && !xbox360Ready) {
      const SourceChoice choice =
          chooseLaunchSource(launchTarget, refreshAdditionalControllers);
      if (choice != SourceChoice::Selected) {
        pendingLaunch = false;
        if (choice == SourceChoice::Quit)
          quit = true;
        else if (choice == SourceChoice::Collections) {
          openCollections();
          collectionHasGame_ = true;
          collectionGame_ = launchTarget;
        }
      }
    }

    if (pendingLaunch && !quit) {
      const bool launchesExternally =
          launchTarget.system == SystemType::Steam ||
          launchTarget.system == SystemType::SteamStore ||
          launchTarget.system == SystemType::EpicStore ||
          isProviderStore(launchTarget.system) ||
          launchTarget.system == SystemType::Minecraft ||
          launchTarget.system == SystemType::EpicGames ||
          launchTarget.system == SystemType::Android ||
          launchTarget.system == SystemType::XboxOne ||
          launchTarget.system == SystemType::XboxSeriesX;
      const bool needsLocalContent =
          !launchesExternally ||
          (launchTarget.system == SystemType::Android &&
           launchTarget.romPath != kAndroidStoreId &&
           !AndroidConsoleLauncher::isAppId(launchTarget.romPath));
      if (launchTarget.system == SystemType::ItchStore &&
          launchTarget.romPath == "ITCH_ACCOUNT") {
        itchAccountAction();
        goto done;
      }
      if (launchTarget.system == SystemType::EpicGames &&
          launchTarget.romPath == kEpicLauncherId) {
        epicTileAction();
        goto done;
      }
      if (xbox360Install.valid()) {
        postShellMessage("Xbox 360 add-on installation is still in progress.");
        goto done;
      }
      if (!xbox360Ready && launchTarget.system == SystemType::Xbox360 &&
          !GameLibrary::isXbox360Addon(launchTarget)) {
        auto &downloads = DownloadManager::instance();
        const auto addons = library_->xbox360AddonsFor(launchTarget);
        std::vector<QueuedDownload> bundle;
        bool missing = false;
        if ((launchTarget.romPath.empty() ||
             !fs::exists(launchTarget.romPath)) &&
            !launchTarget.downloadUrl.empty()) {
          const std::string cached =
              downloads.localPath(launchTarget.downloadUrl);
          if (cached.empty()) {
            QueuedDownload game;
            game.id = launchTarget.dbId;
            game.name = launchTarget.displayName;
            game.url = launchTarget.downloadUrl;
            game.system = GameLibrary::systemName(launchTarget.system);
            bundle.push_back(std::move(game));
            missing = true;
          } else {
            launchTarget.romPath = cached;
          }
        }
        std::vector<std::string> addonPaths;
        for (const GameEntry *addon : addons) {
          std::string path = downloads.localPath(addon->downloadUrl);
          if (path.empty())
            path = addon->romPath;
          std::vector<xbox360::Package> packages;
          std::string error;
          const bool available =
              !path.empty() && xbox360::findAddons(path, packages, error);
          if (!available) {
            missing = true;
            if (!path.empty())
              std::cerr << "[Xbox 360] " << addon->displayName << ": " << error
                        << "\n";
          } else {
            addonPaths.push_back(path);
          }
          if (!available || downloads.isDownloaded(addon->downloadUrl)) {
            QueuedDownload item;
            item.id = addon->dbId;
            item.name = addon->catalogName.empty() ? addon->displayName
                                                   : addon->catalogName;
            item.url = addon->downloadUrl;
            item.system = "Xbox 360";
            item.xbox360Addon = true;
            item.parentUrl = launchTarget.downloadUrl;
            bundle.push_back(std::move(item));
          }
        }
        if (!bundle.empty())
          downloads.enqueueBatch(bundle);
        if (missing) {
          postShellMessage("Xbox 360 game and add-ons queued: " +
                           launchTarget.displayName);
          goto done;
        }
        if (!addonPaths.empty()) {
          std::string error;
          const fs::path contentRoot = xbox360::contentRoot(error);
          if (contentRoot.empty()) {
            std::cerr << "[Xbox 360] " << error << "\n";
            postShellMessage("Xbox 360 add-on setup failed: " + error);
            goto done;
          }
          bool installed = true;
          for (const auto &path : addonPaths) {
            if (!xbox360::verifyInstalledAddons(path, contentRoot,
                                                launchTarget.romPath, error)) {
              installed = false;
              break;
            }
          }
          if (!installed) {
            xbox360InstallTarget = launchTarget;
            try {
              xbox360Install = std::async(
                  std::launch::async,
                  [addonPaths, contentRoot, gamePath = launchTarget.romPath] {
                    std::string installError;
                    for (const auto &path : addonPaths)
                      if (!xbox360::installAddons(path, contentRoot, gamePath,
                                                  installError))
                        return installError;
                    return std::string();
                  });
            } catch (const std::system_error &error) {
              std::cerr << "[Xbox 360] Could not start add-on installation: "
                        << error.what() << "\n";
              postShellMessage(
                  "Xbox 360: could not start add-on installation.");
              goto done;
            }
            postShellMessage("Installing Xbox 360 add-ons: " +
                             launchTarget.displayName);
            goto done;
          }
        }
      }
      // If the ROM is not local but we have a download URL, fetch it first.
      // Steam and Xbox Cloud games launch externally; nothing to download
      // and the shell stays open.
      if (needsLocalContent && !launchTarget.downloadUrl.empty() &&
          (launchTarget.romPath.empty() ||
           !std::filesystem::exists(launchTarget.romPath) ||
           (launchTarget.system == SystemType::NintendoSwitch2 &&
            !switch2::isLaunchable(launchTarget.romPath)))) {

        auto &downloads = DownloadManager::instance();
        const std::string localRom =
            downloads.localPath(launchTarget.downloadUrl);
        if (localRom.empty() || !fs::exists(localRom)) {
          QueuedDownload qd;
          qd.id = launchTarget.dbId;
          qd.name = launchTarget.displayName;
          qd.url = launchTarget.downloadUrl;
          qd.system = GameLibrary::systemName(launchTarget.system);
          downloads.enqueue(qd);
          postShellMessage("Download queued: " + qd.name);
          goto done;
        }
        launchTarget.romPath = localRom;
        // Re-detect system from the extracted file's extension if still
        // Unknown.
        if (launchTarget.system == SystemType::Unknown) {
          std::string ext = fs::path(localRom).extension().string();
          for (auto &c : ext)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
          launchTarget.system = GameLibrary::systemFromExtension(ext);
        }
      }

      if (launchTarget.system == SystemType::Unknown &&
          !launchTarget.romPath.empty()) {
        const std::string ext =
            fs::path(launchTarget.romPath).extension().string();
        launchTarget.system = GameLibrary::systemFromExtension(ext);
      }

      if (modern_console::supports(launchTarget.system)) {
        try {
          const auto launcher = modern_console::launcher(launchTarget.system);
          if (!launcher.core &&
              external_launch::findExecutable(launcher.command).empty()) {
            postShellMessage(
                modern_console::missingLauncher(launchTarget.system) +
                    " Checking launcher setup; its source row will be "
                    "selected. "
                    "Enter/A in Activity reopens these diagnostics.",
                launchTarget.system);
            openLauncherSetup(launchTarget.system);
            goto done;
          }
        } catch (const fs::filesystem_error &error) {
          postShellMessage(std::string("Cannot inspect selected emulator: ") +
                               error.what() + ". See Setup for details.",
                           launchTarget.system);
          openLauncherSetup(launchTarget.system);
          goto done;
        }
      }
      if (launchesExternally) {
        RetroArchNetplaySessionScope netplayScope(
            pendingNetplaySession ? &*pendingNetplaySession : nullptr);
        launchGame(launchTarget);
      } else if (launchTarget.system != SystemType::Unknown &&
                 !usesBuiltinEmulator(launchTarget.system)) {
        const char *switchLauncher = std::getenv("OMNICON_SWITCH_LAUNCHER");
        const bool usesLichii =
            launchTarget.system == SystemType::NintendoSwitch2 ||
            (launchTarget.system == SystemType::NintendoSwitch &&
             (!switchLauncher || !*switchLauncher) &&
             NintendoSwitch2ConsoleLauncher::available());
        const bool hideForGame =
            usesLichii ||
            launchTarget.system == SystemType::FamicomDiskSystem ||
            launchTarget.system == SystemType::PCEngineCD ||
            launchTarget.system == SystemType::NeoGeoAES ||
            launchTarget.system == SystemType::NeoGeoMVS;
        int readyPipe[2] = {-1, -1};
        if ((launchTarget.system == SystemType::PS4 ||
             launchTarget.system == SystemType::PS5) &&
            pipe2(readyPipe, O_CLOEXEC | O_NONBLOCK) != 0) {
          std::cerr
              << "[PlayStation] Could not create launch notification pipe: "
              << std::strerror(errno) << "\n";
          postShellMessage(
              "PlayStation: could not prepare the fullscreen launch.");
          goto done;
        }
        if (hideForGame && !gameLibraryHidden) {
          SDL_HideWindow(window_);
          gameLibraryHidden = true;
        }
        setLastLaunchedGamePid(-1);
        launchGame(launchTarget, readyPipe[1]);
        if (readyPipe[1] >= 0)
          close(readyPipe[1]);
        if (lastLaunchedGamePid() > 0) {
          externalGamePids.push_back(lastLaunchedGamePid());
          if (isRetroAchievementSystem(launchTarget.system))
            retroAchievementGamePids.insert(lastLaunchedGamePid());
          if (hideForGame)
            fullscreenGamePids.insert(lastLaunchedGamePid());
          if (launchTarget.system == SystemType::PS4 ||
              launchTarget.system == SystemType::PS5) {
            playstationGamePids.insert(lastLaunchedGamePid());
            playstationReadyPipes.emplace(lastLaunchedGamePid(), readyPipe[0]);
          }
        } else if (readyPipe[0] >= 0) {
          close(readyPipe[0]);
        }
        if (hideForGame && fullscreenGamePids.empty() &&
            playstationGamePids.empty() && gameLibraryHidden) {
          SDL_ShowWindow(window_);
          SDL_RaiseWindow(window_);
          gameLibraryHidden = false;
        }
      } else {
        ReturnScreenProcess returnScreen;
        closeAdditionalControllers();
        if (ctrl_) {
          SDL_GameControllerClose(ctrl_);
          ctrl_ = nullptr;
          ctrlName_.clear();
        }
        cleanup();
        // Ensure bridge is still alive before the emulator starts SDL.
        // (bridge is a separate process so it normally survives, but
        //  restart it if it crashed during a previous session.)
        if (std::system("pgrep -f '[u]input_client.py' >/dev/null 2>&1") != 0 &&
            std::filesystem::exists("controller_bridge/start_bridge.sh")) {
          std::cerr << "[GameShell] Bridge not running — restarting...\n";
          std::system("modprobe uinput 2>/dev/null; bash "
                      "controller_bridge/start_bridge.sh >/dev/null 2>&1 &");
          SDL_Delay(1500); // brief pause so uinput device appears before
                           // emulator's SDL_Init
        }
        setLastLaunchedGamePid(-1);
        launchGame(launchTarget);
        if (isRetroAchievementSystem(launchTarget.system))
          refreshRetroAchievements();
        if (launchTarget.system == SystemType::Unknown) {
          const pid_t gamePid = lastLaunchedGamePid();
          if (gamePid > 0) {
            pid_t waited;
            do {
              waited = waitpid(gamePid, nullptr, 0);
            } while (waited < 0 && errno == EINTR);
            if (waited < 0)
              std::cerr << "[GameShell] Could not wait for emulator process "
                        << gamePid << ": " << std::strerror(errno) << "\n";
            setLastLaunchedGamePid(-1);
            stopMacroEngine();
          }
        }
        bool libraryReady = false;
        {
          std::unique_ptr<ReturnToLibraryScreen> localReturnScreen;
          if (!returnScreen.ready())
            localReturnScreen = std::make_unique<ReturnToLibraryScreen>();
          libraryReady = init(true);
          if (libraryReady) {
            SDL_RenderSetLogicalSize(renderer_, kW, kH);
            rebuildFilter();
            computeFilterRects();
            for (int i = 0; i < SDL_NumJoysticks(); ++i) {
              if (SDL_IsGameController(i)) {
                ctrl_ = SDL_GameControllerOpen(i);
                if (ctrl_)
                  ctrlName_ = SDL_GameControllerName(ctrl_);
                break;
              }
            }
            refreshAdditionalControllers();
            render();
            SDL_ShowWindow(window_);
            SDL_RaiseWindow(window_);
          }
        }
        if (!libraryReady)
          break;
      }
    done:;
    }

    if (!quit) {
      pollXboxSignIn();
      pollSteamAccount();
      pollSteamCovers();
      pollRetroAchievements();
      pollStoreResults();
      pollRemoteCovers();
      pollReadiness();
      pollDependencyInstall();
      updateProviderReadiness();
      pollBrowserPages();
      if (setupOpen_ && setupActivity_)
        refreshSetupHistory();
      render();
    }
  }

  if (setupOpen_)
    closeSetup();
  readinessCancel_ = true;
  stopMacroHotkeyListener();
  steamCancel_ = true;
  steamCoversCancel_ = true;
  retroAchievementsCancel_ = true;
  storeCancel_ = true;
  stopCoverWorker();
  for (auto &job : storeJobs_)
    if (job.valid())
      job.wait();
  storeJobs_.clear();
  {
    std::lock_guard<std::mutex> lock(storeMutex_);
    storeResults_.clear();
  }
  filteredGames_.clear();
  allFilteredGames_.clear();
  steamStore_.clear();
  steamStore_.shrink_to_fit();
  epicStore_.clear();
  epicStore_.shrink_to_fit();
  if (steamLoad_.valid())
    steamLoad_.wait();
  if (steamCoversLoad_.valid())
    steamCoversLoad_.wait();
  if (retroAchievementsLoad_.valid())
    retroAchievementsLoad_.wait();
  if (androidLaunchPid_ > 0) {
    const pid_t pid = androidLaunchPid_;
    androidLaunchPid_ = -1;
    std::thread([pid]() {
      while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
      }
    }).detach();
  }
  for (const auto &ready : playstationReadyPipes)
    close(ready.second);
  for (const pid_t pid : externalGamePids) {
    std::thread([pid]() {
      while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
      }
    }).detach();
  }
  cancelXboxSignIn();
  closeAdditionalControllers();
  if (ctrl_) {
    SDL_GameControllerClose(ctrl_);
    ctrl_ = nullptr;
    ctrlName_.clear();
  }
}

// ─── Game launch
// ──────────────────────────────────────────────────────────────

// Systems emulated in-process: runInteractive() blocks the shell until the
// game exits.  Everything else launches an external emulator and returns.
static bool usesBuiltinEmulator(SystemType sys) {
  if (RetroAchievementsLauncher::supports(sys))
    return false;
  switch (sys) {
  case SystemType::NES:
  case SystemType::SNES:
  case SystemType::GameBoy:
  case SystemType::GameBoyColor:
  case SystemType::GBA:
  case SystemType::NDS:
  case SystemType::ThreeDS:
  case SystemType::Atari2600:
  case SystemType::Atari5200:
  case SystemType::Atari800:
  case SystemType::SegaGenesis:
  case SystemType::N64:
  case SystemType::PS2:
  case SystemType::PS3:
  case SystemType::GameCube:
  case SystemType::Odyssey:
    return true;
  default:
    return false;
  }
}

std::optional<RetroArchNetplaySession>
GameShell::runNetplayPrompt(const GameEntry &game) {
  bool joinSelected = false;
  bool enteringAddress = false;
  bool running = true;
  std::string addressInput;
  std::string error;
  std::optional<RetroArchNetplaySession> session;

  SDL_StartTextInput();
  while (running) {
    render();

    constexpr int panelW = 740;
    constexpr int panelH = 270;
    const SDL_Rect panel = {(kW - panelW) / 2, (kH - panelH) / 2, panelW,
                            panelH};
    SDL_SetRenderDrawBlendMode(renderer_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer_, 8, 10, 22, 245);
    SDL_RenderFillRect(renderer_, &panel);
    SDL_SetRenderDrawColor(renderer_, 90, 130, 190, 255);
    SDL_RenderDrawRect(renderer_, &panel);
    renderCenteredText("Online play - " + game.displayName, panel.x + 18,
                       panel.y + 18, panel.w - 36, kColorTextPri, fontLg_);

    if (enteringAddress) {
      renderText("Enter the host address (hostname or IP; optional :port):",
                 panel.x + 34, panel.y + 78, kColorTextPri, fontMd_);
      SDL_Rect inputBox = {panel.x + 34, panel.y + 106, panel.w - 68, 38};
      SDL_SetRenderDrawColor(renderer_, 22, 28, 45, 255);
      SDL_RenderFillRect(renderer_, &inputBox);
      SDL_SetRenderDrawColor(renderer_, 100, 145, 210, 255);
      SDL_RenderDrawRect(renderer_, &inputBox);
      renderText(addressInput + "_", inputBox.x + 10, inputBox.y + 10,
                 kColorTextPri, fontMd_, inputBox.w - 20);
      if (!error.empty())
        renderText(error, panel.x + 34, panel.y + 154, {255, 150, 120, 255},
                   fontMd_, panel.w - 68);
      renderText("Enter: Join   Esc: Cancel   Default port: 55435",
                 panel.x + 34, panel.y + panel.h - 34, kColorTextDim, fontSm_);
    } else {
      const SDL_Color hostColor =
          joinSelected ? kColorTextDim : kColorTextPri;
      const SDL_Color joinColor =
          joinSelected ? kColorTextPri : kColorTextDim;
      renderText("Host this game", panel.x + 34, panel.y + 82, hostColor,
                 fontMd_);
      renderText("Join a host by address", panel.x + 34, panel.y + 116,
                 joinColor, fontMd_);
      renderText("The other player needs the same game, core, BIOS, and core "
                 "settings.",
                 panel.x + 34, panel.y + 165, kColorTextDim, fontSm_,
                 panel.w - 68);
      renderText("Internet hosting may require a reachable port (default "
                 "55435).",
                 panel.x + 34, panel.y + 185, kColorTextDim, fontSm_,
                 panel.w - 68);
      renderText("Check RetroArch's public-lobby and password settings before "
                 "hosting.",
                 panel.x + 34, panel.y + 205, kColorTextDim, fontSm_,
                 panel.w - 68);
      renderText("Up/Down + A: Select   H: Host   J: Join   Esc: Cancel",
                 panel.x + 34, panel.y + panel.h - 34, kColorTextDim,
                 fontSm_);
    }
    SDL_RenderPresent(renderer_);

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      if (event.type == SDL_QUIT) {
        SDL_PushEvent(&event);
        running = false;
      } else if (event.type == SDL_TEXTINPUT && enteringAddress) {
        for (const unsigned char ch : std::string(event.text.text)) {
          if (addressInput.size() >= 253)
            break;
          if (std::isalnum(ch) || ch == '.' || ch == ':' || ch == '-' ||
              ch == '[' || ch == ']' || ch == '%')
            addressInput.push_back(static_cast<char>(ch));
        }
        error.clear();
      } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
        const SDL_Keycode key = event.key.keysym.sym;
        if (key == SDLK_ESCAPE) {
          running = false;
        } else if (enteringAddress) {
          if (key == SDLK_BACKSPACE && !addressInput.empty()) {
            addressInput.pop_back();
            error.clear();
          } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
            RetroArchNetplaySession candidate;
            candidate.mode = RetroArchNetplayMode::Join;
            if (parseRetroArchNetplayAddress(addressInput,
                                             candidate.address,
                                             candidate.port)) {
              session = std::move(candidate);
              running = false;
            } else {
              error = "Enter a valid hostname or IP and port (1-65535).";
            }
          }
        } else if (key == SDLK_h) {
          session = RetroArchNetplaySession{};
          running = false;
        } else if (key == SDLK_j) {
          joinSelected = true;
          enteringAddress = true;
        } else if (key == SDLK_UP || key == SDLK_DOWN) {
          joinSelected = !joinSelected;
        } else if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
          if (joinSelected)
            enteringAddress = true;
          else {
            session = RetroArchNetplaySession{};
            running = false;
          }
        }
      } else if (event.type == SDL_CONTROLLERBUTTONDOWN) {
        if (event.cbutton.button == SDL_CONTROLLER_BUTTON_B) {
          running = false;
        } else if (enteringAddress &&
                   event.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
          RetroArchNetplaySession candidate;
          candidate.mode = RetroArchNetplayMode::Join;
          if (parseRetroArchNetplayAddress(addressInput, candidate.address,
                                           candidate.port)) {
            session = std::move(candidate);
            running = false;
          } else {
            error = "Enter a valid hostname or IP and port (1-65535).";
          }
        } else if (!enteringAddress &&
                   (event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP ||
                    event.cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN)) {
          joinSelected = !joinSelected;
        } else if (!enteringAddress &&
                   event.cbutton.button == SDL_CONTROLLER_BUTTON_A) {
          if (joinSelected)
            enteringAddress = true;
          else {
            session = RetroArchNetplaySession{};
            running = false;
          }
        }
      }
    }
    SDL_Delay(16);
  }
  SDL_StopTextInput();
  return session;
}

void GameShell::launchGame(const GameEntry &game, int playstationReadyFd) {
  if (RetroArchNetplaySessionScope::current() &&
      !supportsRetroArchNetplay(game.system)) {
    postShellMessage("This emulator does not support RetroArch netplay.");
    return;
  }
  if (game.system == SystemType::Android && androidLaunchPid_ > 0) {
    postShellMessage("Android is already starting.");
    return;
  }
  // Start the PyAutoGUI macro engine for any macros bound to this game
  // (no-op when none match).  Works with every console: input is injected
  // at the OS level and reaches whichever emulator window has focus.
  startMacroEngine(game);

  const std::string &path = game.romPath;
  // Defensive: if system is Unknown, try to detect from the file extension.
  SystemType sys = game.system;
  if (sys == SystemType::Unknown && !path.empty()) {
    std::string ext = fs::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
    sys = GameLibrary::systemFromExtension(ext);
    if (sys == SystemType::Unknown && ext == ".bin") {
      sys = probeBinConsole(path);
      if (sys == SystemType::Unknown) {
        std::cerr << "[BIN] Console probes failed; treating the image as a PC "
                     "CUE hypothesis.\n";
        sys = SystemType::PC;
      }
    }
  }
  // Toys-to-life titles (Skylanders portal, Disney Infinity base) get the
  // bridge app started and their selected figures staged; amiibo-capable
  // systems only pick up selections from an already-running app.
  ToysToLifeBridge::prepareForLaunch(sys, path);
  if (RetroAchievementsLauncher::supports(sys)) {
    RetroAchievementsLauncher(sys).launch(path);
    return;
  }
  switch (sys) {
  case SystemType::NES: {
    NESEmulation nes;
    if (nes.loadRom(path)) {
      std::vector<unsigned char> data;
      if (SaveManager::instance().get(path, data))
        nes.restoreSaveData(data);
      nes.runInteractive();
      SaveManager::instance().put(path, nes.dumpSaveData());
    }
    break;
  }
  case SystemType::SNES: {
    SNESEmulation snes;
    if (snes.loadRom(path)) {
      std::vector<unsigned char> data;
      if (SaveManager::instance().get(path, data))
        snes.restoreSaveData(data);
      snes.runInteractive();
      SaveManager::instance().put(path, snes.dumpSaveData());
    }
    break;
  }
  case SystemType::NDS: {
    NDSEmulation nds;
    try {
      if (nds.loadRom(path)) {
        std::vector<unsigned char> data;
        if (SaveManager::instance().get(path, data))
          nds.restoreSaveData(data);
        nds.runInteractive();
        SaveManager::instance().put(path, nds.dumpSaveData());
      }
    } catch (const std::exception &e) {
      std::cerr << "NDS error: " << e.what() << "\n";
    }
    break;
  }
  case SystemType::ThreeDS: {
    N3DSEmulation n3ds;
    try {
      if (n3ds.loadRom(path)) {
        std::vector<unsigned char> data;
        if (SaveManager::instance().get(path, data))
          n3ds.restoreSaveData(data);
        n3ds.runInteractive();
        SaveManager::instance().put(path, n3ds.dumpSaveData());
      }
    } catch (const std::exception &e) {
      std::cerr << "3DS error: " << e.what() << "\n";
    }
    break;
  }
  case SystemType::Atari2600: {
    Atari2600Emulation a;
    if (a.loadRom(path)) {
      std::vector<unsigned char> data;
      if (SaveManager::instance().get(path, data))
        a.restoreSaveData(data);
      a.runInteractive();
      SaveManager::instance().put(path, a.dumpSaveData());
    }
    break;
  }
  case SystemType::Atari5200: {
    Atari5200Emulation a;
    if (a.loadRom(path)) {
      std::vector<unsigned char> data;
      if (SaveManager::instance().get(path, data))
        a.restoreSaveData(data);
      a.runInteractive();
      SaveManager::instance().put(path, a.dumpSaveData());
    }
    break;
  }
  case SystemType::Atari800: {
    Atari800Emulation a;
    if (a.loadRom(path)) {
      std::vector<unsigned char> data;
      if (SaveManager::instance().get(path, data))
        a.restoreSaveData(data);
      a.runInteractive();
      SaveManager::instance().put(path, a.dumpSaveData());
    }
    break;
  }
  case SystemType::SegaGenesis: {
    SegaGenesisEmulation gen;
    if (gen.loadRom(path)) {
      std::vector<unsigned char> data;
      if (SaveManager::instance().get(path, data))
        gen.restoreSaveData(data);
      gen.runInteractive();
      SaveManager::instance().put(path, gen.dumpSaveData());
    }
    break;
  }
  case SystemType::N64: {
    N64Emulation n64;
    if (n64.loadRom(path)) {
      std::vector<unsigned char> data;
      if (SaveManager::instance().get(path, data))
        n64.restoreSaveData(data);
      if (n64.runInteractive())
        SaveManager::instance().put(path, n64.dumpSaveData());
    }
    break;
  }
  case SystemType::PS1: {
    PS1ConsoleLauncher().launch(path);
    break;
  }
  case SystemType::PS2: {
    PS2Emulation ps2;
    try {
      if (ps2.loadRom(path)) {
        std::vector<unsigned char> data;
        if (SaveManager::instance().get(path, data))
          ps2.restoreSaveData(data);
        ps2.runInteractive();
        SaveManager::instance().put(path, ps2.dumpSaveData());
      }
    } catch (const std::exception &e) {
      std::cerr << "PS2 error: " << e.what() << "\n";
    }
    break;
  }
  case SystemType::PS3: {
    PS3Emulation ps3;
    try {
      if (ps3.loadRom(path)) {
        std::vector<unsigned char> data;
        if (SaveManager::instance().get(path, data))
          ps3.restoreSaveData(data);
        ps3.runInteractive();
        SaveManager::instance().put(path, ps3.dumpSaveData());
      }
    } catch (const std::exception &e) {
      std::cerr << "PS3 error: " << e.what() << "\n";
    }
    break;
  }
  case SystemType::GameCube: {
    try {
      GameCubeEmulation::launchIsolated(path);
    } catch (const std::exception &e) {
      std::cerr << "GameCube error: " << e.what() << "\n";
    }
    break;
  }
  case SystemType::Odyssey: {
    OdysseyEmulation ody;
    if (ody.loadRom(path)) {
      std::vector<unsigned char> data;
      if (SaveManager::instance().get(path, data))
        ody.restoreSaveData(data);
      ody.runInteractive();
      SaveManager::instance().put(path, ody.dumpSaveData());
    }
    break;
  }
  case SystemType::PC: {
    const std::string ext = [&]() {
      std::string e = fs::path(path).extension().string();
      std::transform(e.begin(), e.end(), e.begin(), ::tolower);
      return e;
    }();
    const char *configured = std::getenv(
        ext == ".exe" ? "OMNICON_PC_LAUNCHER" : "OMNICON_BIN_LAUNCHER");
    std::string launcher = configured && *configured
                               ? configured
                               : (ext == ".exe" ? "wine" : "xdg-open");
    std::string target = path;
    if (ext == ".bin") {
      fs::path cue = fs::path(path);
      cue.replace_extension(".cue");
      if (!fs::exists(cue)) {
        std::ofstream cueFile(cue);
        if (cueFile) {
          cueFile << "FILE \"" << fs::path(path).filename().string()
                  << "\" BINARY\n"
                  << "  TRACK 01 MODE1/2352\n"
                  << "    INDEX 01 00:00:00\n";
        }
      }
      if (!fs::exists(cue)) {
        std::cerr << "[PC] Could not create a CUE hypothesis for: " << path
                  << "\n";
        break;
      }
      target = cue.string();
    }
    if (!launchExternalChecked({launcher, target})) {
      if (ext != ".bin")
        break;
      std::cerr << "[PC] PC launcher did not start; trying the BIN with PS1 as "
                   "a fallback.\n";
      PS1ConsoleLauncher().launch(path);
    }
    break;
  }
  case SystemType::Dreamcast: {
    unsetenv("LIBGL_ALWAYS_SOFTWARE");
    unsetenv("MESA_LOADER_DRIVER_OVERRIDE");
    unsetenv("GALLIUM_DRIVER");
    unsetenv("VK_ICD_FILENAMES");

    const char *configured = std::getenv("OMNICON_DREAMCAST_LAUNCHER");
    const char *coreEnv = std::getenv("OMNICON_FLYCAST_CORE");
    const std::string launcher =
        configured && *configured ? configured : "retroarch";
    const std::string core = coreEnv && *coreEnv
                                 ? coreEnv
                                 : "third_party/libretro/flycast_libretro.so";
    if (!fs::exists(core)) {
      std::cerr << "[Dreamcast] Flycast core not found: " << core << "\n"
                << "             Set OMNICON_FLYCAST_CORE to an installed "
                   "flycast_libretro.so.\n";
      break;
    }
    const std::string corePath = fs::absolute(core).string();
    const std::string configPath =
        fs::absolute("retroarch_flycast.cfg").string();
    if (!fs::exists(configPath)) {
      std::cerr << "[Dreamcast] RetroArch configuration not found: "
                << configPath << "\n";
      break;
    }
    const std::string gpuConfigPath =
        fs::absolute("retroarch_gpu.cfg").string();
    if (!fs::exists(gpuConfigPath)) {
      std::cerr << "[Dreamcast] GPU override config not found: "
                << gpuConfigPath
                << " (RetroArch may fall back to software rendering).\n";
    }
    const std::string contentPath = fs::absolute(path).string();
    std::cerr << "[Dreamcast] Launching " << launcher << " with core "
              << corePath << " and content " << contentPath << "\n";
    std::string libraryPath = "/usr/lib/x86_64-linux-gnu:/lib/x86_64-linux-gnu";
    if (const char *existing = std::getenv("LD_LIBRARY_PATH");
        existing && *existing) {
      libraryPath += ":";
      libraryPath += existing;
    }
    std::vector<std::string> dcCommand = {"env"};
    const std::string systemWayland =
        "/usr/lib/x86_64-linux-gnu/libwayland-client.so.0";
    if (fs::exists(systemWayland))
      dcCommand.push_back("LD_PRELOAD=" + systemWayland);
    dcCommand.insert(dcCommand.end(), {"LD_LIBRARY_PATH=" + libraryPath,
                                       launcher, "--appendconfig", configPath});
    if (fs::exists(gpuConfigPath)) {
      dcCommand.push_back("--appendconfig");
      dcCommand.push_back(gpuConfigPath);
    }
    if (const auto *session = RetroArchNetplaySessionScope::current())
      appendRetroArchNetplayArguments(dcCommand, *session);
    dcCommand.insert(dcCommand.end(), {"-f", "-L", corePath, contentPath});
    if (!launchExternalChecked(dcCommand))
      std::cerr
          << "[Dreamcast] Failed to start " << launcher
          << ". Install RetroArch/Flycast or set OMNICON_DREAMCAST_LAUNCHER.\n";
    break;
  }
  case SystemType::SegaMasterSystem:
    SegaMasterSystemConsoleLauncher().launch(path);
    break;
  case SystemType::GameGear:
    GameGearConsoleLauncher().launch(path);
    break;
  case SystemType::SegaSaturn:
    SegaSaturnConsoleLauncher().launch(path);
    break;
  case SystemType::Wii:
    WiiConsoleLauncher().launch(path);
    break;
  case SystemType::WiiU:
    WiiUConsoleLauncher().launch(path);
    break;
  case SystemType::NintendoSwitch:
    NintendoSwitchConsoleLauncher().launch(path);
    break;
  case SystemType::NintendoSwitch2:
    NintendoSwitch2ConsoleLauncher().launch(path);
    break;
  case SystemType::PS4:
    PS4ConsoleLauncher().launch(path, playstationReadyFd);
    break;
  case SystemType::PS5:
    PS5ConsoleLauncher().launch(path, playstationReadyFd);
    break;
  case SystemType::PSP:
    PSPConsoleLauncher().launch(path);
    break;
  case SystemType::PSVita:
    PSVitaConsoleLauncher().launch(path);
    break;
  case SystemType::Xbox:
    XboxConsoleLauncher().launch(path);
    break;
  case SystemType::Xbox360:
    Xbox360ConsoleLauncher().launch(path);
    break;
  case SystemType::IOS:
    TouchHLEConsoleLauncher().launch(path);
    break;
  case SystemType::Android:
    if (AndroidConsoleLauncher().launch(path)) {
      androidLaunchPid_ = lastLaunchedGamePid();
      postShellMessage("Starting Android; this can take a few minutes.");
    }
    break;
  case SystemType::XboxOne:
  case SystemType::XboxSeriesX:
    XboxCloudConsoleLauncher().launch(path);
    break;
  // PC VR headsets run their Steam library entries through SteamVR.
  case SystemType::OculusRift:
  case SystemType::HTCVive:
  case SystemType::ValveIndex:
  case SystemType::Pico4:
    SteamVRConsoleLauncher().launch(path);
    break;
  case SystemType::Atari7800:
    Atari7800ConsoleLauncher().launch(path);
    break;
  case SystemType::AtariLynx:
    AtariLynxConsoleLauncher().launch(path);
    break;
  case SystemType::AtariJaguar:
    AtariJaguarConsoleLauncher().launch(path);
    break;
  case SystemType::PCEngine:
    PCEngineConsoleLauncher().launch(path);
    break;
  case SystemType::ColecoVision:
    ColecoVisionConsoleLauncher().launch(path);
    break;
  case SystemType::Intellivision:
    IntellivisionConsoleLauncher().launch(path);
    break;
  case SystemType::Steam:
    // game.romPath holds the numeric Steam AppID (validated all-digits at
    // scan time); the "+" tile uses kSteamStoreId to open the store.
    openSteamUrl((path == kSteamStoreId) ? "steam://store"
                                         : "steam://rungameid/" + path);
    break;
  case SystemType::SteamStore: {
    const bool numeric =
        !path.empty() && std::all_of(path.begin(), path.end(), [](char c) {
          return std::isdigit(static_cast<unsigned char>(c)) != 0;
        });
    if (!numeric)
      break;
    if (ownedSteamIds_.count(path)) {
      openSteamUrl("steam://rungameid/" + path);
    } else if (windowsSteamUnderWsl() || store::commandOnPath("steam")) {
      openSteamUrl("steam://store/" + path);
    } else {
      openBrowserPage("https://store.steampowered.com/app/" + path + "/",
                      "Steam game page");
    }
    postShellMessage(
        (ownedSteamIds_.count(path) ? "Launching: " : "Opening Steam store: ") +
        game.displayName);
    break;
  }
  case SystemType::EpicStore: {
    const auto owned = ownedEpicByNamespace_.find(store::epicNamespace(path));
    if (owned != ownedEpicByNamespace_.end()) {
      postShellMessage("Launching: " + game.displayName);
      EpicGamesConsoleLauncher().launch(owned->second);
    } else {
      openEpicStorePage(game);
    }
    break;
  }
  case SystemType::GOGStore:
  case SystemType::EAStore:
  case SystemType::UbisoftStore:
  case SystemType::ItchStore:
  case SystemType::BattleNetStore: {
    if (store::isItchOwned(game)) {
      if (!store::isItchGameUrl(game.storeUrl)) {
        postShellMessage("itch.io game page is missing; refresh the library.");
        break;
      }
      postShellMessage("Opening owned itch.io game: " + game.displayName);
      openBrowserPage(game.storeUrl, game.displayName + " itch.io page");
      break;
    }
    const ProviderStoreInfo *info = providerStoreInfo(sys);
    if (!info)
      break;
    postShellMessage(std::string("Opening ") + info->name +
                     " in your browser.");
    openBrowserPage(info->url, std::string(info->name) + " store");

    break;
  }
  case SystemType::Minecraft:
    MinecraftConsoleLauncher().launch(path);
    break;
  case SystemType::EpicGames:
    EpicGamesConsoleLauncher().launch(path);
    break;
  default:
    if (!launchExtraSystem(sys, path))
      std::cerr << "[GameShell] Unknown system for ROM: " << path << "\n";
    break;
  }

  // Built-in backends block until the game exits; their macros must not
  // keep injecting input into the shell afterwards.  External emulators
  // keep running, so their engine keeps running too (stop it from the
  // Macro Studio with S, or it exits when the shell closes).
  if (usesBuiltinEmulator(sys))
    stopMacroEngine();
}

// ─── Controller helpers
// ───────────────────────────────────────────────────────

std::string GameShell::joystickGUID() const {
  if (!ctrl_)
    return "";
  SDL_Joystick *joy = SDL_GameControllerGetJoystick(ctrl_);
  if (!joy)
    return "";
  char buf[64] = {};
  SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(joy), buf, sizeof(buf));
  return buf;
}

// ─── Rebind screen
// ──────────────────────────────────────────────────────────── Press F1 from
// the shell, or triggered automatically on first run. For each logical action
// the user presses the physical button/axis they want. Saves an SDL
// GameController mapping to saves/controller_sdlmap.txt and applies it
// immediately via SDL_GameControllerAddMapping().

void GameShell::runRebindScreen() {
  if (!renderer_)
    return;

  // Helper: full-screen status message
  auto showMsg = [&](const std::string &msg,
                     SDL_Color col = {200, 200, 255, 255}) {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 30, 255);
    SDL_RenderClear(renderer_);
    renderCenteredText(msg, 0, kH / 2 - 14, kW, col, fontLg_);
    SDL_RenderPresent(renderer_);
  };

  // ── Step 1: kill old bridge + restart with up-to-date xinput_server.py ───
  showMsg("Restarting controller bridge...");
  if (ctrl_) {
    SDL_GameControllerClose(ctrl_);
    ctrl_ = nullptr;
    ctrlName_.clear();
  }
  std::system("pkill -f '[u]input_client.py' 2>/dev/null; pkill -f "
              "'[x]input_server.py' 2>/dev/null");
  { // drain events while bridge dies
    Uint32 t = SDL_GetTicks() + 1500;
    SDL_Event ev;
    while (SDL_GetTicks() < t) {
      SDL_Delay(30);
      while (SDL_PollEvent(&ev)) {
      }
    }
  }
  if (std::filesystem::exists("controller_bridge/start_bridge.sh")) {
    std::system("modprobe uinput 2>/dev/null; bash "
                "controller_bridge/start_bridge.sh >/dev/null 2>&1 &");
  }
  showMsg("Waiting for controller...");
  {
    Uint32 deadline = SDL_GetTicks() + 5000;
    SDL_Event ev;
    while (SDL_GetTicks() < deadline && !ctrl_) {
      SDL_Delay(50);
      while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_CONTROLLERDEVICEADDED && !ctrl_) {
          ctrl_ = SDL_GameControllerOpen(ev.cdevice.which);
          if (ctrl_)
            ctrlName_ = SDL_GameControllerName(ctrl_);
        }
      }
    }
  }
  if (!ctrl_) {
    showMsg("No controller detected — press any key to cancel.",
            {240, 80, 80, 255});
    SDL_Event ev;
    while (SDL_WaitEvent(&ev))
      if (ev.type == SDL_KEYDOWN || ev.type == SDL_QUIT)
        break;
    return;
  }
  showMsg("Controller ready: " + ctrlName_);
  SDL_Delay(800);

  // ── Step 2: capture each action ──────────────────────────────────────────
  struct Action {
    const char *label;  // shown on screen
    const char *sdlKey; // SDL mapping token (a, b, leftx, lefty, …)
    bool isAxis;        // false = SDL_JOYBUTTONDOWN, true = SDL_JOYAXISMOTION
    int rawIdx = -1;
    bool invert = false;
  };
  std::vector<Action> actions = {
      // ── Face buttons ──────────────────────────────────────────────────
      {"A  (bottom face / confirm)", "a", false},
      {"B  (right face / cancel)", "b", false},
      {"X  (left face)", "x", false},
      {"Y  (top face)", "y", false},
      // ── Shoulder / trigger ────────────────────────────────────────────
      {"L  (left shoulder)", "leftshoulder", false},
      {"R  (right shoulder)", "rightshoulder", false},
      {"ZL (left trigger — press fully)", "lefttrigger", true},
      {"ZR (right trigger — press fully)", "righttrigger", true},
      // ── Menu ──────────────────────────────────────────────────────────
      {"Back / \xe2\x88\x92 (Minus)", "back", false},
      {"Start / + (Plus)", "start", false},
      // ── Stick clicks ──────────────────────────────────────────────────
      {"L3 (left stick click)", "leftstick", false},
      {"R3 (right stick click)", "rightstick", false},
      // ── Axes: ask for a specific direction to detect sign ─────────────
      {"Left Stick \xe2\x86\x92  RIGHT (then return to centre)", "leftx", true},
      {"Left Stick \xe2\x86\x93  DOWN  (then return to centre)", "lefty", true},
      {"Right Stick \xe2\x86\x92 RIGHT (then return to centre)", "rightx",
       true},
      {"Right Stick \xe2\x86\x93 DOWN  (then return to centre)", "righty",
       true},
  };

  SDL_JoystickID joyId = -1;
  SDL_Joystick *joy = ctrl_ ? SDL_GameControllerGetJoystick(ctrl_) : nullptr;
  if (joy)
    joyId = SDL_JoystickInstanceID(joy);

  // Snapshot axis centres for deflection detection
  std::array<Sint16, 32> axisCenter = {};
  if (joy) {
    int n = std::min(SDL_JoystickNumAxes(joy), 32);
    for (int i = 0; i < n; ++i)
      axisCenter[i] = SDL_JoystickGetAxis(joy, i);
  }

  int idx = 0;
  bool done = false;

  auto drawRebind = [&]() {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 30, 255);
    SDL_RenderClear(renderer_);

    // Title bar
    renderCenteredText(
        "Controller Setup   \xe2\x80\x94   F1 to re-open   \xe2\x80\x94   ESC "
        "to cancel   \xe2\x80\x94   Backspace = redo last",
        0, 6, kW, {140, 140, 200, 255}, fontMd_);

    // Left column: already-mapped
    int listY = 32;
    for (int i = 0; i < idx && i < (int)actions.size(); ++i) {
      std::string txt = std::string(actions[i].label) + "  \xe2\x86\x92  ";
      if (actions[i].isAxis)
        txt += "axis " + std::to_string(actions[i].rawIdx) +
               (actions[i].invert ? "~" : "");
      else
        txt += "btn " + std::to_string(actions[i].rawIdx);
      renderText(txt, 30, listY, {80, 200, 80, 255}, fontSm_, kW / 2 - 50);
      listY += 20;
    }

    // Right half: current prompt
    if (idx < (int)actions.size()) {
      int py = kH / 2 - 50;
      renderCenteredText(actions[idx].isAxis ? "Push:" : "Press:", kW / 2, py,
                         kW / 2, {160, 160, 200, 255}, fontMd_);
      renderCenteredText(actions[idx].label, kW / 2, py + 26, kW / 2,
                         {255, 220, 60, 255}, fontLg_);
      std::string progress =
          std::to_string(idx + 1) + " / " + std::to_string(actions.size());
      renderCenteredText(progress, kW / 2, py + 70, kW / 2,
                         {110, 110, 150, 255}, fontMd_);
    }

    SDL_RenderPresent(renderer_);
  };

  while (!done && idx < (int)actions.size()) {
    drawRebind();
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) {
        done = true;
        break;
      }
      if (ev.type == SDL_KEYDOWN) {
        if (ev.key.keysym.sym == SDLK_ESCAPE) {
          done = true;
          break;
        }
        if (ev.key.keysym.sym == SDLK_BACKSPACE && idx > 0) {
          --idx;
          break;
        }
      }

      auto &act = actions[idx];
      if (!act.isAxis && ev.type == SDL_JOYBUTTONDOWN &&
          ev.jbutton.which == joyId) {
        act.rawIdx = ev.jbutton.button;
        ++idx;
      } else if (act.isAxis && ev.type == SDL_JOYAXISMOTION &&
                 ev.jaxis.which == joyId) {
        int ai = std::min((int)ev.jaxis.axis, 31);
        // Use int arithmetic to avoid Sint16 overflow when a trigger
        // goes from its idle value (−32768) to fully pressed (+32767).
        int delta = (int)ev.jaxis.value - (int)axisCenter[ai];
        if (std::abs(delta) > 14000) {
          act.rawIdx = ev.jaxis.axis;
          act.invert = (ev.jaxis.value < 0);
          ++idx;

          // ── Wait for axis to return to centre ─────────────────
          // Drain events until the captured axis is back near idle,
          // so the deflection doesn't bleed into the next prompt.
          {
            Uint32 deadline = SDL_GetTicks() + 1500;
            SDL_SetRenderDrawColor(renderer_, 10, 10, 30, 255);
            SDL_RenderClear(renderer_);
            renderCenteredText("Release...", 0, kH / 2 - 14, kW,
                               {160, 160, 200, 255}, fontMd_);
            SDL_RenderPresent(renderer_);

            bool released = false;
            while (!released && SDL_GetTicks() < deadline) {
              SDL_Event re;
              while (SDL_PollEvent(&re)) {
                if (re.type == SDL_JOYAXISMOTION && re.jaxis.which == joyId &&
                    re.jaxis.axis == act.rawIdx) {
                  int cur = (int)re.jaxis.value - (int)axisCenter[ai];
                  if (std::abs(cur) < 6000)
                    released = true;
                }
              }
              SDL_Delay(16);
            }
            // Extra 150 ms gap before showing the next prompt
            SDL_Delay(150);
          }
        }
      }
    }
    SDL_Delay(16);
  }
  if (done)
    return;

  // ── Step 3: build SDL mapping string ─────────────────────────────────────
  std::string guid = joystickGUID();
  if (guid.empty()) {
    std::cerr << "[rebind] Failed to get joystick GUID\n";
    return;
  }
  std::string mapping = guid + ",OmniCon Controller,";
  for (const auto &act : actions) {
    if (act.rawIdx < 0)
      continue;
    mapping += std::string(act.sdlKey) + ":";
    if (act.isAxis) {
      mapping += "a" + std::to_string(act.rawIdx);
      if (act.invert)
        mapping += "~";
    } else {
      mapping += "b" + std::to_string(act.rawIdx);
    }
    mapping += ",";
  }
  // D-pad always comes from the HAT (ABS_HAT0X/Y set by uinput_client.py)
  mapping += "dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,platform:Linux,";

  // ── Step 4: apply ─────────────────────────────────────────────────────────
  const bool applied = SDL_GameControllerAddMapping(mapping.c_str()) >= 0;
  if (!applied)
    std::cerr << "[rebind] SDL_GameControllerAddMapping: " << SDL_GetError()
              << "\n";

  // Close + reopen so the running controller picks up the new mapping
  if (ctrl_) {
    SDL_GameControllerClose(ctrl_);
    ctrl_ = nullptr;
  }
  SDL_Delay(100);
  for (int i = 0; i < SDL_NumJoysticks(); ++i) {
    if (SDL_IsGameController(i)) {
      ctrl_ = SDL_GameControllerOpen(i);
      if (ctrl_) {
        ctrlName_ = SDL_GameControllerName(ctrl_);
        break;
      }
    }
  }

  // ── Step 5: persist ───────────────────────────────────────────────────────
  std::filesystem::create_directories("saves");
  {
    std::ofstream f("saves/controller_sdlmap.txt");
    f << mapping << "\n";
    f.close();
    if (!f)
      std::cerr << "[rebind] Could not save controller mapping.\n";
    else
      controllerMappingLoaded_ = applied;
  }

  showMsg("Saved!  Controller ready.", {80, 230, 80, 255});
  SDL_Delay(1500);
}

// ═══════════════════════════════════════════════════════════════════════════════
// Per-console controller remapping
// ═══════════════════════════════════════════════════════════════════════════════

namespace {

using BtnDef = std::pair<std::string, SDL_GameControllerButton>;
using BtnList = std::vector<BtnDef>;

// ── conf file helpers
// ─────────────────────────────────────────────────────────
static const std::string kConsoleBindFile = "saves/console_bindings.conf";

// Write (or update) one [Section] in the INI file.
void saveConsoleBind(const std::string &section, const BtnList &defs,
                     const std::vector<SDL_GameControllerButton> &vals) {
  // Read all existing sections
  std::map<std::string, std::vector<std::pair<std::string, std::string>>> all;
  std::vector<std::string> order; // preserve section order
  {
    std::ifstream f(kConsoleBindFile);
    std::string cur, line;
    while (std::getline(f, line)) {
      if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
        cur = line.substr(1, line.size() - 2);
        if (all.find(cur) == all.end())
          order.push_back(cur);
      } else if (!cur.empty() && line.find('=') != std::string::npos) {
        auto eq = line.find('=');
        all[cur].emplace_back(line.substr(0, eq), line.substr(eq + 1));
      }
    }
  }
  // Rebuild section
  if (all.find(section) == all.end())
    order.push_back(section);
  all[section].clear();
  for (size_t i = 0; i < defs.size() && i < vals.size(); ++i)
    all[section].emplace_back(defs[i].first, std::to_string((int)vals[i]));

  std::filesystem::create_directories("saves");
  std::ofstream f(kConsoleBindFile);
  for (const auto &sec : order) {
    f << "[" << sec << "]\n";
    for (const auto &kv : all[sec])
      f << kv.first << "=" << kv.second << "\n";
    f << "\n";
  }
}

// Load one [Section]; returns defaults if section absent or file missing.
std::vector<SDL_GameControllerButton>
loadConsoleBind(const std::string &section, const BtnList &defs) {
  std::vector<SDL_GameControllerButton> res;
  res.reserve(defs.size());
  for (auto &d : defs)
    res.push_back(d.second); // start with defaults

  std::ifstream f(kConsoleBindFile);
  if (!f)
    return res;

  std::string cur, line;
  while (std::getline(f, line)) {
    if (line.size() > 2 && line.front() == '[' && line.back() == ']')
      cur = line.substr(1, line.size() - 2);
    else if (cur == section) {
      auto eq = line.find('=');
      if (eq != std::string::npos) {
        std::string key = line.substr(0, eq);
        int val = 0;
        try {
          val = std::stoi(line.substr(eq + 1));
        } catch (...) {
        }
        for (size_t i = 0; i < defs.size(); ++i)
          if (defs[i].first == key) {
            res[i] = (SDL_GameControllerButton)val;
            break;
          }
      }
    }
  }
  return res;
}

// Apply a flat vector of buttons to a globalControllerBindings struct.
// All ControllerBindings structs contain only SDL_GameControllerButton fields
// so the reinterpret_cast is safe (standard-layout, no padding).
void applyFlat(void *target, bool *configured,
               const std::vector<SDL_GameControllerButton> &v) {
  auto *arr = reinterpret_cast<SDL_GameControllerButton *>(target);
  for (size_t i = 0; i < v.size(); ++i)
    arr[i] = v[i];
  if (configured)
    *configured = true;
}

} // anonymous namespace

// ── Console definitions table
// ───────────────────────────────────────────────── Each entry: { section-name,
// button-list-with-defaults, &globalBindings, &globalConfigured } Button list
// order MUST match the C++ struct field order.

struct ConsoleCtrlDef {
  const char *name;
  BtnList btns;
  void *globalBindPtr;
  bool *globalConfigured;
};

static std::vector<ConsoleCtrlDef> makeConsoleTable() {
  using B = SDL_GameControllerButton;
  constexpr B U = SDL_CONTROLLER_BUTTON_DPAD_UP;
  constexpr B D = SDL_CONTROLLER_BUTTON_DPAD_DOWN;
  constexpr B L = SDL_CONTROLLER_BUTTON_DPAD_LEFT;
  constexpr B R = SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
  constexpr B A = SDL_CONTROLLER_BUTTON_A;
  constexpr B Bb = SDL_CONTROLLER_BUTTON_B;
  constexpr B X = SDL_CONTROLLER_BUTTON_X;
  constexpr B Y = SDL_CONTROLLER_BUTTON_Y;
  constexpr B LS = SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
  constexpr B RS = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
  constexpr B BK = SDL_CONTROLLER_BUTTON_BACK;
  constexpr B ST = SDL_CONTROLLER_BUTTON_START;
  constexpr B L3 = SDL_CONTROLLER_BUTTON_LEFTSTICK;
  constexpr B R3 = SDL_CONTROLLER_BUTTON_RIGHTSTICK;

  return {
      // ── NES ────────────────────────────────────────────────────────────────
      {"NES",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"A", A},
               {"B", Bb},
               {"Select", BK},
               {"Start", ST}},
       &NESEmulation::globalControllerBindings,
       &NESEmulation::globalInputConfigured},

      // ── SNES ───────────────────────────────────────────────────────────────
      {"SNES",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"A", A},
               {"B", Bb},
               {"X", X},
               {"Y", Y},
               {"L", LS},
               {"R", RS},
               {"Select", BK},
               {"Start", ST}},
       &SNESEmulation::globalControllerBindings,
       &SNESEmulation::globalInputConfigured},

      // ── Game Boy (GB + GBC share the same global) ──────────────────────────
      {"GB",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"A", A},
               {"B", Bb},
               {"Select", BK},
               {"Start", ST}},
       &GameBoyEmulation::globalControllerBindings,
       &GameBoyEmulation::globalInputConfigured},

      // ── GBA — struct order: a,b,select,start,right,left,up,down,r,l ────────
      {"GBA",
       BtnList{{"A", A},
               {"B", Bb},
               {"Select", BK},
               {"Start", ST},
               {"\xe2\x86\x92 Right", R},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"R", RS},
               {"L", LS}},
       &GBAEmulation::globalControllerBindings,
       &GBAEmulation::globalInputConfigured},

      // ── NDS — struct order: up,down,left,right,a,b,x,y,start,select,l,r ───
      {"NDS",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"A", A},
               {"B", Bb},
               {"X", X},
               {"Y", Y},
               {"Start", ST},
               {"Select", BK},
               {"L", LS},
               {"R", RS}},
       &NDSEmulation::globalControllerBindings,
       &NDSEmulation::globalInputConfigured},

      // ── 3DS — same as NDS + ZL, ZR ────────────────────────────────────────
      {"3DS",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"A", A},
               {"B", Bb},
               {"X", X},
               {"Y", Y},
               {"Start", ST},
               {"Select", BK},
               {"L", LS},
               {"R", RS},
               {"ZL", L3},
               {"ZR", R3}},
       &N3DSEmulation::globalControllerBindings,
       &N3DSEmulation::globalInputConfigured},

      // ── N64 — up,down,left,right,a,b,c_up,c_down,c_left,c_right,l,r,z,start
      {"N64",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"A", A},
               {"B", Bb},
               {"C-Up", Y},
               {"C-Down", BK},
               {"C-Left", L3},
               {"C-Right", R3},
               {"L", LS},
               {"R", RS},
               {"Z", X},
               {"Start", ST}},
       &N64Emulation::globalControllerBindings,
       &N64Emulation::globalInputConfigured},

      // ── PS1 —
      // up,down,left,right,cross,circle,square,triangle,start,select,l1,r1
      {"PS1",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"Cross \xc3\x97", A},
               {"Circle \xe2\x97\x8b", Bb},
               {"Square \xe2\x96\xa1", X},
               {"Triangle \xe2\x96\xb3", Y},
               {"Start", ST},
               {"Select", BK},
               {"L1", LS},
               {"R1", RS}},
       &PS1Emulation::globalControllerBindings,
       &PS1Emulation::globalInputConfigured},

      // ── PS2 — same struct layout as PS1 ────────────────────────────────────
      {"PS2",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"Cross \xc3\x97", A},
               {"Circle \xe2\x97\x8b", Bb},
               {"Square \xe2\x96\xa1", X},
               {"Triangle \xe2\x96\xb3", Y},
               {"Start", ST},
               {"Select", BK},
               {"L1", LS},
               {"R1", RS}},
       &PS2Emulation::globalControllerBindings,
       &PS2Emulation::globalInputConfigured},

      // ── PS3 — same struct layout as PS1/PS2 ────────────────────────────────
      {"PS3",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"Cross \xc3\x97", A},
               {"Circle \xe2\x97\x8b", Bb},
               {"Square \xe2\x96\xa1", X},
               {"Triangle \xe2\x96\xb3", Y},
               {"Start", ST},
               {"Select", BK},
               {"L1", LS},
               {"R1", RS}},
       &PS3Emulation::globalControllerBindings,
       &PS3Emulation::globalInputConfigured},

      // ── GameCube — same struct layout (cross→A,circle→B,square→X,triangle→Y)
      {"GameCube",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"A", A},
               {"B", Bb},
               {"X", X},
               {"Y", Y},
               {"Start", ST},
               {"Select", BK},
               {"L", LS},
               {"R", RS}},
       &GameCubeEmulation::globalControllerBindings,
       &GameCubeEmulation::globalInputConfigured},

      // ── Sega Genesis — up,down,left,right,a,b,c,x,y,z,start,mode ──────────
      {"Genesis",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"A", X},
               {"B", A},
               {"C", Bb},
               {"X", Y},
               {"Y", LS},
               {"Z", RS},
               {"Start", ST},
               {"Mode", BK}},
       &SegaGenesisEmulation::globalControllerBindings,
       &SegaGenesisEmulation::globalInputConfigured},

      // ── Atari 2600 — up,down,left,right,fire,select,start,reset ───────────
      {"Atari2600",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"Fire", A},
               {"Select", BK},
               {"Start", ST},
               {"Reset", X}},
       &Atari2600Emulation::globalControllerBindings,
       &Atari2600Emulation::globalInputConfigured},

      // ── Atari 5200 — up,down,left,right,fire,secondary,select,start,reset ─
      {"Atari5200",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"Fire", A},
               {"Secondary", Bb},
               {"Select", BK},
               {"Start", ST},
               {"Reset", X}},
       &Atari5200Emulation::globalControllerBindings,
       &Atari5200Emulation::globalInputConfigured},

      // ── Atari 800 — up,down,left,right,fire,secondary,select,start,option ─
      {"Atari800",
       BtnList{{"\xe2\x86\x91 Up", U},
               {"\xe2\x86\x93 Down", D},
               {"\xe2\x86\x90 Left", L},
               {"\xe2\x86\x92 Right", R},
               {"Fire", A},
               {"Secondary", Bb},
               {"Select", BK},
               {"Start", ST},
               {"Option", LS}},
       &Atari800Emulation::globalControllerBindings,
       &Atari800Emulation::globalInputConfigured},

      // ── Odyssey (Pong-style) — p1Up,p1Down,p2Up,p2Down,serve ─────────────
      {"Odyssey",
       BtnList{{"P1 Up", U},
               {"P1 Down", D},
               {"P2 Up", LS},
               {"P2 Down", RS},
               {"Serve", A}},
       &OdysseyEmulation::globalControllerBindings,
       &OdysseyEmulation::globalInputConfigured},
  };
}

// ── Per-console rebind UI
// ─────────────────────────────────────────────────────

void GameShell::runConsoleRebindScreen(const std::string &sysName) {
  if (!renderer_ || !ctrl_)
    return;

  auto consoles = makeConsoleTable();

  // Filter: "all" runs every console; otherwise match by name
  // (case-insensitive)
  bool runAll = (sysName.empty() || sysName == "all");
  std::vector<const ConsoleCtrlDef *> todo;
  for (const auto &c : consoles) {
    if (runAll) {
      todo.push_back(&c);
      continue;
    }
    std::string a = sysName, b = c.name;
    for (auto &ch : a)
      ch = (char)std::tolower((unsigned char)ch);
    for (auto &ch : b)
      ch = (char)std::tolower((unsigned char)ch);
    if (a == b)
      todo.push_back(&c);
  }

  // Helper: draw the current state
  auto drawConsole = [&](const ConsoleCtrlDef &con, int idx,
                         const std::vector<SDL_GameControllerButton> &current) {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 30, 255);
    SDL_RenderClear(renderer_);

    // Title
    std::string title = std::string(con.name) + " Controller Setup" +
                        "   \xe2\x80\x94   ESC=cancel   Backspace=redo last";
    renderCenteredText(title, 0, 6, kW, {140, 140, 200, 255}, fontMd_);

    // Left column: completed
    int listY = 32;
    for (int i = 0; i < idx; ++i) {
      std::string line = con.btns[i].first + "  \xe2\x86\x92  " +
                         SDL_GameControllerGetStringForButton(current[i]);
      renderText(line, 30, listY, {80, 200, 80, 255}, fontSm_, kW / 2 - 50);
      listY += 20;
    }

    // Right half: current prompt
    if (idx < (int)con.btns.size()) {
      int py = kH / 2 - 50;
      renderCenteredText("Press:", kW / 2, py, kW / 2, {160, 160, 200, 255},
                         fontMd_);
      renderCenteredText(con.btns[idx].first, kW / 2, py + 26, kW / 2,
                         {255, 220, 60, 255}, fontLg_);
      renderCenteredText(
          std::to_string(idx + 1) + " / " + std::to_string(con.btns.size()),
          kW / 2, py + 70, kW / 2, {110, 110, 150, 255}, fontMd_);
    }

    SDL_RenderPresent(renderer_);
  };

  for (const auto *cp : todo) {
    const auto &con = *cp;

    // Load existing saved values as starting point
    auto current = loadConsoleBind(con.name, con.btns);

    int idx = 0;
    bool skip = false;

    while (!skip && idx < (int)con.btns.size()) {
      drawConsole(con, idx, current);

      SDL_Event ev;
      while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT) {
          skip = true;
          break;
        }
        if (ev.type == SDL_KEYDOWN) {
          if (ev.key.keysym.sym == SDLK_ESCAPE) {
            skip = true;
            break;
          }
          if (ev.key.keysym.sym == SDLK_BACKSPACE && idx > 0) {
            --idx;
            break;
          }
        }
        // Accept any SDL controller button (includes DPAD_*)
        if (ev.type == SDL_CONTROLLERBUTTONDOWN && ev.cbutton.which != -1) {
          current[idx] = (SDL_GameControllerButton)ev.cbutton.button;
          ++idx;
          break;
        }
      }
      SDL_Delay(16);
    }
    if (skip)
      break;

    // Save + apply
    saveConsoleBind(con.name, con.btns, current);
    applyFlat(con.globalBindPtr, con.globalConfigured, current);

    // Brief confirmation before the next console
    SDL_SetRenderDrawColor(renderer_, 10, 10, 30, 255);
    SDL_RenderClear(renderer_);
    renderCenteredText(std::string(con.name) + " saved!", 0, kH / 2 - 14, kW,
                       {80, 230, 80, 255}, fontLg_);
    SDL_RenderPresent(renderer_);
    SDL_Delay(700);
  }
}

// ── remapConsole (public, stand-alone wrapper)
// ────────────────────────────────

void GameShell::remapConsole(const std::string &sysName) {
  if (!init()) {
    std::cerr << "[remapConsole] SDL init failed\n";
    return;
  }

  // Connect controller (bridge already running from startup)
  for (int i = 0; i < SDL_NumJoysticks() && !ctrl_; ++i) {
    if (SDL_IsGameController(i)) {
      ctrl_ = SDL_GameControllerOpen(i);
      if (ctrl_)
        ctrlName_ = SDL_GameControllerName(ctrl_);
    }
  }
  if (!ctrl_) {
    // Wait up to 4 s
    Uint32 dl = SDL_GetTicks() + 4000;
    SDL_Event ev;
    while (SDL_GetTicks() < dl && !ctrl_) {
      SDL_Delay(50);
      while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_CONTROLLERDEVICEADDED && !ctrl_) {
          ctrl_ = SDL_GameControllerOpen(ev.cdevice.which);
          if (ctrl_)
            ctrlName_ = SDL_GameControllerName(ctrl_);
        }
      }
    }
  }
  if (!ctrl_) {
    std::cerr << "[remapConsole] No controller found\n";
    cleanup();
    return;
  }
  runConsoleRebindScreen(sysName);
  cleanup();
}

// ── remapRetroArchPlayer (RetroArch player-N bindings →
// retroarch_controller.cfg)

void GameShell::remapRetroArchPlayer(int player) {
  if (!init()) {
    std::cerr << "[remapRetroArchPlayer] SDL init failed\n";
    return;
  }

  // Helper: full-screen status message
  auto showMsg = [&](const std::string &msg,
                     SDL_Color col = {200, 200, 255, 255}) {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 30, 255);
    SDL_RenderClear(renderer_);
    renderCenteredText(msg, 0, kH / 2 - 14, kW, col, fontLg_);
    SDL_RenderPresent(renderer_);
  };

  // ── Step 1: restart the bridge so it runs the latest xinput_server.py ────
  showMsg("Restarting controller bridge...");
  std::system("pkill -f '[u]input_client.py' 2>/dev/null; pkill -f "
              "'[x]input_server.py' 2>/dev/null");
  { // drain events while bridge dies
    Uint32 t = SDL_GetTicks() + 1500;
    SDL_Event ev;
    while (SDL_GetTicks() < t) {
      SDL_Delay(30);
      while (SDL_PollEvent(&ev)) {
      }
    }
  }
  if (std::filesystem::exists("controller_bridge/start_bridge.sh")) {
    std::system("modprobe uinput 2>/dev/null; bash "
                "controller_bridge/start_bridge.sh >/dev/null 2>&1 &");
  }

  // ── Step 2: open every pad; the user picks one by pressing a button ──────
  // The bridge creates one virtual pad per physical controller, but only
  // after that controller's first input, and SDL enumeration order is not
  // guaranteed to match player order — so let the user identify the pad.
  struct OpenPad {
    SDL_GameController *ctrl;
    SDL_JoystickID joyId;
  };
  std::vector<OpenPad> openPads;
  auto refreshPads = [&]() {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
      if (!SDL_IsGameController(i))
        continue;
      SDL_GameController *c = SDL_GameControllerOpen(i);
      if (!c)
        continue;
      SDL_JoystickID id =
          SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
      bool dup = false;
      for (auto &p : openPads)
        if (p.joyId == id) {
          dup = true;
          break;
        }
      if (dup) {
        SDL_GameControllerClose(c);
        continue;
      }
      openPads.push_back({c, id});
    }
  };

  bool cancelled = false;
  int selected = -1;
  while (selected < 0 && !cancelled) {
    refreshPads();
    showMsg("Press any button on the controller for player " +
            std::to_string(player) + "   (ESC to cancel)");
    Uint32 deadline = SDL_GetTicks() + 250;
    SDL_Event ev;
    while (SDL_GetTicks() < deadline && selected < 0 && !cancelled) {
      SDL_Delay(20);
      while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT)
          cancelled = true;
        else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE)
          cancelled = true;
        else if (ev.type == SDL_JOYBUTTONDOWN) {
          for (size_t i = 0; i < openPads.size(); ++i)
            if (openPads[i].joyId == ev.jbutton.which)
              selected = (int)i;
        }
      }
    }
  }
  if (cancelled || selected < 0) {
    for (auto &p : openPads)
      SDL_GameControllerClose(p.ctrl);
    cleanup();
    return;
  }
  ctrl_ = openPads[selected].ctrl;
  ctrlName_ = SDL_GameControllerName(ctrl_);
  for (size_t i = 0; i < openPads.size(); ++i)
    if ((int)i != selected)
      SDL_GameControllerClose(openPads[i].ctrl);
  showMsg("Controller ready: " + ctrlName_);
  SDL_Delay(800);

  // ── Step 3: capture each input ───────────────────────────────────────────
  struct Action {
    const char *label; // shown on screen
    const char *raKey; // RetroArch key suffix ("b_btn", "l2_axis", "l_x")
    bool isAxis;       // false = SDL_JOYBUTTONDOWN, true = SDL_JOYAXISMOTION
    bool isStick;      // true → writes <raKey>_plus_axis / <raKey>_minus_axis
    int rawIdx = -1;
    bool positive = true; // axis deflection direction
  };
  std::vector<Action> actions = {
      // ── Face buttons ──────────────────────────────────────────────────
      {"B  (bottom face / confirm)", "b_btn", false, false},
      {"A  (right face / cancel)", "a_btn", false, false},
      {"X  (left face)", "x_btn", false, false},
      {"Y  (top face)", "y_btn", false, false},
      // ── Shoulder ──────────────────────────────────────────────────────
      {"L  (left shoulder)", "l_btn", false, false},
      {"R  (right shoulder)", "r_btn", false, false},
      // ── Menu ──────────────────────────────────────────────────────────
      {"Select / Back", "select_btn", false, false},
      {"Start", "start_btn", false, false},
      // ── Stick clicks ──────────────────────────────────────────────────
      {"L3 (left stick click)", "l3_btn", false, false},
      {"R3 (right stick click)", "r3_btn", false, false},
      // ── Triggers ──────────────────────────────────────────────────────
      {"L2 (left trigger \xe2\x80\x94 press fully)", "l2_axis", true, false},
      {"R2 (right trigger \xe2\x80\x94 press fully)", "r2_axis", true, false},
      // ── Stick axes: ask for a specific direction to detect sign ───────
      {"Left Stick \xe2\x86\x92  RIGHT (then return to centre)", "l_x", true,
       true},
      {"Left Stick \xe2\x86\x93  DOWN  (then return to centre)", "l_y", true,
       true},
      {"Right Stick \xe2\x86\x92 RIGHT (then return to centre)", "r_x", true,
       true},
      {"Right Stick \xe2\x86\x93 DOWN  (then return to centre)", "r_y", true,
       true},
  };

  SDL_JoystickID joyId = -1;
  SDL_Joystick *joy = SDL_GameControllerGetJoystick(ctrl_);
  if (joy)
    joyId = SDL_JoystickInstanceID(joy);

  // Snapshot axis centres for deflection detection
  std::array<Sint16, 32> axisCenter = {};
  if (joy) {
    int n = std::min(SDL_JoystickNumAxes(joy), 32);
    for (int i = 0; i < n; ++i)
      axisCenter[i] = SDL_JoystickGetAxis(joy, i);
  }

  int idx = 0;
  bool done = false;

  const std::string title = "RetroArch Player " + std::to_string(player) +
                            " Setup   \xe2\x80\x94   ESC to cancel   "
                            "\xe2\x80\x94   Backspace = redo last";

  auto drawRebind = [&]() {
    SDL_SetRenderDrawColor(renderer_, 10, 10, 30, 255);
    SDL_RenderClear(renderer_);

    renderCenteredText(title, 0, 6, kW, {140, 140, 200, 255}, fontMd_);

    // Left column: already-mapped
    int listY = 32;
    for (int i = 0; i < idx && i < (int)actions.size(); ++i) {
      std::string txt = std::string(actions[i].label) + "  \xe2\x86\x92  ";
      if (actions[i].isAxis)
        txt += std::string("axis ") + (actions[i].positive ? "+" : "-") +
               std::to_string(actions[i].rawIdx);
      else
        txt += "btn " + std::to_string(actions[i].rawIdx);
      renderText(txt, 30, listY, {80, 200, 80, 255}, fontSm_, kW / 2 - 50);
      listY += 20;
    }

    // Right half: current prompt
    if (idx < (int)actions.size()) {
      int py = kH / 2 - 50;
      renderCenteredText(actions[idx].isAxis ? "Push:" : "Press:", kW / 2, py,
                         kW / 2, {160, 160, 200, 255}, fontMd_);
      renderCenteredText(actions[idx].label, kW / 2, py + 26, kW / 2,
                         {255, 220, 60, 255}, fontLg_);
      std::string progress =
          std::to_string(idx + 1) + " / " + std::to_string(actions.size());
      renderCenteredText(progress, kW / 2, py + 70, kW / 2,
                         {110, 110, 150, 255}, fontMd_);
    }

    SDL_RenderPresent(renderer_);
  };

  while (!done && idx < (int)actions.size()) {
    drawRebind();
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
      if (ev.type == SDL_QUIT) {
        done = true;
        break;
      }
      if (ev.type == SDL_KEYDOWN) {
        if (ev.key.keysym.sym == SDLK_ESCAPE) {
          done = true;
          break;
        }
        if (ev.key.keysym.sym == SDLK_BACKSPACE && idx > 0) {
          --idx;
          break;
        }
      }

      auto &act = actions[idx];
      if (!act.isAxis && ev.type == SDL_JOYBUTTONDOWN &&
          ev.jbutton.which == joyId) {
        act.rawIdx = ev.jbutton.button;
        ++idx;
      } else if (act.isAxis && ev.type == SDL_JOYAXISMOTION &&
                 ev.jaxis.which == joyId) {
        int ai = std::min((int)ev.jaxis.axis, 31);
        // Use int arithmetic to avoid Sint16 overflow when a trigger
        // goes from its idle value (−32768) to fully pressed (+32767).
        int delta = (int)ev.jaxis.value - (int)axisCenter[ai];
        if (std::abs(delta) > 14000) {
          act.rawIdx = ev.jaxis.axis;
          act.positive = (ev.jaxis.value > axisCenter[ai]);
          ++idx;

          // ── Wait for axis to return to centre ─────────────────
          // Drain events until the captured axis is back near idle,
          // so the deflection doesn't bleed into the next prompt.
          {
            Uint32 deadline = SDL_GetTicks() + 1500;
            SDL_SetRenderDrawColor(renderer_, 10, 10, 30, 255);
            SDL_RenderClear(renderer_);
            renderCenteredText("Release...", 0, kH / 2 - 14, kW,
                               {160, 160, 200, 255}, fontMd_);
            SDL_RenderPresent(renderer_);

            bool released = false;
            while (!released && SDL_GetTicks() < deadline) {
              SDL_Event re;
              while (SDL_PollEvent(&re)) {
                if (re.type == SDL_JOYAXISMOTION && re.jaxis.which == joyId &&
                    re.jaxis.axis == act.rawIdx) {
                  int cur = (int)re.jaxis.value - (int)axisCenter[ai];
                  if (std::abs(cur) < 6000)
                    released = true;
                }
              }
              SDL_Delay(16);
            }
            // Extra 150 ms gap before showing the next prompt
            SDL_Delay(150);
          }
        }
      }
    }
    SDL_Delay(16);
  }
  if (done) {
    cleanup();
    return;
  }

  // ── Step 4: build RetroArch key/value pairs ──────────────────────────────
  const std::string pfx = "input_player" + std::to_string(player) + "_";
  std::vector<std::pair<std::string, std::string>> kv;
  kv.emplace_back(pfx + "joypad_index",
                  "\"" + std::to_string(player - 1) + "\"");
  // Buttons (same layout as the player 1 block)
  for (const auto &act : actions) {
    if (act.isAxis || act.rawIdx < 0)
      continue;
    kv.emplace_back(pfx + act.raKey, "\"" + std::to_string(act.rawIdx) + "\"");
  }
  // D-pad always comes from the HAT (ABS_HAT0X/Y set by uinput_client.py)
  kv.emplace_back(pfx + "up_btn", "\"h0up\"");
  kv.emplace_back(pfx + "down_btn", "\"h0down\"");
  kv.emplace_back(pfx + "left_btn", "\"h0left\"");
  kv.emplace_back(pfx + "right_btn", "\"h0right\"");
  // Axes
  for (const auto &act : actions) {
    if (!act.isAxis || act.rawIdx < 0)
      continue;
    const std::string ai = std::to_string(act.rawIdx);
    if (act.isStick) {
      kv.emplace_back(pfx + act.raKey + "_plus_axis",
                      "\"" + std::string(act.positive ? "+" : "-") + ai + "\"");
      kv.emplace_back(pfx + act.raKey + "_minus_axis",
                      "\"" + std::string(act.positive ? "-" : "+") + ai + "\"");
    } else {
      kv.emplace_back(pfx + act.raKey,
                      "\"" + std::string(act.positive ? "+" : "-") + ai + "\"");
    }
  }

  // ── Step 5: merge into retroarch_controller.cfg ──────────────────────────
  const fs::path cfgPath = "retroarch_controller.cfg";
  std::vector<std::string> kept;
  {
    std::ifstream f(cfgPath);
    std::string line;
    while (std::getline(f, line))
      if (line.rfind(pfx, 0) != 0) // drop stale player-N keys
        kept.push_back(line);
  }
  while (!kept.empty() && kept.back().empty())
    kept.pop_back();
  {
    std::ofstream f(cfgPath, std::ios::trunc);
    for (const auto &l : kept)
      f << l << "\n";
    if (!kept.empty())
      f << "\n";
    for (const auto &[k, v] : kv)
      f << k << " = " << v << "\n";
  }

  showMsg("Saved player " + std::to_string(player) +
              " bindings to retroarch_controller.cfg",
          {80, 230, 80, 255});
  SDL_Delay(1500);
  cleanup();
}

// ── loadConsoleBindings (static, called at startup)
// ───────────────────────────

void GameShell::loadConsoleBindings() {
  if (!std::filesystem::exists(kConsoleBindFile))
    return;

  auto consoles = makeConsoleTable();
  for (const auto &con : consoles) {
    auto vals = loadConsoleBind(con.name, con.btns);
    // Only apply if the section exists in the file (loadConsoleBind returns
    // defaults if the section is absent; skip those to avoid clobbering the
    // emulator's own defaults with stale data).
    bool hasSection = false;
    {
      std::ifstream f(kConsoleBindFile);
      std::string line;
      while (std::getline(f, line))
        if (line == std::string("[") + con.name + "]") {
          hasSection = true;
          break;
        }
    }
    if (hasSection)
      applyFlat(con.globalBindPtr, con.globalConfigured, vals);
  }
}
