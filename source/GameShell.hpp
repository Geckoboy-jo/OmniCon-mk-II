#pragma once

#include "BrowserHandoff.hpp"
#include "GameCollections.hpp"
#include "GameLibrary.hpp"
#include "GameProgress.hpp"
#include "GameSourceGroups.hpp"
#include "LibraryReadiness.hpp"
#include "OracleDB.hpp"
#include "RetroAchievements.hpp"
#include "RetroArchNetplay.hpp"
#include "ShellMessage.hpp"
#include "StoreCatalog.hpp"
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

#include <atomic>
#include <condition_variable>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <sys/types.h>
#include <thread>
#include <vector>

class GameShell {
public:
  GameShell() = default;
  ~GameShell();

  bool init(bool startHidden = false);
  void cleanup();
  static int runReturnScreen(int controlFd, int readyFd);
  void run(GameLibrary &library, const std::string &coversDir,
           bool autoLoadSteam = false, bool offerFirstRunSetup = false,
           bool automaticDependencySetup = false);
  void setDBConfig(const OracleDBConfig &cfg) { dbCfg_ = cfg; }
  static bool setFavoritesOnly(bool enabled, std::string &error);
  static bool loadFavoritesOnly(bool &enabled, std::string &error);

  // Initialise SDL, run the interactive controller-rebind screen, then clean
  // up.  Safe to call stand-alone (e.g. from the REPL "remap" command).
  void remap() {
    if (init()) {
      runRebindScreen();
      cleanup();
    }
  }

  // Per-console button mapping for built-in SDL emulator backends.
  // External emulator systems use the input configuration of their launcher.
  // Pass "all" to step through every built-in console mapping.
  void remapConsole(const std::string &sysName = "all");

  // Open the "Create Macro" studio stand-alone (e.g. from the REPL "macro"
  // command).  Initialises SDL, runs the studio, then cleans up.
  void macroStudio() {
    if (init()) {
      runMacroStudio();
      cleanup();
    }
  }

  // Interactive capture of one player's raw controller bindings for RetroArch.
  // Merges input_player<N>_* keys into retroarch_controller.cfg (passed to
  // RetroArch via --appendconfig by RetroArchConsoleLauncher).
  void remapRetroArchPlayer(int player);

  // Load saves/console_bindings.conf and apply to every
  // globalControllerBindings. Called once at program startup (no SDL required).
  static void loadConsoleBindings();

  // Public so free functions in the .cpp can access them
  static const SystemType kSystems[125];
  static const char *const kSysAbbrev[125];
  static constexpr int kNumSystems = 125;

private:
  // SDL resources
  SDL_Window *window_ = nullptr;
  SDL_Renderer *renderer_ = nullptr;
  TTF_Font *fontLg_ = nullptr; // 26px — info bar title
  TTF_Font *fontMd_ = nullptr; // 14px — filter buttons & badges
  TTF_Font *fontSm_ = nullptr; // 12px — game names

  std::map<std::string, SDL_Texture *> coverCache_;

  // ── Layout constants ──────────────────────────────────────────────────────
  static constexpr int kW = 1280;
  static constexpr int kH = 720;
  static constexpr int kHeaderH = 50; // single-row family filter bar
  static constexpr int kInfoH = 46;   // bottom info bar height
  static constexpr int kGridH = kH - kHeaderH - kInfoH; // 620
  static constexpr int kCols = 7;
  static constexpr int kSlotW = 170;
  static constexpr int kCoverW = 130;
  static constexpr int kCoverH = 170;
  // padTop(9)+cover(170)+gap(5)+name(16)+gap(3)+badge(13)+padBot(9) = 225
  static constexpr int kSlotH = 225;
  static constexpr int kCoverPadTop = 9;
  static constexpr int kStarSize = 24; // clickable favorite star on covers
  static constexpr int kGridLeft = (kW - kCols * kSlotW) / 2; // 45

