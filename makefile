CC := g++
CFLAGS := -std=c++17 -O2 -Wall -Wextra -pedantic -Imgba -I. -Imupen64plus -Isource
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null || echo "-I/usr/include/SDL2")
SDL_LIBS := $(shell sdl2-config --libs 2>/dev/null || echo "-lSDL2")
MYSQL_CFLAGS := $(shell mysql_config --cflags 2>/dev/null || echo "-I/usr/include/mysql")
MYSQL_LIBS := $(shell mysql_config --libs 2>/dev/null || echo "-lmysqlclient")
SAMEBOY_LIB := third_party/SameBoy/build/lib/libsameboy.a
TARGET := omnicon_repl
.DEFAULT_GOAL := $(TARGET)
SOURCES := $(filter-out source/oracle_test.cpp,$(wildcard source/*.cpp)) \
           $(wildcard source/*.c)

.PHONY: all run clean reset save bootroms cdecrypt deps test-bulk-load test-download-manager test-xbox360-launcher test-nds-audio test-3ds-audio test-libretro-audio test-3ds-lifecycle test-satellaview-launcher test-n64-launch test-gamecube-launch test-dolphin-launcher test-touchhle-launcher test-ios-url test-android test-db-config test-game-progress test-game-collections test-game-collections-shell test-game-library-names test-steam-shell test-steam-auto-shell test-game-shell-paging test-steam-deps test-macro-json test-startup-shell test-startup-screen test-ps2-launcher test-fullscreen-launchers test-ps3-standalone test-ps4-launcher test-ps4-pkg restart
.PHONY: test-provider-stores test-itch-library test-itch-shell
.PHONY: test-game-source-groups test-game-sources-shell
.PHONY: test-setup-readiness test-setup-shell test-db-readiness
.PHONY: test-browser-handoff

test-browser-handoff:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_browser_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		tests/browser_handoff_test.cpp source/BrowserHandoff.cpp source/StoreCatalog.cpp \
		-Wl,--gc-sections -lcrypto -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-setup-readiness:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_setup_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) tests/setup_readiness_test.cpp \
		source/ShellMessage.cpp -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-setup-shell:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_setup_shell_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) \
		tests/setup_shell_test.cpp $(filter-out source/main.cpp,$(SOURCES)) \
		-o "$$test_dir/test" $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image \
		-ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread; \
	"$$test_dir/test" "$$test_dir"

test-game-source-groups:
	@set -e; test_bin=$$(mktemp /tmp/omnicon_source_groups_test_XXXXXX); \
	trap 'rm -f -- "$$test_bin"' EXIT; \
	$(CC) $(CFLAGS) tests/game_source_groups_test.cpp -o "$$test_bin"; \
	"$$test_bin"

test-game-sources-shell:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_sources_shell_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) \
		tests/game_sources_shell_test.cpp $(filter-out source/main.cpp,$(SOURCES)) \
		-o "$$test_dir/test" $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image \
		-ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread; \
	"$$test_dir/test" "$$test_dir"

test-itch-shell:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_itch_shell_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) \
		tests/itch_shell_test.cpp $(filter-out source/main.cpp,$(SOURCES)) \
		-o "$$test_dir/test" $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image \
		-ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread; \
	"$$test_dir/test" "$$test_dir"

test-itch-library:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_itch_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) -ffunction-sections -fdata-sections \
		tests/itch_library_test.cpp source/StoreCatalog.cpp \
		-Wl,--gc-sections -lcrypto -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-provider-stores:
	@set -e; test_bin=$$(mktemp /tmp/omnicon_provider_stores_test_XXXXXX); \
	trap 'rm -f -- "$$test_bin"' EXIT; \
	$(CC) $(CFLAGS) tests/provider_stores_test.cpp -o "$$test_bin"; \
	"$$test_bin"



$(TARGET): $(SOURCES) source/Json.hpp source/OracleDB.hpp source/LibraryReadiness.hpp source/SystemFileRequirements.hpp source/ModernConsoleLaunch.hpp source/BrowserHandoff.hpp source/ShellMessage.hpp source/LibretroAudioOutput.hpp source/PS2Launch.hpp source/PS3Launch.hpp source/PS4Content.hpp source/PS4ConsoleLauncher.hpp source/PS5Content.hpp source/PS5ConsoleLauncher.hpp source/Switch2Content.hpp source/ExternalLaunchUtils.hpp source/audio_clock.hpp source/DiscImage.hpp source/SatellaviewConsoleLauncher.hpp source/DolphinLauncher.hpp source/Xbox360Content.hpp source/GameProgress.hpp source/GameCollections.hpp source/GameIdentity.hpp source/GameSearch.hpp source/ProviderStores.hpp source/GameEntry.hpp source/StoreCatalog.hpp source/GameShell.hpp source/GameSourceGroups.hpp | bootroms
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) $(SOURCES) -o $(TARGET) $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image -ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread

deps:
	bash scripts/install_deps.sh --build

$(TARGET): source/RetroAchievementsLauncher.hpp source/RetroArchConsoleLauncher.hpp source/RetroArchNetplay.hpp

.PHONY: test-retroarch-netplay
test-retroarch-netplay:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_netplay_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/retroarch_netplay_test.cpp source/ConsoleLaunchers.cpp \
		-Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

.PHONY: test-toys-to-life
test-toys-to-life:
	@set -e; test_bin=$$(mktemp /tmp/omnicon_toys_test_XXXXXX); \
	trap 'rm -f -- "$$test_bin"' EXIT; \
	$(CC) $(CFLAGS) tests/toys_to_life_test.cpp \
		source/ToysToLifeBridge.cpp -pthread -o "$$test_bin"; \
	"$$test_bin"

.PHONY: test-setup-deps
test-setup-deps:
	bash tests/setup_deps_test.sh

.PHONY: test-retroarch-config test-retroachievements-launcher test-retroachievements test-retroachievements-real test-dolphin-achievements test-save-manager
test-save-manager:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_save_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) tests/save_manager_test.cpp source/SaveManager.cpp \
		-o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

.PHONY: test-switch-launcher test-lichii-install
test-switch-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_switch_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/switch_launcher_test.cpp source/NintendoSwitchConsoleLauncher.cpp \
		source/ConsoleLaunchers.cpp -Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-lichii-install:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_lichii_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	bash tests/lichii_install_test.sh "$$test_dir"

test-retroarch-config:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ra_config_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) tests/retroarch_config_test.cpp source/RetroArchConfig.cpp \
		-o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-retroachievements-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ra_launcher_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/retroachievements_launcher_test.cpp source/ConsoleLaunchers.cpp \
		-Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-retroachievements:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ra_progress_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) -shared -fPIC tests/retroachievements_hash_mock.c -o "$$test_dir/hash.so"; \
	$(CC) $(CFLAGS) tests/retroachievements_test.cpp source/RetroAchievements.cpp \
		-ldl -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir" "$$test_dir/hash.so"

test-retroachievements-real:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ra_hash_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) tests/retroachievements_real_hash_test.cpp -ldl \
		-o "$$test_dir/test"; \
	"$$test_dir/test" third_party/rcheevos/libomnicon_rcheevos.so "$$test_dir"

test-dolphin-achievements:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_dolphin_ra_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	sh tests/dolphin_achievements_test.sh "$$test_dir"

test-bulk-load:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_bulk_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/bulk_load_test.cpp source/GameLibrary.cpp source/ExtraSystems.cpp \
		-Wl,--gc-sections -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-ps4-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ps4_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/ps4_launcher_test.cpp source/PS4ConsoleLauncher.cpp \
		source/GameLibrary.cpp source/ExtraSystems.cpp \
		-Wl,--gc-sections -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

.PHONY: test-ps5-launcher
test-ps5-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ps5_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/ps5_launcher_test.cpp source/PS5ConsoleLauncher.cpp \
		source/GameLibrary.cpp source/ExtraSystems.cpp \
		-Wl,--gc-sections -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-ps4-pkg:
	bash tests/ps4_pkg_launch_test.sh

.PHONY: test-ps4-shell
test-ps4-shell:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ps4_shell_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) \
		tests/ps4_shell_test.cpp $(filter-out source/main.cpp,$(SOURCES)) \
		-Wl,--wrap=SDL_HideWindow -Wl,--wrap=SDL_ShowWindow \
		-o "$$test_dir/test" $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image \
		-ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread; \
	"$$test_dir/test" "$$test_dir"

restart:
	make
	make run

test-game-progress:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_progress_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) tests/game_progress_test.cpp source/GameProgress.cpp \
		-o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-macro-json:
	@set -e; test_bin=$$(mktemp /tmp/omnicon_macro_json_test_XXXXXX); \
	trap 'rm -f -- "$$test_bin"' EXIT; \
	$(CC) $(CFLAGS) tests/macro_json_test.cpp source/Macro.cpp -o "$$test_bin"; \
	"$$test_bin"

test-game-collections:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_collections_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) tests/game_collections_test.cpp source/GameCollections.cpp \
		-o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-game-collections-shell:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_collections_shell_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) \
		tests/game_collections_shell_test.cpp $(filter-out source/main.cpp,$(SOURCES)) \
		-o "$$test_dir/test" $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image \
		-ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread; \
	"$$test_dir/test" "$$test_dir"

test-steam-shell: test-steam-auto-shell

test-startup-shell:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_startup_shell_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) \
		tests/startup_shell_test.cpp $(filter-out source/main.cpp,$(SOURCES)) \
		-o "$$test_dir/test" $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image \
		-ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread; \
	"$$test_dir/test" "$$test_dir"

test-startup-screen:
	@set -e; test_bin=$$(mktemp /tmp/omnicon_startup_screen_test_XXXXXX); \
	trap 'rm -f -- "$$test_bin"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/startup_screen_test.cpp source/StartupScreen.cpp \
		$(SDL_LIBS) -lSDL2_ttf -pthread -o "$$test_bin"; \
	"$$test_bin"

test-game-shell-paging:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_paging_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) \
		tests/game_shell_paging_test.cpp $(filter-out source/main.cpp,$(SOURCES)) \
		-o "$$test_dir/test" $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image \
		-ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread; \
	"$$test_dir/test" "$$test_dir"

test-steam-auto-shell:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_steam_auto_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) \
		tests/steam_auto_shell_test.cpp $(filter-out source/main.cpp,$(SOURCES)) \
		-o "$$test_dir/test" $(SAMEBOY_LIB) $(SDL_LIBS) -lSDL2_ttf -lSDL2_image \
		-ldl -lmgba $(MYSQL_LIBS) -lcrypto -lX11 -lXi -pthread; \
	"$$test_dir/test" "$$test_dir"

test-steam-deps:
	@bash tests/steam_deps_test.sh

test-game-library-names:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_names_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/game_library_names_test.cpp source/GameLibrary.cpp \
		source/DownloadManager.cpp source/ExtraSystems.cpp source/Xbox360Content.cpp \
		-Wl,--gc-sections -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

.PHONY: test-download-http
test-download-http:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_download_http_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/download_http_test.cpp source/DownloadManager.cpp \
		source/GameLibrary.cpp source/ExtraSystems.cpp source/Xbox360Content.cpp \
		-Wl,--gc-sections -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-download-manager: test-download-http
	@set -e; test_bin=$$(mktemp /tmp/omnicon_download_test_bin_XXXXXX); \
	trap 'rm -f "$$test_bin"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/download_manager_test.cpp source/DownloadManager.cpp \
		source/GameLibrary.cpp source/ExtraSystems.cpp source/Xbox360Content.cpp \
		-Wl,--gc-sections -pthread -o "$$test_bin"; \
	"$$test_bin"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/disc_download_test.cpp source/DownloadManager.cpp \
		source/GameLibrary.cpp source/ExtraSystems.cpp \
		-Wl,--gc-sections -pthread -o "$$test_bin"; \
	"$$test_bin"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/parallel_download_test.cpp source/DownloadManager.cpp \
		source/GameLibrary.cpp source/ExtraSystems.cpp source/Xbox360Content.cpp \
		-Wl,--gc-sections -pthread -o "$$test_bin"; \
	"$$test_bin"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/download_responsiveness_test.cpp source/DownloadManager.cpp \
		source/GameLibrary.cpp source/ExtraSystems.cpp source/Xbox360Content.cpp \
		-Wl,--gc-sections -pthread -ldl -o "$$test_bin"; \
	"$$test_bin"

test-xbox360-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_xbox360_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/xbox360_launcher_test.cpp \
		source/Xbox360ConsoleLauncher.cpp -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-n64-launch:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_n64_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/n64_launch_test.cpp source/N64.cpp \
		$(SDL_LIBS) -ldl -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/n64_audio_config_test.cpp \
		$(SDL_LIBS) -ldl -pthread -o "$$test_dir/audio_config_test"; \
	mkdir "$$test_dir/fresh" "$$test_dir/existing"; \
	"$$test_dir/audio_config_test" "$$test_dir/fresh" fresh; \
	"$$test_dir/audio_config_test" "$$test_dir/existing" existing

test-gamecube-launch:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_gamecube_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -shared -fPIC tests/libretro_audio_mock_core.cpp \
		$(SDL_LIBS) -o "$$test_dir/mock_core.so"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/gamecube_launch_test.cpp source/GameCube.cpp \
		source/SaveManager.cpp source/DolphinLauncher.cpp -Wl,--wrap=SDL_InitSubSystem \
		-Wl,--wrap=SDL_CreateWindow -Wl,--wrap=SDL_CreateRenderer \
		-Wl,--wrap=SDL_OpenAudioDevice $(SDL_LIBS) -ldl -pthread \
		-o "$$test_dir/launch_test"; \
	"$$test_dir/launch_test" "$$test_dir/mock_core.so" "$$test_dir"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -shared -fPIC tests/gamecube_mock_core.cpp \
		$(SDL_LIBS) -o "$$test_dir/input_core.so"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/gamecube_input_test.cpp source/GameCube.cpp \
		source/SaveManager.cpp source/DolphinLauncher.cpp -Wl,--wrap=SDL_CreateWindow \
		$(SDL_LIBS) -ldl -pthread \
		-o "$$test_dir/input_test"; \
	cd "$$test_dir"; SDL_AUDIODRIVER=dummy \
		./input_test "$$test_dir/input_core.so"

test-satellaview-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_satellaview_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/satellaview_launcher_test.cpp source/ConsoleLaunchers.cpp \
		-Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-ps1-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ps1_launcher_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/ps1_launcher_test.cpp source/ConsoleLaunchers.cpp \
		-Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-ps2-launcher:
	@set -e; test_bin=$$(mktemp /tmp/omnicon_ps2_launcher_test_XXXXXX); \
	trap 'rm -f -- "$$test_bin"' EXIT; \
	$(CC) $(CFLAGS) tests/ps2_launch_test.cpp -o "$$test_bin"; \
	"$$test_bin"

test-fullscreen-launchers:
	@set -e; test_bin=$$(mktemp /tmp/omnicon_fullscreen_test_XXXXXX); \
	trap 'rm -f -- "$$test_bin"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/fullscreen_launcher_test.cpp \
		source/WiiUConsoleLauncher.cpp source/WiiUConverter.cpp \
		source/XboxConsoleLauncher.cpp source/PSVitaConsoleLauncher.cpp \
		-o "$$test_bin"; \
	"$$test_bin"

test-ps3-standalone:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ps3_launch_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/ps3_standalone_test.cpp source/PS3.cpp \
		$(SDL_LIBS) -ldl -pthread -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-touchhle-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_touchhle_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/touchhle_launcher_test.cpp source/TouchHLE.cpp \
		source/ConsoleLaunchers.cpp -Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"

test-android:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_android_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	cp tests/android_fake_adb.sh "$$test_dir/adb"; \
	cp tests/android_fake_emulator.sh "$$test_dir/emulator"; \
	cp tests/android_fake_apkanalyzer.sh "$$test_dir/apkanalyzer"; \
	chmod +x "$$test_dir/adb" "$$test_dir/emulator" "$$test_dir/apkanalyzer"; \
	export MOCK_HOME="$$test_dir" HOME="$$test_dir" \
		OMNICON_ANDROID_ADB="$$test_dir/adb" OMNICON_ANDROID_EMULATOR="$$test_dir/emulator" \
		OMNICON_ANDROID_APKANALYZER="$$test_dir/apkanalyzer"; \
	unset OMNICON_ANDROID_AVD; touch "$$test_dir/online"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/android_backend_test.cpp source/Android.cpp source/GameLibrary.cpp \
		source/ConsoleLaunchers.cpp source/ExtraSystems.cpp \
		-Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test" "$$test_dir"; \
	rm "$$test_dir/online"; \
	OMNICON_ANDROID_GPU=auto bash scripts/android_emulator.sh store; \
	if grep -qi microsoft /proc/sys/kernel/osrelease; then \
		grep -F -- '-gpu swiftshader' "$$test_dir/emulator.log"; \
	else \
		grep -F -- '-gpu auto' "$$test_dir/emulator.log"; \
	fi; \
	rm "$$test_dir/online"; \
	OMNICON_ANDROID_GPU=software bash scripts/android_emulator.sh store; \
	test -f "$$test_dir/online"; test -f "$$test_dir/emulator.log"; \
	grep -F -- '-gpu software' "$$test_dir/emulator.log"; \
	timeout 3 bash scripts/android_emulator.sh launch com.example.first; \
	mkdir -p "$$test_dir/fakebin" "$$test_dir/sdk/cmdline-tools/latest/bin" "$$test_dir/sdk/emulator"; \
	printf '#!/bin/sh\nexit 0\n' > "$$test_dir/fakebin/dpkg"; chmod +x "$$test_dir/fakebin/dpkg"; \
	cp tests/android_fake_sdk_tool.sh "$$test_dir/sdk/cmdline-tools/latest/bin/sdkmanager"; \
	cp tests/android_fake_sdk_tool.sh "$$test_dir/sdk/cmdline-tools/latest/bin/avdmanager"; \
	cp tests/android_fake_emulator.sh "$$test_dir/sdk/emulator/emulator"; \
	chmod +x "$$test_dir/sdk/cmdline-tools/latest/bin/sdkmanager" \
		"$$test_dir/sdk/cmdline-tools/latest/bin/avdmanager" "$$test_dir/sdk/emulator/emulator"; \
	export PATH="$$test_dir/fakebin:$$PATH" ANDROID_SDK_ROOT="$$test_dir/sdk" \
		ANDROID_HOME="$$test_dir/sdk" MOCK_INSTALL=1; \
	bash scripts/install_deps.sh --android; bash scripts/install_deps.sh --android; \
	test "$$(grep -c '^avdmanager ' "$$test_dir/setup.log")" -eq 1; \
	bash tests/android_install_modes_test.sh "$$test_dir"; \
	sleep 6

test-ios-url:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_ios_url_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) $(MYSQL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/ios_url_test.cpp source/ExtraSystems.cpp \
		-Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test"

test-dolphin-launcher:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_dolphin_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -ffunction-sections -fdata-sections \
		tests/dolphin_launcher_test.cpp source/DolphinLauncher.cpp \
		source/WiiConsoleLauncher.cpp source/ConsoleLaunchers.cpp \
		-Wl,--gc-sections -o "$$test_dir/test"; \
	"$$test_dir/test" "$$(pwd)/scripts/dolphin_windows.sh" "$$test_dir"

test-nds-audio test-3ds-audio: test-libretro-audio

test-libretro-audio:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_libretro_audio_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -shared -fPIC tests/libretro_audio_mock_core.cpp \
		$(SDL_LIBS) -o "$$test_dir/audio_mock_core.so"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/libretro_audio_test.cpp source/NDS.cpp source/3DS.cpp \
		source/Atari2600.cpp source/Atari5200.cpp source/PS1.cpp source/PS2.cpp \
		-Wl,--wrap=SDL_CreateRenderer -Wl,--wrap=SDL_OpenAudioDevice \
		$(SDL_LIBS) -Wl,--no-as-needed -lmgba $(MYSQL_LIBS) \
		-lSDL2_image -lSDL2_ttf -Wl,--as-needed \
		-ldl -pthread -o "$$test_dir/audio_test"; \
	"$$test_dir/audio_test" "$$test_dir/audio_mock_core.so" "$$test_dir"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/libretro_audio_buffer_test.cpp \
		-Wl,--wrap=SDL_OpenAudioDevice -Wl,--wrap=SDL_CloseAudioDevice \
		-Wl,--wrap=SDL_LockAudioDevice -Wl,--wrap=SDL_UnlockAudioDevice \
		-Wl,--wrap=SDL_PauseAudioDevice $(SDL_LIBS) \
		-o "$$test_dir/audio_buffer_test"; \
	"$$test_dir/audio_buffer_test"

test-3ds-lifecycle:
	@set -e; test_dir=$$(mktemp -d /tmp/omnicon_3ds_lifecycle_test_XXXXXX); \
	trap 'rm -rf -- "$$test_dir"' EXIT; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -shared -fPIC tests/libretro_audio_mock_core.cpp \
		$(SDL_LIBS) -o "$$test_dir/mock_core.so"; \
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/3ds_lifecycle_test.cpp source/3DS.cpp \
		$(SDL_LIBS) -ldl -pthread -o "$$test_dir/lifecycle_test"; \
	"$$test_dir/lifecycle_test" "$$test_dir/mock_core.so" "$$test_dir"

bootroms: deps
	$(MAKE) -C third_party/SameBoy bootroms

cdecrypt:
	$(MAKE) -C third_party/cdecrypt

oracle_test: \source/OracleDB.cpp \source/oracle_test.cpp \source/OracleDB.hpp \source/OracleDBConfig.hpp \source/OracleGameRow.hpp
	$(CC) $(CFLAGS) $(MYSQL_CFLAGS) \source/OracleDB.cpp \source/oracle_test.cpp \-o oracle_test $(MYSQL_LIBS)

test-db-config:
	@tmp=$$(mktemp -d) || exit 1; \
	trap 'rm -f "$$tmp/oracle_db_config_test"; rmdir "$$tmp"' EXIT; \
	$(CC) $(CFLAGS) $(MYSQL_CFLAGS) source/OracleDB.cpp tests/oracle_db_config_test.cpp \
		-o "$$tmp/oracle_db_config_test" $(MYSQL_LIBS) -pthread && \
	"$$tmp/oracle_db_config_test"

test-db-readiness:
	@set -e; tmp=$$(mktemp -d /tmp/omnicon_db_readiness_test_XXXXXX); \
	trap 'rm -f "$$tmp/test"; rmdir "$$tmp"' EXIT; \
	$(CC) $(CFLAGS) $(MYSQL_CFLAGS) source/OracleDB.cpp tests/oracle_db_readiness_test.cpp \
		-Wl,--wrap=mysql_init,--wrap=mysql_options,--wrap=mysql_real_connect \
		-Wl,--wrap=mysql_real_query,--wrap=mysql_store_result,--wrap=mysql_free_result \
		-Wl,--wrap=mysql_close,--wrap=mysql_errno \
		-o "$$tmp/test" $(MYSQL_LIBS); \
	"$$tmp/test"

# Runs the existing build without recompiling; use `make` to rebuild first.
run:
	@test -x ./$(TARGET) || { echo "$(TARGET) is not built; run 'make' first."; exit 1; }
	./$(TARGET)

clean:
	rm -f $(TARGET)
reset: 
	make clean
	clear
	make
	make run
save:
	git add .
	git commit -m "save"
	git push --force