  // ── State ─────────────────────────────────────────────────────────────────
  GameLibrary *library_ = nullptr;
  GameProgressStore progress_;
  GameCollections collections_;
  std::string coversDir_;
  OracleDBConfig dbCfg_;
  bool favoritesOnly_ = false;
  bool setupOpen_ = false;
  bool setupFirstRun_ = false;
  bool setupActivity_ = false;
  int setupRow_ = 0;
  int setupDetailScroll_ = 0;
  int setupStickDirection_ = 0;
  std::vector<ReadinessCheck> readinessChecks_;
  std::vector<ShellNotification> setupHistory_;
  std::atomic<bool> readinessCancel_{false};
  std::future<std::vector<ReadinessCheck>> readinessJob_;
  std::atomic<size_t> readinessProgress_{0};
  size_t readinessTotal_ = kLocalReadinessChecks;
  Uint32 readinessCompletedAt_ = 0;
  bool automaticDependencySetup_ = false;
  bool dependencyInstallAttempted_ = false;
  pid_t dependencyInstallPid_ = -1;
  std::string dependencyInstallLog_;
  std::streamoff dependencyLogOffset_ = 0;
  std::string dependencyPendingLine_;
  std::string dependencyInstallStatus_;
  bool dependencyLogError_ = false;
  void installDependencies();
  void pollDependencyInstall();
  std::string setupStatus_;
  SDL_Texture *setupDetailTexture_ = nullptr;
  std::string setupDetailText_;
  int setupDetailWidth_ = 0;
  int setupDetailHeight_ = 0;
  std::optional<SystemType> setupSource_;
  bool setupSourceFocusPending_ = false;
  void openSetup(bool firstRun = false,
                 std::optional<SystemType> source = std::nullopt);
  void openLauncherSetup(SystemType system);
  void focusSetupSource();
  void closeSetup();
  void refreshReadiness();
  void pollReadiness();
  void updateProviderReadiness();
  void refreshSetupHistory();
  void renderSetup();
  void handleSetupEvent(const SDL_Event &event);
  void activateSetupRow();
  void copySetupDetails();
  void copySetupCommand();
  void openSetupDocumentation();
  std::optional<ReadinessAction> selectedSetupAction() const;
  std::string setupActionLabel() const;
  bool setupActionAvailable() const;
  std::string setupDetails() const;
  SDL_Rect setupButtonRect() const;
  enum class BrowserPurpose { Page, EpicSignIn, ItchSignIn };
  struct BrowserRequest {
    pid_t pid = -1;
    std::string label;
    BrowserPurpose purpose = BrowserPurpose::Page;
  };
  std::vector<BrowserRequest> browserRequests_;
  std::string browserStatus_;
  bool refreshAfterBrowser_ = false;
  bool openBrowserPage(const std::string &url,
                       const std::string &label = "Web page",
                       BrowserPurpose purpose = BrowserPurpose::Page);
  void pollBrowserPages();
  void postBrowserStatus(const std::string &message, BrowserPurpose purpose);

  // -1 = All, [0, kNumSystems) = systems, then Downloaded and Collections.
  int currentFilter_ = -1;
  std::string activeCollection_;
  std::vector<const GameEntry *> filteredGames_; // games on the current page
  // Every match for the current filter/search; only one page is loaded.
  std::vector<GameEntry *> allFilteredGames_;
  std::vector<GameSourceGroup> sourceGroups_;
  std::map<const GameEntry *, size_t> sourceGroupIndices_;
  void groupFilteredSources();
  const GameSourceGroup *sourceGroupFor(const GameEntry &game) const;
  enum class SourceChoice { Selected, Cancelled, Quit, Collections };
  SourceChoice
  chooseLaunchSource(GameEntry &game,
                     const std::function<void()> &refreshControllers);
  void handleControllerDeviceEvent(const SDL_Event &event);
  static constexpr int kPageSize = 100;
  int page_ = 0;

  int selectedIdx_ = 0;
  int hoverIdx_ = -1;      // game slot under mouse
  bool hoverStar_ = false; // mouse is over hoverIdx_'s favorite star
  int scrollRow_ = 0;

  // Controller
  SDL_GameController *ctrl_ = nullptr;
  std::string ctrlName_; // name of connected controller, or empty
  bool controllerMappingLoaded_ = false;

  // Controller navigation auto-repeat (D-pad held)
  int ctrlRepeatBtn_ = -1;    // SDL_CONTROLLER_BUTTON_* direction held, or -1
  Uint32 ctrlRepeatNext_ = 0; // SDL tick when the next repeat fires

  // Left analogue stick navigation (per-frame polling)
  int ctrlStickDir_ =
      -1; // current stick direction (SDL_CONTROLLER_BUTTON_DPAD_*) or -1
  Uint32 ctrlStickNext_ = 0; // SDL tick when stick repeat fires

  // Double-click tracking
  int lastClickIdx_ = -1;
  Uint32 lastClickMs_ = 0;

  // Search
  bool searchActive_ = false;
  std::string searchQuery_;
  bool collectionsOpen_ = false;
  bool collectionNaming_ = false;
  bool collectionHasGame_ = false;
  GameEntry collectionGame_;
  std::string collectionNameInput_;
  std::string collectionMessage_;
  int collectionRow_ = 0;
  int collectionScroll_ = 0;
  int collectionDeleteConfirm_ = -1;

  // Hit rects for header buttons: [0]=All, [1..kNumSystemFamilies]=family,
  // [kNumSystemFamilies+1]=Downloaded, [kNumSystemFamilies+2]=Collections
  SDL_Rect filterBtnRects_[kNumSystems + 2];

  // Family dropdown: openFamily_ is -1 when closed, otherwise a SystemFamily
  // index. Items hold the index into kSystems[] that a click selects.
  int openFamily_ = -1;
  int hoverDropdown_ = -1;
  SDL_Rect dropdownPanel_ = {0, 0, 0, 0};
  std::vector<std::pair<SDL_Rect, int>> dropdownItems_;
  void layoutDropdown();
  void renderDropdown();
  int dropdownItemAtMouse(int mx, int my) const;
  void openCollections();
  void renderCollections();
  void handleCollectionsEvent(const SDL_Event &event);
  void selectCollection();
  void toggleCollectionGame();
  void deleteCollection();
  void finishCollectionName();

  // ── Xbox Cloud Gaming sign-in (XONE / XSX filters) ───────────────────────
  // scripts/xcloud_library.py login --machine runs in a child process; a worker
  // thread reads its status lines. The UI thread only polls this struct.
  struct XboxSignIn {
    enum class State { Idle, Waiting, Done, Failed };
    std::mutex mutex;
    State state = State::Idle;
    std::string code, url, message;
    pid_t pid = -1;
    std::thread worker;
  };
  XboxSignIn xboxSignIn_;
  GameEntry xboxAddEntry_;   // the "+" tile shown last in XONE / XSX
  GameEntry steamAddEntry_;  // the "+" tile shown last in Steam
  GameEntry minecraftEntry_; // launcher tile shown in the Minecraft tab
  GameEntry epicEntry_;      // launcher tile shown in the Epic Games tab
  GameEntry androidAddEntry_;
  pid_t androidLaunchPid_ = -1;
  bool xboxLoading_ = false; // library fetch in progress (UI thread)

  static bool xboxSignedIn();
  bool xboxCloudFilterActive() const;
  bool xboxPromptActive() const; // XONE/XSX selected, list empty, no search
  void xboxPromptAction();       // sign in, or refresh when already signed in
  bool xboxSignInWaiting();
  void startXboxSignIn();
  void cancelXboxSignIn();
  void pollXboxSignIn(); // reloads the library when sign-in finishes
  void reloadXboxLibrary();
  void renderXboxPanel();

  bool steamLoading_ = false;
  std::string steamAccountStatus_;
  bool steamRefreshFailed_ = false;
  struct SteamLoadResult {
    std::vector<GameEntry> games;
    std::string message;
    bool replace = true;
  };
  std::atomic<bool> steamCancel_{false};
  std::mutex steamPendingMutex_;
  SteamLoadResult steamPending_;
  bool steamPendingReady_ = false;
  bool steamInitialApplied_ = false;
  std::future<SteamLoadResult> steamLoad_;
  void loadSteamAccount();
  void applySteamResult(SteamLoadResult result, bool refreshOnly);
  void pollSteamAccount();
  std::atomic<bool> steamCoversCancel_{false};
  std::future<GameLibrary> steamCoversLoad_;
  void pollSteamCovers();

  std::atomic<bool> retroAchievementsCancel_{false};
  std::future<RetroAchievementResult> retroAchievementsLoad_;
  bool retroAchievementsRefresh_ = false;
  void refreshRetroAchievements();
  void pollRetroAchievements();

  // ── Epic library (Legendary) and Steam/Epic store catalogs ───────────────
  // Store catalogs live here rather than in the library so the All tab and
  // REPL never see ~160k store entries.
  std::vector<GameEntry> steamStore_;
  std::vector<GameEntry> epicStore_;
  std::vector<GameEntry> providerStoreLinks_;
  std::string steamStoreStatus_;
  std::string epicStoreStatus_;
  bool steamStoreRequested_ = false;
  bool epicStoreRequested_ = false;
  std::atomic<size_t> steamStoreProgress_{0};
  std::atomic<size_t> epicStoreProgress_{0};
  std::set<std::string> ownedSteamIds_;
  std::map<std::string, std::string> ownedEpicByNamespace_; // ns -> romPath
  enum class EpicState { NoLegendary, SignedOut, WaitingCode, Loading, Ready };
  EpicState epicState_ = EpicState::SignedOut;
  std::string epicStatus_;
  bool epicRefreshFailed_ = false;
  enum class ItchState { SignedOut, WaitingCode, Loading, Ready };
  ItchState itchState_ = ItchState::SignedOut;
  store::ItchAuthorization itchAuthorization_;
  GameEntry itchAccountEntry_;
  std::string itchStatus_;
  bool itchRefreshFailed_ = false;
  void itchAccountAction();
  void pasteItchCode();
  void loadItchOwnedAsync(const std::string &code = "");
  struct StoreResult {
    enum class Kind {
      SteamCatalog,
      EpicCatalog,
      EpicOwned,
      ItchOwned,
      Message
    } kind;
    std::vector<GameEntry> games;
    std::string message;
    std::string url;     // opened on the main thread when non-empty
    bool replace = true; // false: games is empty and only message applies
    bool signInRequired = false;
  };
  std::atomic<bool> storeCancel_{false};
  std::mutex storeMutex_;
  std::vector<StoreResult> storeResults_;
  std::vector<std::future<void>> storeJobs_;
  bool startStoreJob(std::function<void()> job);
  void publishStoreResult(StoreResult result);
  void pollStoreResults();
  void requestStoreCatalog(SystemType store);
  void loadEpicOwnedAsync(const std::string &authCode = "");
  void epicTileAction();
  void pasteEpicCode();
  void refreshOwnedSets();
  bool storeFilterActive() const;
  bool ownedInStore(const GameEntry &game) const;
  void openEpicStorePage(const GameEntry &game);

  // Downloads the shown page's missing remote covers on a worker thread.
  std::thread coverThread_;
  std::mutex coverMutex_;
  std::condition_variable coverCv_;
  std::vector<store::CoverJob> coverQueue_;
  std::vector<store::CoverJob> coverDone_;
  std::atomic<bool> coverStop_{false};
  void queueRemoteCovers(std::vector<store::CoverJob> jobs);
  void pollRemoteCovers();
  void stopCoverWorker();

  // ── Logic helpers ─────────────────────────────────────────────────────────
  void rebuildFilter();
  // Shows one page of allFilteredGames_ and resolves only its covers.
  void showPage(int page, int selected = 0);
  int pageCount() const;
  // Moves the selection, continuing onto the previous/next page at the edges.
  void moveSelection(int delta);
  // Returns -1 for the previous-page arrow, 1 for next, or 0.
  int pageButtonAtMouse(int mx, int my) const;
  void renderPageIndicator();
  void reloadAndroidLibrary();
  void ensureVisible();
  void computeFilterRects();
  // Returns index into filteredGames_ (-1 if not over a game slot)
  int gameAtMouse(int mx, int my) const;
  // Returns -3=Collections, -2=miss, -1=All, or a filter/family code.
  int filterBtnAtMouse(int mx, int my) const;

  // ── Rendering ─────────────────────────────────────────────────────────────
  void render();
  void renderHeader();
  void renderGrid();
  void renderInfoBar();
  void requestOnlinePlay(const GameEntry &game,
                         std::optional<RetroArchNetplaySession> &session);
  void renderDownloadStatus();
  // Toggle the favorite marker on the selected downloaded game. Favorited
  // downloads are never evicted to free cache space.
  void toggleSelectedFavorite();
  void toggleFavorite(const GameEntry &ge);
  // Screen rect of the favorite star for grid slot idx (cover top-right).
  SDL_Rect favoriteStarRect(int idx) const;
  bool starAtMouse(int idx, int mx, int my) const;
  bool isGameTile(const GameEntry &ge) const;
  SDL_Rect progressRect(int idx) const;
  bool progressAtMouse(int idx, int mx, int my) const;
  void cycleProgress(const GameEntry &ge);
  void cycleSelectedProgress();

  void renderText(const std::string &text, int x, int y, SDL_Color col,
                  TTF_Font *font, int maxW = 0);
  void renderCenteredText(const std::string &text, int x, int y, int w,
                          SDL_Color col, TTF_Font *font);
  void renderSearchBox();

  // ── Cover art ─────────────────────────────────────────────────────────────
  SDL_Texture *getCoverTexture(const GameEntry &game);
  SDL_Texture *loadTexture(const std::string &path);
  void clearCoverCache();

  // ── Launch ────────────────────────────────────────────────────────────────
  void launchGame(const GameEntry &game, int playstationReadyFd = -1);
  std::optional<RetroArchNetplaySession>
  runNetplayPrompt(const GameEntry &game);

  // ── Controller rebinding ──────────────────────────────────────────────────
  // Interactive "press each button" screen.  Builds an SDL GameController
  // mapping, applies it immediately, and saves to saves/controller_sdlmap.txt
  // so it is reloaded on every future startup.
  void runRebindScreen();

  // Per-console binding UI (called by the public remapConsole()).
  void runConsoleRebindScreen(const std::string &sysName);

  // Returns the GUID string of the currently-open joystick, or "".
  std::string joystickGUID() const;

  // ── Macro studio ──────────────────────────────────────────────────────────
  // Modal "Create Macro" screen (F2 / Ctrl+M in the shell).  Pauses a
  // running external game (SIGSTOP to its process group) while open and
  // resumes it (SIGCONT) on close.  The studio renders only inside the
  // shell window, so game colours are never altered; the colour-matcher
  // tool captures pixels with no overlay at all.
  void runMacroStudio();

  // Global F2 hotkey: a background thread listens for F2 system-wide via
  // XInput2 raw key events, so the studio opens even while an emulator
  // window has focus.  The main loop polls macroHotkeyPending_ and opens
  // the studio on the UI thread (SDL is not thread-safe).
  void startMacroHotkeyListener();
  void stopMacroHotkeyListener();
  std::atomic<bool> macroHotkeyPending_{false};

  // Start scripts/macro_engine.py for every enabled macro that applies to
  // this game (no-op when none match).  Stops any previously running engine.
  void startMacroEngine(const GameEntry &game);
  // Stop the macro engine started by startMacroEngine(), if running.
  void stopMacroEngine();
  // Colour matcher: minimise the shell window, run the no-overlay picker,
  // and return the clicked pixel's position and colour.  False on failure.
  bool runColorPicker(int &x, int &y, int &r, int &g, int &b);
  // As above, but minimises/restores an arbitrary window (the studio popup).
  bool runColorPickerOn(SDL_Window *win, int &x, int &y, int &r, int &g,
                        int &b);

private:
  // Global-hotkey listener thread state (XInput2 raw key events).
  std::thread macroHotkeyThread_;
  std::atomic<bool> macroHotkeyStop_{false};
};
