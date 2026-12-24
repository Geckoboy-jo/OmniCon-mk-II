# OmniCon-mk-II
Private repo

## Docker image publishing

Every push to `main` runs `.github/workflows/docker-publish.yml`, builds the
Linux AMD64 image from the Dockerfile, and publishes it to Docker Hub as:

* `<dockerhub-username>/omnicon:latest`
* `<dockerhub-username>/omnicon:main-<run-number>-<12-character-commit-sha>`

Create the `omnicon` repository under your Docker Hub account first (choose
private visibility if the image should not be public). In this GitHub
repository's **Settings > Secrets and variables > Actions**, add:

* `DOCKERHUB_USERNAME`: your Docker Hub username.
* `DOCKERHUB_TOKEN`: a Docker Hub personal access token with **Read, Write,
  Delete** permissions.

After a successful publish, the workflow deletes **all other tags** in that
Docker Hub repository, including manually created tags. Only `latest` and the
new version remain; older versions are not available for rollback. Failed
builds or pushes do not run cleanup. Deleting tags does not immediately reclaim
registry storage; Docker Hub manages unreferenced image data.

Publishing runs are serialized to prevent overlapping pushes and cleanup.
Up to 100 pending runs can queue; GitHub cancels additional runs if that queue
fills. Re-running a workflow uses the same version tag.
Leave Docker Hub tag immutability disabled so `latest` can be replaced.

Pull and run the newest image with:

```bash
docker pull <dockerhub-username>/omnicon:latest
read -r -s -p "Database password: " ORACLE_APP_PASSWORD; echo
export ORACLE_APP_PASSWORD
docker run --rm -it -e ORACLE_APP_PASSWORD <dockerhub-username>/omnicon:latest
```

The REPL needs an interactive terminal. Graphical emulators additionally need
display/device forwarding and their own runtime setup; the image disables the
automatic runtime dependency installer.

## Database configuration

The games database uses `ORACLE_APP_PASSWORD`, or `DATABASE_PASSWORD` if the
former is unset. Set either in the process environment or in
`~/.oci/omnicon_env`; an environment value takes precedence over that file. If
neither is set, games database access is unavailable and OmniCon does not
prompt. `ORACLE_APP_HOST`,
`ORACLE_APP_PORT`, `ORACLE_APP_USER`, and `ORACLE_APP_SERVICE` can override the
existing connection defaults. The separate `block_app` database uses
`MYSQL_APP_PASSWORD`; without it, block database operations are unavailable.

The GitHub Actions secret `DATABASE_PASSWORD` is available only to workflows
that explicitly use it; it is not automatically available to local programs
or published Docker images. Supply the password at runtime as shown above, and
do not include it in the image.

## Dependencies

Plain `make` builds `omnicon_repl`; test targets run only when explicitly
requested (for example, `make test-provider-stores`). Restart OmniCon after
rebuilding to use the updated executable.

OmniCon bootstraps itself on a new device. `make` (via the `deps` target) runs
`scripts/install_deps.sh --build`, which installs whatever is missing: the
compiler and SDL2/MySQL/mGBA/OpenSSL development packages via apt, RGBDS and `cppp`
for SameBoy, and the vendored SameBoy sources themselves (cloned at the commit
pinned by this repository) including the boot ROMs and `libsameboy.a`.

An animated fullscreen startup screen stays visible while OmniCon initializes
and scans the library. Recent terminal output and setup prompts appear on the
startup screen; enter responses in the terminal. When no display is available,
startup continues in the terminal.

At startup the program also checks for its runtime dependencies (`curl`, the
`mysql` client, `steam`, SteamVR, `retroarch`, `cemu`, `Ryubing`, `Vita3K`,
`xemu`, and `xenia_canary`) and automatically downloads any that are missing by running
`scripts/install_deps.sh --runtime`. Emulators are installed as AppImages in
`~/.local/bin`, so no root is required for them; apt packages use `sudo` when
needed. Steam is used from a Windows install on a WSL mount (`/mnt/<drive>`) if
one exists; otherwise the Linux client is installed from Valve's official `.deb`
(enables i386 multiarch, needs `sudo`). The startup check does not open Steam
to install SteamVR; install it through Steam when needed. Running the installer
manually can queue SteamVR installation (`steam://install/250820`). Set
`OMNICON_SKIP_DEP_CHECK=1` to disable the startup check, or run
`scripts/install_deps.sh` manually at any time — it is idempotent and only
installs what is missing. It also installs FUSE 2 (for the AppImage
emulators), 7-Zip, the extra libretro cores (`scripts/fetch_emulators.sh`),
and, where the distro has no `rgbds` package (Ubuntu 24.04), the upstream
RGBDS release. It works when run as root or via `sudo`. The Xbox 360 emulator `xenia_canary` (experimental
Linux build) is unpacked under `~/.local/share/xenia_canary` and linked into
`~/.local/bin`. That build needs glibc 2.38+ (Ubuntu 24.04 or newer); on older
systems the installer skips it and the Xbox 360 launcher shows a clear message
instead of failing to start. Set `OMNICON_XBOX360_LAUNCHER` to use another Xenia.

## Bulk game imports

To import several pages, put one HTTP(S) URL and its system name on each line
of `bulk.md` in the working directory (for example,
`https://example.com/games/ PlayStation 3`), then run `load bulk` in the REPL.
The supplied system applies to every link on that page. Invalid lines and
failed pages are reported and skipped. Both import commands check the existing
database by system and exact download URL, including downloaded and failed
rows. Sequential reruns skip existing records without resetting their status,
local path, or identity; each page reports inserted, already-present, and
failed counts. Duplicate page/system lines in one bulk file are skipped, and
the existing-game lookup runs once per bulk command. If that lookup fails, the
import stops rather than risking duplicates.

This does not remove old duplicates, equate different URLs for the same game,
or protect against simultaneous import processes. Both `load bulk` and
`load url` accept `.pkg`
links, including direct package URLs. Specify the correct system because PS3
and PS4 packages share this extension.

## Early iOS games (touchHLE)

Run `scripts/install_deps.sh --touchhle` to build touchHLE for Linux. The
installer sets up a separate Rust toolchain for the build without changing your
default Rust configuration. The build and its resources are kept in
`~/.local/share/omnicon/touchHLE`. Alternatively set
`OMNICON_TOUCHHLE_LAUNCHER` to an executable that accepts a game path and
provides touchHLE's required resources and working directory.

Place legally obtained `.ipa` files or `.app` bundles in `Roms/ios`. To add
downloads to the database, run
`load url https://touchhle.org/app-archive/` in the REPL and choose `iOS`
when prompted. The [touchHLE archive](https://touchhle.org/app-archive/) has
permission from the rights holders for its downloads. The iOS library has no
store tile.

touchHLE supports only some early 32-bit iPhone OS and iOS games, not modern
iOS apps. Files must be unencrypted. Consult its
[compatibility database](https://appdb.touchhle.org/) for supported versions.

Full-system iOS emulation is a separate, experimental option:
[vphone-linux](https://github.com/YahiaAngelo/vphone-linux) and
[vphone-windows](https://github.com/atomsprout/vphone-windows) use QEMU and
Metal-to-Vulkan translation. They are not integrated or tested in OmniCon.
Their app compatibility is limited, they require a separately created firmware
image, and they are not a replacement for App Store access.

## Android

On x86-64 Linux/WSL, run `scripts/install_deps.sh` or
`scripts/install_deps.sh --all` interactively to include Android setup. To
install only Android dependencies, run `scripts/install_deps.sh --android`.
The build-only and automatic runtime checks do not install the Android SDK.
The installer installs the Android SDK tools, emulator, platform tools and an Android 35
Google Play image, then creates the `OmniCon` virtual device without replacing
an existing one. Review and accept Google's SDK terms and the package license
prompts yourself. Hardware virtualization and access to `/dev/kvm` are
required; WSL also needs WSLg for the emulator window.

The Android filter is under **Other**. Its + card starts the virtual device if
necessary and opens Google Play; sign in there and install games. Press F5 in
the Android filter (or press X on a controller) to refresh the library, then select an installed app to
launch it. Apps are listed by Android package name, not their store title. Only
launchable user-installed apps are listed. The last successful list is cached
so games can be selected while the AVD is stopped; refresh after installing
or removing apps. Purchases, device compatibility,
ARM-only games and controller support depend on Google Play, the image and the
individual app.

APK files can also be added like other games: use
`load url https://example.com/game.apk` and choose `Android` if prompted, or
import a page of APK links with `load url` / `load bulk`. Local `.apk` files in
`Roms/android` (or directly in `Roms`) appear in the Android library too.
Select an APK entry to download it if necessary, start the configured virtual
device, install the APK, and launch its app. Remote entries follow the usual
download queue workflow; select the game again once downloading finishes.
Reinstalling uses `adb install -r`, retaining existing app data; incompatible
signatures, downgrades and unsupported apps report an error rather than
uninstalling or clearing data. Split APK sets (`.apks`, `.xapk`, or multiple
required APKs) are not supported. App data lives in the selected Android device.
Only install APKs you trust and are entitled to use.

The setup uses `~/.local/share/omnicon/android-sdk` unless `ANDROID_SDK_ROOT`
or `ANDROID_HOME` is set. Set `OMNICON_ANDROID_AVD` before both installation
and launching to use a different AVD; it must use a Google Play image for the
store card. OmniCon targets only that AVD, never a connected physical device.
Emulator startup errors are logged to
`~/.cache/omnicon/android-emulator.log`.
APK launching also uses the SDK's `apkanalyzer` and Build Tools 35.0.0;
rerun `scripts/install_deps.sh --android` to add these to an existing setup.
On WSL, launches use direct SwiftShader software graphics with Vulkan and Quick
Boot snapshots disabled. Host OpenGL reached the RTX GPU during testing but
crashed; automatic `software` rendering selected ANGLE and left the emulator
window blank despite Android booting. Direct `swiftshader` renders the display.
This is a stability workaround, not GPU acceleration. Native Linux keeps
automatic graphics selection.
Set `OMNICON_ANDROID_GPU=host` to test host graphics, or `swiftshader` to explicitly
request the WSL workaround. These launch flags do not wipe installed apps or
user data; already-running emulators keep their current graphics settings.

If Android boots but apps or the store do not load, run
`~/.local/share/omnicon/android-sdk/platform-tools/adb devices`.
An `unauthorized` device may show a USB debugging confirmation inside Android;
an `offline` device is not yet ready. A healthy emulator can also authorize
automatically, without a prompt. If no prompt appears and Android stays blank,
do not assume confirmation is the only issue: compare a separate clean AVD using
the same image, preserving the original device's apps and data. OmniCon waits
rather than starting another emulator when one cannot be identified in either
state. Refresh the Android library once connected. Google Play sign-in is separate.

## Game Boy boot ROMs

The native Game Boy emulator uses boot ROM binaries generated from the vendored
SameBoy sources. The project build generates them automatically; this requires
RGBDS (`rgbasm`, `rgblink`, and `rgbgfx`), which `make deps` installs if it is
missing. You can also build the boot ROMs directly with `make bootroms`.

## PlayStation 4

The Sony **PS4** filter uses the external
[shadPS4 emulator](https://shadps4.net/). Install an official release separately.
Under WSL, OmniCon first looks for
`third_party/shadps4-windows/shadPS4.exe`; it then looks for
`third_party/shadps4-linux/Shadps4-sdl.AppImage`, `shadPS4`, or `shadps4` on
the Linux PATH. On native Linux it skips the Windows default. Alternatively set
`OMNICON_PS4_LAUNCHER` to an executable path or command; a Windows `.exe`
requires WSL interop and `wslpath`. Make Linux AppImages executable. The official
Linux 0.21.0 build requires glibc 2.38 or newer; it will not run on this WSL
installation's glibc 2.35.

Put individually dumped and decrypted games in `Roms/ps4`, one game directory
per child folder, containing `eboot.bin`. Individual `eboot.bin`, `.elf`, and
shadPS4 `.zar` files are also supported. ZIP and 7z downloads require `7z`,
`7zz`, or `7zr` to inspect and extract the complete game directory. Explicitly
label ambiguous imports as PS4. PS4 ISO files cannot be booted directly; use a
decrypted game dump. Updates and DLC are not standalone games.

To prepare supported PS4 PKG game packages automatically, install the
[Orbis](https://github.com/Antti/orbis) extractor on x86-64 Linux/WSL:

```sh
bash scripts/install_ps4_pkg_extractor.sh
```

Select a downloaded or local PS4 PKG in the shell. OmniCon extracts it in the
background and starts shadPS4 after successful extraction. Progress and errors
are shown in the terminal. The first launch needs extra disk space; completed
installations are reused from `saves/ps4/installed/`. They remain there even if
the downloaded package is deleted and are not included in the download storage
limit. Orbis is separate software, installed locally under `third_party/orbis`.
Set `OMNICON_PS4_PKG_EXTRACTOR` to use another compatible Orbis executable.

OmniCon requests fullscreen for shadPS4 and hides its library when the game
starts, restoring it when the emulator exits. During package extraction the
library remains visible. Window placement and focus remain subject to the
desktop's window manager.

The extractor supports FPKGs but not arbitrary encrypted retail packages.
OmniCon tries the standard all-zero FPKG passcode, then extraction without it.
For a different known passcode, set `OMNICON_PS4_PKG_PASSCODE_FILE` to a
permission-protected file containing the 32-character passcode. Extraction
fails rather than launching when required data or keys are unavailable. PKG
updates and DLC are not automatically installed or applied to a base game.

shadPS4 handles its own graphics, audio and input. Its Vulkan driver and game
compatibility determine the result; some titles need additional legally dumped
firmware modules. WSL Vulkan on this machine exposes software rendering only,
so use the Windows build with an appropriate hardware Vulkan driver for a
potential GPU-accelerated route. Actual GPU use, audio, input and game
compatibility must be verified with the selected game.

## PlayStation 5

The Sony **PS5** filter launches [SharpEmu](https://sharpemu.app/), an
experimental PS5 emulator. Install an official release separately. Under WSL,
OmniCon first looks for `third_party/sharpemu-windows/SharpEmu.exe`, then
`third_party/sharpemu-linux/SharpEmu` or `SharpEmu` on the Linux PATH. Native
Linux skips the Windows default. Set `OMNICON_PS5_LAUNCHER` to override the
executable; a Windows `.exe` needs WSL interop and `wslpath`.

Put legally obtained, decrypted games in `Roms/ps5`, one game directory per child
folder containing `eboot.bin`. Individual `eboot.bin`, supported FPKG `.pkg`,
`.exfat`, and `.zar` files are also supported. ZIP and 7z downloads need `7z`,
`7zz`, or `7zr` to inspect and extract the complete game. Explicitly label
ambiguous catalog imports as PS5. Encrypted retail packages and disc ISOs are
not guaranteed to work; updates and DLC are not standalone games.

OmniCon requests a borderless fullscreen game window, hides the library after
SharpEmu starts, and restores it when the process exits. SharpEmu manages game
saves, controllers, Vulkan graphics and SDL audio itself. Configure input and
other per-game settings in SharpEmu. Compatibility, actual audio and
performance depend on the title and emulator version. On this WSL system,
Vulkan exposes only software rendering, so prefer the Windows build and a
hardware Vulkan driver. SharpEmu's bundled demo has presented frames using the
NVIDIA GPU here; audio and commercial games have not been verified.

SharpEmu can record supported trophies locally; its implementation and game
support are experimental. These are separate from PlayStation Network and are
not currently shown as OmniCon achievement percentages. RetroAchievements does
not support PS5. Local progress markers and collections remain available.
PS5 covers can be placed in `saves/covers/ps5/<game name>.jpg` (or `.png`);
the existing bulk cover scraper has no PS5 source.

## DS and 3DS audio regression tests

Run `make test-libretro-audio` (also available as `make test-nds-audio` or
`make test-3ds-audio`) on Linux/WSL to check DS and 3DS audio when launched after
the game browser, with SDL uninitialized, and with SDL already fully initialized.
It uses a synthetic libretro core and SDL dummy drivers, with no game ROMs or
physical audio device required. It links OmniCon's runtime dependencies and
checks the samples consumed by SDL's audio callback, including on systems where
dependency thread-local storage exceeds SDL 2.0's queued-audio stack limit.
To exercise the live PulseAudio backend instead of the default dummy audio
driver, run `SDL_AUDIODRIVER=pulseaudio make test-libretro-audio`.
The shared output buffers 80 ms before starting and adapts up to 160 ms after
underruns. The tests also check exact stereo samples across startup, refill,
partial underruns, and ring-buffer wraparound. The 3DS frontend uses the shared
deadline-based frame clock to avoid accumulating per-frame sleep drift.

Run `make test-3ds-lifecycle` with a working OpenGL display (including WSLg) to
check repeated 3DS loading and teardown. It uses a synthetic core and hidden GL
windows to verify that graphics callbacks finish before the core is deinitialized.

## Downloader regression tests

Run `make test-download-manager` on Linux/WSL with `curl`, `unzip`, `7z`, and
Python 3 installed. It uses local synthetic files (no remote downloads) to check
archive extraction, multi-track CUE downloads, parallel HTTP transfers, HTTP
access-denied/timeout reporting, and shell responsiveness during storage scans.
Use `make test-download-http` to run just the HTTP failure/recovery checks.

## Background downloads

Selecting a game that is not downloaded adds it to a persistent queue. Downloads
run one at a time in the background; the lower-right indicator shows the active
download, progress (or downloaded size when the total is unknown), extraction,
range assembly, and the number waiting. Select the game again once it finishes
to play it. Storage scans run on the download worker without holding the
shared shell state lock.
Extraction shows a percentage when 7-Zip reports one; otherwise the bar
indicates activity without estimating completion.
Failed downloads can be retried by selecting the game again; details are logged.
HTTP 401/403 failures identify denied access: verify your account's access and
any configured session cookies before retrying. Connection/transfer timeouts
instead suggest checking connectivity and source availability. Automatic
Archive.org filename recovery runs only for HTTP 404, not denied access or
network failures; it never grants access to restricted files.
Queued downloads resume the next time OmniCon starts. On exit, an active
download is allowed to finish before the process shuts down.

Large HTTP downloads use four connections when the server supports byte ranges
and provides a strong ETag. If range validation fails or temporary space is
insufficient, OmniCon uses a single connection instead. CUE archive tracks are
extracted concurrently, and 7-Zip multithreading is enabled where supported.
Actual speedups depend on the server and archive format.
Temporary downloads are named `_omnicon_download_<title>_<id>.<extension>`.
Extraction and parallel-range directories use `_omnicon_extract_<title>_<id>_...`
and `_omnicon_ranges_<title>_<id>_...`, respectively. The shared ID identifies
files from the same download; these names do not indicate completion. Older
temporary files retain their original names.
After extraction succeeds, OmniCon removes the downloaded archive. Failed
extractions and their temporary archives are also removed; cleanup errors are
reported in the log. Completed managed game folders count toward the storage
limit and can be evicted unless favorited.

For supported disc systems, CUE downloads and CUE-based archives are kept with
their referenced tracks in a managed folder. Missing, empty, or unsafe track
references fail the download rather than being marked playable. Existing
incomplete CUE files are not treated as downloaded. CUE track paths must be
relative and use forward slashes; backslash paths are rejected.

## Archive.org download cookies

The ROM downloader supports a Netscape-format cookie jar for Archive.org
downloads. Export cookies for `archive.org` from a browser into
`saves/archive_cookies.txt`, then launch OmniCon normally. The cookie file is
ignored by Git.

Export all cookies for the Archive.org page, not just a single preference or
donation cookie. The jar must include the browser's active Archive.org
session/authentication cookie; otherwise restricted downloads return HTTP 401.
OmniCon keeps refreshed cookies in the separate ignored file
`saves/archive_cookies.runtime.txt` and never rewrites the exported source jar.

To use a different cookie-jar location, set `OMNICON_COOKIE_FILE` before
starting the program:

```sh
export OMNICON_COOKIE_FILE=/path/to/archive-cookies.txt
```

## PC and Dreamcast games

Place Windows PC games under `Roms/pc` or use `.exe` files in `Roms/`.
Executables are shown only in the PC Games category and launch with `wine` by
default. Set `OMNICON_PC_LAUNCHER` to use another executable launcher.

`.bin` files are not treated as PC games by extension alone. A matching `.cue`
descriptor is used to distinguish PC `MODE1` media from PlayStation `MODE2`
media; raw sector images without a descriptor fall back to PS1 detection.
Files placed under `Roms/pc` are treated as PC content. Set
`OMNICON_BIN_LAUNCHER` when the default desktop opener is not the appropriate
emulator. If the PC BIN launcher cannot start, OmniCon tries the image with the
PS1 backend as a fallback; a launcher that starts but later rejects a disc
cannot be detected automatically.

For database downloads classified as PC Games, OmniCon prefers a complete CUE
from an archive; otherwise it selects `.bin` or `.exe` content and automatically
writes a missing `MODE1/2352` cue descriptor beside extracted BIN images.
Existing cached `pc_redump` BIN
downloads are repaired when the download cache is loaded.
Nested PC archives are not unpacked automatically; provide an extracted,
playable CUE/BIN disc or executable instead.

## Download storage and favorites

Downloaded games are cached under `Roms/` within a space allotment (default
20 GB). When a new download needs room, the oldest downloads are deleted
first — except **favorites**. Every downloaded game and local Switch 2 game
shows a small star in the top-right corner of its cover in the shell: click it
(or press **F**, or **Y** on a controller, with the game selected) to toggle
the favorite; favorites show a filled gold star. If the download still would
not fit after deleting every non-favorited game, it is cancelled without
deleting anything, and you are asked to unfavorite games or raise the allotment.

REPL commands:

- `storage` — show space used, the allotment, and space held by favorited
  downloads.
- `storage-limit <GB>` — set the total space allotted to downloaded games.
- `favorites` / `unfavorite <n|all>` — list or remove favorites.
- `clear-library` — show only favorites in the library; this hides other games
  without deleting files or database entries.
- `restore-library` — show the full library again. Open `shell` after either
  command; the setting persists across restarts. Store tabs remain browsable.

The allotment and favorites are saved in `saves/download_settings.json`.
Downloaded games managed by OmniCon and local Switch 2 games can be favorited.
Only favorited downloads in OmniCon's cache are protected from cache eviction;
local Switch 2 favorites are saved for library filtering.

## Library pages

The completed work and remaining priorities are tracked in
[the polish roadmap](POLISH_ROADMAP.md), including first-run setup,
provider-specific library discovery, and release acceptance criteria.

The All tab includes Steam Store and Epic Store games as their catalogs load
in the background. Store games also remain available in their respective tabs.
The PC & Xbox filter also includes direct links to the official GOG, EA app,
Ubisoft, and Battle.net stores. No suitable public complete-owned-library or
general catalog APIs have been verified for these providers, so OmniCon opens
their store pages in your browser instead of scraping them or requesting
account credentials.
These links are store discovery shortcuts, not imported or owned game entries;
installed-game detection for these launchers is not currently provided.

The shell shows the library 100 games per page, and cover art is looked up
only for the page on screen, so large catalogs open quickly. Press
**PgUp**/**PgDn** or click the **<**/**>** arrows at the bottom-left to change
pages; moving past the first or last row with the arrow keys, D-pad, or left
stick continues onto the adjacent page. **Ctrl+F** searches every game in the
current tab by title, catalog name, system/source, or stored path/URL, and
shows matches from page 1, loading covers only for the matches being shown.

### Grouped titles and launch sources

Matching game titles now share one tile, with a **sources** badge when several
launch sources are available. Matching ignores capitalization and repeated
whitespace only; edition names, punctuation, and region tags remain distinct.
No game files, database records, or saved identities are merged or deleted.

Press **Enter/A** or double-click a grouped tile to choose its source. Use
arrow keys, D-pad, left stick, or the mouse wheel to navigate; Enter/A or a
double-click confirms, and Esc/B cancels. The chooser identifies the system,
path/page, and whether selecting it launches, downloads, or opens a store.
Favorites (**F/Y**), progress (**P/L3**), and collections (**F3/R3**) in this
chooser apply to the highlighted source. The tile's own controls continue to
apply to its first source.

System, Downloaded, favorites-only, and collection filters restrict which
sources are included. Search matches any included source without hiding the
other sources in its group. Store and account shortcuts remain separate tiles.

### Download feedback

Download failures show the reported reason and the game-specific retry action
in a wrapped notification instead of only saying to check the log. Notifications
last eight seconds; detailed output remains in the terminal. Storage-limit
errors still explain how to free protected space or change the storage limit.
Archive validation remains strict: a clearer message does not bypass unsafe,
encrypted, duplicate, or unreadable archive entries.

### Setup & Activity

The main library offers **Setup & Activity** on first launch. Closing it
remembers that it was shown in `~/.omnicon/setup_seen`; subsequent launches
leave it closed. A failed settings write is reported and may cause it to appear
again. Open it anytime with **F4**, the bottom-right button, or controller
**Back/Select**. Controller Start retains its existing launch behavior.

The **Setup** tab checks save-directory access, the cover cache, the local ROM
directory, download disk space, and optional commands in the background. It
also summarizes the current Steam, Epic/Legendary, and itch.io library/account
states and provides individual official-app setup links for the other
providers. A progress bar, completed-check count, required/optional action
counts, status badges, and check age show what is happening. Provider states
update live; Refresh reruns local checks, including after returning from a
browser handoff. Checks remain advisory: missing optional services do not block
browsing and no accounts are changed.

**Save directory and local files** now checks existing save databases, progress,
collections, download/settings files, and controller configuration, not just
their parent directory. It reports unreadable/read-only files, broken links,
non-file targets, and busy/stale atomic-save staging paths by name. Direct-write
files are opened without truncation; atomic writers also get a temporary
same-directory replacement probe. Read-only atomic targets remain unverified:
Linux may allow replacement, but host read-only attributes or ACLs can block it.
Permission-bit warnings remain visible even when a privileged user can bypass
them. No existing file contents or permissions are changed.

Known native-save directories (`saves/n64/config/save`,
`third_party/libretro/save`, and `.omnicon/atari800/save`) are checked with a
1,024-entry shared scan limit. Linked subdirectories are explicitly unverified rather
than followed; omitted diagnostics and incomplete scans are reported. Correct
ownership/host read-only attributes only after verifying the affected path,
then Refresh. The same bounded audit checks RetroArch's configured
`savefile_directory` and `savestate_directory`, including `~` and
configuration-relative `:/` paths. Missing/default directory settings remain
explicitly unverified; per-core/content overrides are not guessed.
The checks do not certify save-data validity, file locks, quotas or disk-full races.

Selected modern-console sources also receive a **save profile access** row.
PCSX2 checks configured memory-card/savestate folders and enabled card slots
(including folder cards); relative paths resolve against the emulator profile.
RPCS3 checks local users under its mapped `dev_hdd0/home`, not game caches.
Lichii checks a custom save directory or the selected NAND's `user/save`,
respecting portable profiles and Windows path conversion. Native Ryubing
checks its Ryujinx-compatible save directory. Unsupported PS4/PS5 profiles,
Windows Ryubing and unknown wrappers remain unverified. Existing saves are
never rewritten, imported or replaced by these checks.

**Remote library database access (optional)** uses the existing configuration
without prompting. It authenticates and checks the existing `GAMES` table with
a zero-row SELECT and non-executing EXPLAIN INSERT/UPDATE statements.
No data, schema or account grants are changed. Connection/authentication,
missing schema and permission failures are reported with numeric error codes,
not credentials or raw server errors. Client operations use two-second
timeouts, with cancellation and a six-second budget checked between operations;
this is not a hard wall-clock DNS timeout. Unsupported EXPLAIN statements
(including INSERT on MariaDB) remain unverified, not ready. CREATE/DELETE,
read-only server/storage restrictions and future schema changes are not certified.
An unconfigured database remains optional and never blocks local browsing.

When Setup opens, missing runtime tools and default libretro cores are installed
automatically in the background. The scoped `--setup` installer checks curl,
unzip, 7-Zip, RetroArch (respecting its configured launcher), and xdg-utils,
then downloads missing cores from the shared manifest. It does not install
standalone emulator/store clients, change controller settings, or download BIOS,
console keys, or proprietary firmware. Package installation needs root or
noninteractive sudo; unavailable permissions/network access are reported rather
than prompting for a password. Progress appears in Setup and Activity, with a
private full log under `~/.omnicon/dependencies_*.log`. Final output is collected
before reporting completion, including lines without a trailing newline. If
more than 64 KiB remains, Activity shows the tail and an explicit truncation
notice; the full log is preserved. Failed jobs can be retried
from a missing tool/core row with Enter/A. Checks rerun after installation;
an installer exit alone never marks dependencies ready. Jobs have a 15-minute
limit and may finish in the background after the library closes. Set
`OMNICON_AUTO_SETUP=0` to disable automatic installation.

**Cores, BIOS and firmware** names every missing/unreadable default core and the
BIOS filenames required by built-in libretro launchers, using RetroArch's
configured `system_directory`; a later empty setting clears an earlier path
rather than silently reusing it. A directory or empty file does not pass. BIOS
alternatives and destinations are shown explicitly. Linux Switch preparation
checks `Misc BIOS/prod.keys` and firmware `.nca` source files in the newest
exactly named `Firmware X.Y.Z` folder (numeric versions, not backup suffixes).
An empty newest folder is reported instead of using an older dump. Citra's
game-dependent files are reported separately as optional. These are file
checks, not compatibility or firmware-completeness certification. Standalone
firmware still needs completeness/compatibility verification in the emulator.

When a selected title has PS2, PS3, PS4, PS5, Switch, or Switch 2 sources,
Setup adds source-specific launcher/installed-firmware and save-access rows, using the same
executable/core resolution rules as launch. Missing executables open Setup
before an emulator is started. These checks do not block downloads or browsing.
PCSX2 diagnostics read the selected BIOS from its default/snap profile;
RPCS3 checks its installed `dev_flash` module and custom VFS mapping. Lichii
checks profile keys and installed NAND content, respecting its custom NAND
directory and Windows path conversion. Linux Ryubing checks its default
Ryujinx-compatible profile. Checks are read-only and never overwrite saves,
keys, or firmware. Custom launcher wrappers, Windows Ryubing, PS2 core BIOS
selection, and PS4/PS5 firmware layouts remain explicitly unverified where
the active profile cannot be certified. xemu is not covered by these new rows.

The **Activity** tab keeps the latest 100 messages for this application process,
including full details after the eight-second notification expires. New
messages do not change the selected message. Long notifications show a bounded
preview with a reminder to open Activity for the full text.
History is not written to disk
and does not survive an application restart. Recognized password, token,
API-key, authorization, and URL credential fields are redacted. Review copied
diagnostics before sharing them; arbitrary unlabeled sensitive text cannot be
identified reliably.

Steam, Epic and itch.io account messages retain a provider-specific recovery
action in Activity. Enter/A refreshes or resumes sign-in for that provider using
its **current** account state, regardless of the selected game or tab. The action
is disabled while loading; Ctrl+V can paste an awaited Epic/itch.io code from
Activity too. Ordinary messages do not infer actions from their text, and exact
download retries remain separate.

Missing modern-console launchers and executable-inspection errors retain their
console target in Activity. Before a doomed launch, Setup checks that console
and focuses its launcher/firmware row when the background checks finish; there
is no need to search through unrelated save/tool rows. Enter/A on its Activity
message reopens the same console's diagnostics after notification expiry,
even if another game is selected. Pending targeted checks disable setup/help
actions until the correct row is available. Documentation remains accessible
with D once checks finish. Recovery does not launch an emulator/game, change
saves or install proprietary firmware.

Provider refresh failures remain visible in their Setup rows instead of being
marked ready because old games are still available. Existing Steam/Epic/itch.io
entries are kept after failed refreshes; a successful refresh can replace the
old list. itch.io connection/rate-limit failures offer Refresh without forcing
another authorization, while HTTP 401/403 or missing credentials require
sign-in. Tokens are not removed automatically. Epic worker/start failures also
leave the loading state and offer recovery rather than staying stuck.

Use Left/Right or **LB/RB** to change tabs and Up/Down, D-pad, or the left stick
to select an item. **PgUp/PgDn**, the mouse wheel over details, or the right
stick scrolls long text. **C/X** copies the full selected details, **R/Y**
refreshes, and **Enter/A** performs the selected contextual action: load or
refresh a library, start sign-in, paste a returned authorization code, open
setup help, or retry the exact download associated with a failure. Loading
actions are disabled until the operation finishes. **Ctrl+V** pastes the
selected Epic/itch.io authorization code when that provider is waiting.
**D** opens the selected item's documentation separately; **K/L3** copies its
manual setup command when available; copying never executes it. Automatic
runtime dependency installation is the separate workflow described above.
Other messages provide guidance rather
than a guessed retry. **Esc/B** or the Close button returns to the library
without changing its selection or search.

Browser handoffs show Opening, Accepted, or an explicit failure. OmniCon
minimizes so the default browser can appear in front; return with Alt+Tab or
the taskbar. Failed handoffs restore the library. Under WSL, Windows
PowerShell passes URLs literally, preserving percent-encoded paths and
authorization parameters. Accepted means the browser opener succeeded, not
that the page loaded or sign-in completed; foreground placement still depends
on Windows and the browser.

## itch.io owned library

The **PC & Xbox > itch.io** filter includes a **Sign in to itch.io** tile,
your purchased/claimed games after authorization, and an **Open itch.io**
store shortcut. Owned games also appear in **All**, support collections and
progress markers, and show an **OWNED** badge. Selecting a game opens its
official itch.io page in the browser; automatic installation and launching
local itch app games are not implemented.

OAuth requires a registered OmniCon application. Its public client ID is
shared by installations; every user authorizes separately and gets a private
token. No registered client ID is bundled yet. The application maintainer must
register one at <https://itch.io/user/settings/oauth-apps>, with callback URI
`urn:ietf:wg:oauth:2.0:oob`, and supply its ID at launch:

```sh
export OMNICON_ITCH_CLIENT_ID="public-client-id"
./omnicon_repl
```

Select **Sign in to itch.io**, approve the `profile:owned` permission in your
browser, copy the displayed authorization code, and select the tile again or
press **Ctrl+V** in All or the itch.io filter. Codes expire after ten minutes.
This uses PKCE without a client secret; never paste access tokens into chat.
The resulting token is stored privately (mode 0600) in
`~/.omnicon/itch_token`; existing authorization reloads the library on startup.
Select **Refresh itch.io library** or press **F5** in the itch.io filter to
reload it. Errors retain the previous library and appear in the shell.

The API returns keys for published games from purchases, claims, bundles, and
gifts. OmniCon fetches every page until an empty page and groups repeated keys
by game ID. Unpublished games, non-game assets, and bundle games with no
download key returned by the API are not included. Revoke OmniCon access in
itch.io account settings and remove the local token file to disconnect.

## Game progress

Click the marker at the top-left of a game cover, press **P**, or press the
controller's **left stick** while the game is selected to cycle through
unmarked, **in progress** (yellow border), and **complete** (green border).
Cycle again to clear the marker. Progress is saved locally in
`saves/game_progress.txt` and does not affect downloads or achievements.

## Custom collections

Select **Collections** in the shell's filter bar, press **F3**, or press the
controller's **right stick**. Choose **New** and type a name, then select a
collection's name to open its tab. To add or remove a game, select it in the
library, open Collections, and choose **Add/Remove** beside the collection.
Games may belong to multiple collections. Use the same menu to delete a
collection (confirmation required); this never deletes games. The menu also
supports arrow keys, Enter, Space and Delete, or the controller D-pad, A, X
and Y. Collection names require a keyboard.

Collections are saved locally in `saves/game_collections.txt`.

## Game titles

Catalog titles retain sequel numbers, punctuation, and region/version tags;
local ROM titles also retain numbered parts such as `(2)` and `(Part II)`.
When the catalog is available, downloaded games matched to its entries retain
their catalog titles and cached cover art when the library is reloaded.
Names previously truncated at a period are recovered from the source filename
when possible. This does not modify the database. The REPL command
`db-rename-from-url` rewrites database names from source filenames, including
custom names; back up the database before using it.
Macros assigned to an old, truncated title may need to be reassigned.

## Macros (Create Macro)

OmniCon can record and play back input macros for **any** console — built-in
emulator backends and external launchers alike — because input is injected at
the OS level with [PyAutoGUI](https://pyautogui.readthedocs.io/).  Macros are
JSON files in `saves/macros/` and are executed by `scripts/macro_engine.py`.

Open the **Macro Studio** with **F2** (or **Ctrl+M**) in the game shell, or
with the `macro` command in the REPL.  F2 is a *global* hotkey: it works even
while an emulator window has focus (via an XInput2 raw-key listener on
X11/XWayland; on pure Wayland the in-shell F2/Ctrl+M still work).

The studio opens as a **borderless, always-on-top, semi-transparent overlay**
that floats over the game — the game and shell stay open and visible behind
it, so you never close anything to build a macro.  Opening the studio
**pauses** a running external game (SIGSTOP to its process group); press
**G** to resume the game while keeping the overlay open (live mode — handy
for watching pixels while building a trigger), and **G** again to re-pause.
Press **O** to cycle the overlay opacity (100% / 92% / 80% / 65%) so you can
see more or less of the game through the panel.  Closing the studio (Esc)
resumes the game if you left it paused.

Two kinds of macros:

* **Timeline** — a list of actions (key press/hold/release, mouse click/move,
  wait, type text) played back in order, optionally looping.
* **Trigger** — a condition that fires a list of actions:
    * **Pixel** — the pixel at (x, y) matches a colour within a tolerance.
    * **Button** — a keyboard key or mouse button is pressed.

Each macro can be scoped to a specific system and/or game, or left at `any` to
apply everywhere.  When a game is launched, every enabled macro that matches
starts automatically; the engine stops when the shell session ends (or press
**S** in the studio to stop it manually).

### Colour matcher

The trigger editor's **Pick pixel & colour** tool captures a pixel's position
and colour.  It draws **no overlay**, so the colours on screen are exactly
what the game renders — the captured value is safe to use in a pixel trigger.
Hover the mouse over the pixel and click (or press Enter in the terminal).

### Requirements

```sh
pip install pyautogui pynput
```

`pyautogui` is required for all macros; `pynput` adds button triggers and
click-to-pick (without it, pixel triggers and timelines still work and the
picker falls back to Enter-to-capture).

## BIOS files

NES games launched from the library use RetroArch with an NES-specific override
that disables video vsync and keeps synchronous audio for smoother pacing. This
can introduce screen tearing; other systems' settings are unchanged.
For NES, the controller's A and B bindings are swapped relative to the shared
RetroArch layout so controller A activates NES A and controller B activates NES
B. This uses the current player bindings, without changing keyboard controls or
the shared controller configuration.

PS1 games launch through RetroArch and SwanStation with its OpenGL renderer;
set `OMNICON_SWANSTATION_CORE` to override the bundled core. RetroArch uses
its own controller settings and save files; existing OmniCon PS1 save states
are not automatically transferred. Memory cards and save states are stored in
`saves/ps1/memory-cards/` and `saves/ps1/states/`, respectively. Existing
RetroArch SwanStation saves can be copied from its `saves/SwanStation/` and
`states/SwanStation/` directories into those folders while RetroArch is closed.
Hardware acceleration depends on the system's OpenGL driver.
The PS1-specific configuration disables video vsync and uses synchronous audio
with a 128 ms buffer to improve pacing for 50 Hz games on 60 Hz displays.
It uses the dedicated `retroarch_ps1.opt` instead of saved per-core options,
precompiles shaders before play, and enables software VRAM readbacks to address
missing textures while keeping OpenGL rendering on the GPU. Shader compilation
can add startup time. These overrides are not saved into the main RetroArch
configuration.
PS1 renderer diagnostics are written to `saves/ps1-logs/retroarch.log`.
Look for SwanStation's `Renderer = OpenGL` and RetroArch's GPU renderer name;
`llvmpipe` or `softpipe` indicates a software graphics driver.
RetroArch launches without the Mesa GL and GLSL version overrides used by the
in-process 3DS backend, so cores see the GPU driver's actual capabilities.

The supplied RetroArch configuration uses `Misc BIOS/` for PS1 BIOS files.
The integrated PS2 backend also uses that folder if it exists. Extract compressed BIOS
archives into that folder first; libretro cores cannot read BIOS files directly
from a `.7z` archive. If the folder is absent, the PS2 backend uses
`third_party/libretro/system/`.

When OmniCon launches standalone PCSX2, RetroAchievements are configured in
PCSX2's Settings under Achievements. Enable them and sign in there; supported
games can earn achievements. PCSX2 stores the login token in its own persistent
configuration after a successful sign-in, so it need not be entered on every
launch. The in-process PS2 libretro backend does not provide RetroAchievements
integration.

RetroArch achievements are enabled for supported cores and games. Sign in
under RetroArch's Settings > Achievements; a free RetroAchievements account
is required. OmniCon preserves the local RetroArch username and login token
when syncing its settings. Keep those credentials private and do not add them
to the repository. Hardcore mode is disabled by default so save states remain
available. RetroAchievements support depends on the selected emulator and game.
NES, SNES, Game Boy, Game Boy Color, Game Boy Advance, Nintendo DS, Nintendo
64, Atari 2600 and Genesis now launch through RetroArch so that supported games
can earn achievements. Run `scripts/fetch_emulators.sh` to install missing
cores. Existing in-process saves remain in OmniCon's save database but are not
automatically transferred to RetroArch; RetroArch uses its own saves and
controller settings. Other in-process backends do not gain achievement support
from this setting.

RetroArch stores in-game saves and save states in its existing `saves` and
`states` directories under `~/.config/retroarch/`. Other external emulators use
their own profiles, and save-state support varies by emulator and core.
OmniCon's in-process save states use `saves/saves.db`; a corrupt or unreadable
database is not overwritten, and write failures are reported in the terminal.

For library achievement bars, create `~/.omnicon/retroachievements.conf`
with `username=YOUR_USERNAME` and `api_key=YOUR_WEB_API_KEY` on separate
lines. Obtain the **Web API key** from your RetroAchievements account control
panel; it is separate from the emulator login token. Keep the file private
with `chmod 600 ~/.omnicon/retroachievements.conf` and do not share the key.
Run `sh scripts/setup_rcheevos.sh` once to install the pinned, upstream
RetroAchievements hashing library. OmniCon identifies local games by their
content hash and refreshes progress after a game exits. System game lists are
cached for seven days. Unrecognized or unsupported images, non-arcade compressed
archives, and games without achievement sets have no bar. Some disc formats
(including CHD) cannot be identified by the bundled default disc reader.
Progress bars do not themselves enable achievements in an emulator.
Arcade progress includes FinalBurn Neo games listed under IGS PGM, Sega System
16 and Sega System 32 as well as the generic arcade and CPS categories.

Famicom Disk System uses Mesen, PC Engine CD uses Beetle SuperGrafx, and Neo Geo
AES/MVS use FinalBurn Neo for achievement support. Install missing cores with
`scripts/fetch_emulators.sh`. Famicom Disk System requires `disksys.rom`, PC
Engine CD requires `syscard3.pce`, and Neo Geo requires a compatible
`neogeo.zip` BIOS in the RetroArch system directory or its `fbneo/` subdirectory.
These games launch fullscreen with the shell hidden until the emulator exits.
They use the existing RetroArch player bindings in `retroarch_controller.cfg`;
use `remap player2` in OmniCon to recalibrate the second player if needed.
FinalBurn Neo also requires matching arcade ROM sets; select an AES BIOS in its
Neo-Geo mode core option for home-console play. Existing saves are not moved
when cores change and save states may be incompatible. The previous cores can
be selected with `OMNICON_FDS_CORE`, `OMNICON_PCECD_CORE`,
`OMNICON_NEOGEOAES_CORE` and `OMNICON_NEOGEOMVS_CORE`, but may not support
achievements. See the [supported emulator list](https://docs.retroachievements.org/general/emulator-support-and-issues)
and [unsupported cores list](https://docs.retroachievements.org/developer-docs/unsupported-emulators-and-cores).

On WSL, sign in separately in Windows Dolphin's Achievements settings for
supported GameCube and Wii games. OmniCon disables Dolphin dual-core mode
while launching games because RetroAchievements does not support it; this can
reduce performance. Standalone PCSX2 requires its own separate sign-in.
For the PCSX2 Snap on WSLg, OmniCon preserves the WSLg PulseAudio server
through the Snap's launcher so audio plays through the Windows host.

Satellaview games may require `BS-X.bin` in RetroArch's system directory
(`Misc BIOS/` with the supplied configuration). OmniCon warns if it is missing.

Dreamcast files can be placed under `Roms/dreamcast`. OmniCon launches them
through RetroArch and the Flycast libretro core:

```sh
export OMNICON_FLYCAST_CORE=/path/to/flycast_libretro.so
```

The default core path is `third_party/libretro/flycast_libretro.so`. The
launcher appends `retroarch_flycast.cfg`, which points RetroArch at `Misc BIOS`
and uses borderless windowed fullscreen so Dreamcast games fit the display.
All RetroArch launches also append `retroarch_gpu.cfg`, which forces
`video_driver = "vulkan"` and GPU index `0` so cores do not start with software
rendering defaults.
The Dreamcast child process also prefers the system WSL graphics libraries to
avoid an NVIDIA/Mesa Wayland symbol mismatch seen with some AppImage setups.
Use a current RetroArch frontend; older versions may crash while loading CHD
media even when the CHD and firmware are valid. Set
`OMNICON_DREAMCAST_LAUNCHER` if RetroArch is installed under another command.
Dreamcast archive downloads should contain a `.gdi`, `.cdi`, or `.chd` entry
and any required track files.

## Cover art for database games

`scrape-db-covers [max-covers] [dry-run]` (at the `omnicon>` prompt) fetches
box art for every Oracle DB game that has no cover yet and saves it to
`saves/covers/<system>/<game name>.jpg`, where the shell looks for it. Images
come from the libretro thumbnail library (no account or API key) and are
deliberately small and low quality: at most 250 px on the longest side, JPEG
quality 30 (about 7 KB each, so a full run is a few hundred MB). Only games in
the Oracle DB are scraped, and games that already have a cover are skipped, so
the command can be stopped and re-run. Use `dry-run` to see how many games would
match, or a number to download only that many.

Open `shell` afterwards to see the covers, or press **F6** in an open shell to
load covers downloaded in another terminal for the page on screen (other pages
pick them up when first opened). Games the source has no art for
(Japan-only releases, DLC, Nintendo Switch and other systems it does not cover)
keep the coloured placeholder; their names are listed in
`saves/db_covers_unmatched.tsv`. The script needs Python 3 and Pillow
(`pip install pillow`). `--quality`, `--max-size` and `--allow-title-screens`
can be passed when running `scripts/scrape_db_covers.py` directly.

## NES save states

While a built-in NES game is running, press **2** to save a state or **1** to
load it. OmniCon keeps one state per ROM in its save database; the latest state
is also restored automatically the next time that game is launched.

## Steam library

OmniCon automatically loads Steam's most recently used account in the background
when a saved API key is available. To switch accounts, sign in through Steam and
restart OmniCon. OmniCon never prompts for Steam credentials.
Steam's local history identifies the last account used, not proof of an active
login. If Steam has no unambiguous recent account, sign in and restart OmniCon.

OmniCon lists games and demos installed on the computer, owned games and demos
returned by the Steam Web API, and the selected account's **non-Steam games**
(*Add a Non-Steam Game*).
Owned games appear before artwork and achievements finish loading. Steam may
omit games or demos when Game details or playtime are private, or when they are
not returned by the API; check the selected account and its privacy settings if
the library is incomplete.
Installed Steam cover artwork also downloads in the background after the shell
opens.
Installed games may include titles belonging to another account. Owned games
and achievements require a Steam Web API key and a public Game details setting.
OmniCon first uses the selected account's
`~/.omnicon/steam-<SteamID64>.conf` key; otherwise, it uses the optional local
default `steam_api_key` in `~/.omnicon/steam.conf`. Keep these files private
(`chmod 600 ~/.omnicon/steam.conf`) and never distribute it. The restored
repository file is not used. If neither key exists, only installed games and
shortcuts are loaded. Non-Steam games are read from
`userdata/<id>/config/shortcuts.vdf` in your Steam folder (Linux paths,
`STEAM_ROOT`, or a Windows install under `/mnt/<drive>/Program Files (x86)/Steam`
in WSL), use any custom artwork from `config/grid/`, and launch through Steam
like the rest. Steam must be installed on the machine OmniCon runs on.

Steam and Xbox tiles show a progress bar and percentage of achievements
earned (gold at 100%). Steam percentages come from the Web API
(`GetPlayerAchievements`); your Steam profile's **Game details** must be set to
Public or Steam refuses the request (OmniCon prints a warning). They are cached
in account-specific `saves/steam_achievements.tsv.<SteamID64>` files. Xbox
percentages come from your Xbox Live
title history (achievements earned, or gamerscore progress for newer titles), so
only titles you have launched show a bar. Games without achievements show no bar.

## Online play

In the game library, select a title and press **N** (or controller **X** where
it is not already used for a library refresh). For systems launched through
RetroArch, choose **Host** or **Join**. Join accepts a hostname or IP address,
optionally followed by `:port`; the default port is 55435. IPv6 addresses use
brackets, for example `[2001:db8::1]:55435`. Hosting over the internet may
require making that port reachable through your firewall/router. Check
RetroArch's public-lobby and password settings before hosting. The other
players need matching game content, core, firmware, and core settings. Netplay
is provided by RetroArch; the selected libretro core must itself support
netplay.

For consoles not currently launched through a netplay-capable RetroArch core,
OmniCon opens setup information for a free alternative where one is available:

| Console(s) | Free service / feature |
| --- | --- |
| GameCube | Dolphin Netplay |
| Wii | Wiimmfi |
| 3DS, Wii U | Pretendo Network |
| PlayStation 3 | RPCN in RPCS3 |
| PlayStation 2, PSP, Xbox 360 | XLink Kai (only games with compatible LAN/System Link play) |
| Original Xbox | Insignia (supported games and setup required) |

These are setup handoffs, not automatic emulator configuration or a guarantee
that every game is supported. Some require account registration, console
modifications, compatible emulator versions, or title-specific setup. OmniCon
does not enable online play for systems without a verified free backend.

## Additional console families

The library also recognizes Sega Master System, Game Gear, Saturn; Nintendo
Wii, Wii U, and Switch; PlayStation Portable and Vita; Xbox and Xbox 360; Atari
7800, Lynx, and Jaguar; TurboGrafx-16 / PC Engine; ColecoVision; and
Intellivision. Put games in the matching `Roms/` subfolder (for example
`Roms/saturn`, `Roms/psp`, or `Roms/xbox360`) when the file extension is
ambiguous, such as `.iso`, `.chd`, or `.pkg`.

OmniCon passes PS3 `.iso` images directly to RPCS3. For an encrypted disc
dump, place disc keys in a `Misc BIOS/Sony - PlayStation 3 - Disc Keys...`
directory using full release filenames, including region and revision tags.
OmniCon matches the complete ISO name and creates a symbolic link to the
key beside the image; it never replaces an existing `.key` or `.dkey` sidecar.
Alternatively, supply the matching sidecar yourself. RPCS3 validates the key;
OmniCon does not obtain or generate keys. Previously cached PS3 game folders
are not used for ISO launches and may be retained.
On WSLg, the RPCS3 Snap uses X11 and the WSLg PulseAudio socket to avoid
the Snap desktop wrapper's incompatible display and audio defaults. When WSL's
D3D12 device and runtime are available, it also selects Mesa's D3D12 OpenGL
driver; select OpenGL in RPCS3's GPU settings to use it. Set
`OMNICON_PS3_WSL_D3D12=0` to disable that driver selection. RPCS3's Vulkan
device list can still include llvmpipe even when OpenGL uses the GPU; check
`GL RENDERER` in RPCS3's log for the active OpenGL device.

Xbox 360 games can be a single image (`.iso`, `.zar`, `.xex`, `.dcd`), a game
folder containing `default.xex`, or a Games on Demand package. Downloaded Xbox 360
archives are extracted whole: multi-file games go into their own
`Roms/xbox360/<name>/` folder, which the library scans for the file to launch.
Windows PC installer discs are not Xbox 360 games and cannot run in Xenia.
Catalog entries tagged as Xbox 360 add-ons or title updates remain in the
database but are hidden from the shell. Selecting a game queues matching
add-ons alongside it. Matches use catalog names on a best-effort basis, so
entries without recognizable game names may not be included. On selecting the
game after download, OmniCon extracts STFS add-ons into Xenia's content
directory, including their license metadata, without overwriting existing
content. Install the extractor in the distribution running OmniCon with
`scripts/install_deps.sh --xbox360-content`. Selecting the game again retries
missing downloads. A package title ID is checked against the base game when the
base is itself an STFS package. Compatibility and content licenses remain
subject to Xenia and the game. Extracted content occupies additional space in
Xenia's content directory and is not removed when the download cache is evicted.

On WSL, run OmniCon and Xenia in a distribution with glibc 2.38 or newer
(such as Ubuntu 24.04); install dependencies in that distribution with
`scripts/install_deps.sh --build` and `scripts/install_deps.sh --runtime`.
Alternatively, install Xenia in the newer distribution using
`scripts/install_deps.sh --xenia` and set `OMNICON_XENIA_WSL_DISTRO` to its
distribution name. In this mode the game and Xenia content directory must
both be on a shared `/mnt/<drive>/` mount.
Alternatively, put `wsl_distro=Ubuntu-24.04` and
`content_root=/mnt/c/path/to/xenia-content` on separate lines in
`~/.omnicon/xenia.conf`; this works even when the launching shell did not
inherit environment variables. Environment variables override these settings.
Setting `OMNICON_XBOX360_LAUNCHER` also overrides the configured WSL distro
unless `OMNICON_XENIA_WSL_DISTRO` is explicitly set.
If WSL Vulkan offers only llvmpipe, use Windows Xenia with native Direct3D 12
instead: extract the official Windows Canary release into
`third_party/xenia-windows/` and set `launcher` in `~/.omnicon/xenia.conf` to
the absolute path of `scripts/xenia_windows.sh`, with the shared `content_root`
setting retained. Remove `OMNICON_XENIA_WSL_DISTRO` from the launching environment.
The wrapper converts game and content paths to Windows paths and uses native
XAudio2 audio. It requires the game and content directory to be Windows-accessible.
It resets emulation speed to 1x on each launch. Xenia's CPU time-scalar controls
can change speed during play; `@2.00x` in the window title means double speed.
The wrapper also skips title updates whose signatures do not match the game
executable, rather than applying a potentially crash-inducing patch. Matching
updates still load, and installed update files, DLC, and saves are retained.
For Games on Demand bundles, add-on installation prefers a same-named DLC
package beside the game in `<title-id>/00000002`, and the single bundled title
update in `<title-id>/000B0000`, over separately downloaded copies. This keeps
bundled versions together; Xenia still checks title-update compatibility.
Per-game settings belong in `third_party/xenia-windows/config/<title-id>.config.toml`
to avoid changing timing or rendering for other Xbox 360 games.
For a custom Xenia launcher or customized Xenia storage, set
`OMNICON_XENIA_CONTENT_ROOT` to the existing Xenia content directory; OmniCon
passes that same path to Xenia. This preserves saves in that content directory.
The same variable is required for the cross-distribution WSL launcher.

Each launcher-backed console has its own `*ConsoleLauncher.cpp` implementation.
`GameShell` only selects the appropriate console launcher; shared RetroArch and
external-process handling lives in `ConsoleLaunchers.cpp`.

**GameCube and Wii on WSL:** OmniCon launches portable **Windows Dolphin** with
Direct3D 11 and native Cubeb audio, starting games fullscreen. This bypasses the WSL/GLon12 rendering
corruption without sacrificing emulation speed. From Windows PowerShell, run
`.\scripts\setup_dolphin_windows.ps1` once (requires 7-Zip). It downloads the
official Dolphin 2609 archive, verifies its SHA-256, and extracts it into
`third_party/dolphin-windows/`; there is no system-wide installation.
Set `OMNICON_DOLPHIN_WINDOWS_EXE` to use another Windows Dolphin executable
(Windows or WSL path). Missing setup or launch failures are reported, not
silently redirected to the broken WSL graphics path.

Native settings live in `saves/dolphin-windows/User/Config/`, separate from
libretro's settings. Windows junctions share the existing `User/GC` memory cards
and `User/Wii` NAND under `third_party/libretro/save/`, so progress is not copied
back and forth or replaced by an older save. Setup refuses to replace conflicting
save folders and preserves existing native configuration on reruns. Do not run
native and libretro Dolphin simultaneously against these shared saves.

Initial native controls include keyboard, player-one XInput, and SDL Nintendo
Switch Pro Controller bindings. GameCube uses arrows for the main stick/D-pad,
keypad 8/4/5/6 for the C-stick, X/Z/A/S for A/B/X/Y, Return for Start, W for Z,
Q/E for L and R for R. Wii uses mouse pointing, left/right clicks for A/B,
middle click to shake, X/Z/A/S for A/B/1/2, Return/right Shift for +/-,
I/J/K/L for the Nunchuk stick and Q/E for C/Z. The controller's left trigger
uses Dolphin's built-in Motion Simulation / Swing Forward, not physical
gyroscope or accelerometer input. Squeezing past halfway produces a full-strength
Nunchuk thrust instead of scaling its strength with trigger pressure; release
the trigger between thrusts. This does not move the joystick or press Z.
Wii extension and individual game
controls can be changed in Dolphin. Native bindings are independent of OmniCon's
libretro control-rebinding screen; to customize them, run
`bash scripts/dolphin_windows.sh` without a game and open **Controllers**.
Other controller models or additional players may need configuration there.
Escape stops a game and batch mode returns to OmniCon. Native launches are
serialized to prevent two OmniCon Dolphin sessions from writing saves at once.
`make test-dolphin-launcher` checks routing, paths, errors and save preservation.
From Windows PowerShell, `.\tests\dolphin_setup_test.ps1` checks save junctions,
setup reruns and conflicting-folder protection using temporary data.

On Linux outside WSL (or with `OMNICON_DOLPHIN_LIBRETRO=1` for troubleshooting),
GameCube uses the Dolphin libretro backend in an isolated OmniCon process so
the shell's cached software OpenGL driver cannot disable GPU acceleration.
Keyboard/controller bindings are carried into the child process. The
controller's left stick controls the GameCube stick, the right stick controls
the C-stick, and the triggers control L/R; the right shoulder is Z and the left shoulder also
presses L. On keyboard, the arrow keys control the main stick and keypad
8/4/5/6 control the C-stick; the configured directional keys remain the D-pad
(so arrow keys operate both if they are also configured for the D-pad).

GameCube progress is saved by the game itself to Dolphin's emulated memory card
(`third_party/libretro/save/User/GC/<region>/Card A/`); OmniCon no longer
stores or restores whole-machine savestates for GameCube. Existing legacy
states are retained in the save database but are not loaded. Core options are read from
`.config/retroarch/config/dolphin-emu/dolphin-emu.opt`. Rendering uses the GPU
OpenGL driver; set `OMNICON_GAMECUBE_SOFTWARE_GL=1` to force Mesa llvmpipe, or
`OMNICON_GAMECUBE_LOG=1` to print the core's log.
GameCube uses the core's frame clock rather than display vsync, keeping
emulation and audio at their intended speed independently of the desktop
refresh rate. Audio uses the shared buffered callback output, avoiding SDL's
small queued-audio thread stack and prebuffering playback to absorb brief stalls.
Run `make test-gamecube-launch` with a working OpenGL display (including WSLg)
to check isolated launch, custom controls, audio delivery and input handling.

RetroArch systems use an installed core or a core placed in
`third_party/libretro/`. Set `OMNICON_RETROARCH_LAUNCHER` if the RetroArch
executable is not named `retroarch`.

**Switch and Switch 2:** Run `bash scripts/install_deps.sh --lichii` to install
or update the official [Lichii](https://github.com/zortos293/Lichii/releases)
PGO build. Close Lichii before updating. On WSL, OmniCon uses the Windows build
in `third_party/lichii-windows` for access to the host GPU; native Linux
requires glibc 2.39 or newer. Alternatively put
`lichii` on PATH or set `OMNICON_SWITCH2_LAUNCHER` to its executable. OmniCon
prefers it for Switch games too; set
`OMNICON_SWITCH_LAUNCHER` to keep using a specific Switch emulator. Without
Lichii, Switch falls back to Ryubing; Switch 2 reports a launch error.
When launching Lichii, OmniCon hides its library and restores it when Lichii
exits or fails to start.
Lichii is experimental and compatibility varies by game. Configure its own
keys, firmware, controls and saves; Ryubing profiles are not automatically
shared. Back up existing saves before migrating. Use your own legally obtained
games and system files. Open Lichii once to complete its initial profile setup.
A Windows `.exe` game is not a Switch game image.

Put Switch 2 games in `Roms/switch2/` or label database entries
`Nintendo Switch 2`; Switch and Switch 2 share file extensions, so unlabelled
files in the flat ROM directory remain classified as Switch. Decomped Switch 2
game folders in `Roms/switch2/` are scanned for a `.main` executable (or
extensionless `main`) and launch that file with Lichii.
Switch 2 ZIP/7z/RAR downloads retain their folder structure. They must contain
one executable or supported game package, or a single `base/exefs/main`
alongside sibling `updates/` and `dlc/` folders. OmniCon selects the base
executable; it does not install or merge the updates and add-ons. Archives
require `7z` for safe inspection. Previously cached shader-only downloads need
to be downloaded again. Neither extraction nor locating an executable
guarantees compatibility.
The Windows Lichii profile is stored in `%APPDATA%/lichii` (unless a portable
`user` folder is used). Its keys and firmware must be installed through Lichii
from system files you are authorized to use. Do not commit the profile: it may
contain keys, saves and other private settings.

The Game Boy, Game Boy Color and Game Boy Advance tabs remain separate while
using mGBA's multi-system RetroArch core. Other hardware compatibility does not
necessarily imply emulator compatibility (for example, 3DS emulators do not
generally run DS games).

The repo's `.config/retroarch/` directory is the single source of truth for
RetroArch settings (frontend config and per-core options such as
`config/dolphin-emu/dolphin-emu.opt`). On startup OmniCon mirrors that tree
into the live RetroArch config directory (`$XDG_CONFIG_HOME/retroarch`, or
`~/.config/retroarch`), so the same settings apply on every device the repo is
cloned to. The sync is skipped while
RetroArch is running (RetroArch rewrites its own config on exit). Edit the
files under `.config/retroarch/` and commit them to change settings
permanently; changes made inside the running RetroArch UI are overwritten on
the next launch, except for RetroAchievements login credentials.

On WSL, the USB controller bridge requests 1 ms Windows timer resolution while
it runs so its 4 ms input polling interval is not rounded up by the default
Windows timer. This can increase power use. Restart the controller bridge
after updating it (restarting OmniCon alone may leave the old bridge running);
timer errors are logged to `/tmp/omnicon_bridge.log`.
Nintendo Switch Pro controllers use SDL's HID driver instead of Windows WinMM;
install `pygame` in the Windows Python used by the bridge (`python.exe -m pip
install pygame`). If it is unavailable, the bridge logs an error and does not
forward unreliable WinMM input from that controller. Other controllers continue
using XInput or WinMM. Connected controllers can all navigate the shell.
Controller setup runs automatically when no saved mapping is available. Once
configured, startup uses the saved mapping; press **F1** to remap it.
If the shell window stays black while OmniCon was started in a terminal, press
**Ctrl+Q** in that terminal to resume output paused by **Ctrl+S**.

Per-system core paths can be overridden:
| System | Core environment variable | Default core filename |
| --- | --- | --- |
| Master System | `OMNICON_SMS_CORE` | `genesis_plus_gx_libretro.so` |
| Game Gear | `OMNICON_GAMEGEAR_CORE` | `genesis_plus_gx_libretro.so` |
| Saturn | `OMNICON_SATURN_CORE` | `mednafen_saturn_libretro.so` |
| Wii | `OMNICON_WII_CORE` | `dolphin_libretro.so` |
| PSP | `OMNICON_PSP_CORE` | `ppsspp_libretro.so` |
| Atari 7800 | `OMNICON_ATARI7800_CORE` | `prosystem_libretro.so` |
| Atari Lynx | `OMNICON_LYNX_CORE` | `handy_libretro.so` |
| Atari Jaguar | `OMNICON_JAGUAR_CORE` | `virtualjaguar_libretro.so` |
| TurboGrafx-16 / PC Engine | `OMNICON_PCENGINE_CORE` | `mednafen_pce_libretro.so` |
| ColecoVision | `OMNICON_COLECO_CORE` | `bluemsx_libretro.so` |
| Intellivision | `OMNICON_INTELLIVISION_CORE` | `freeintv_libretro.so` |

For Wii outside the native Windows route (Dolphin core), default Wiimote bindings map IR cursor movement to the
mouse (X/Y movement) and A/B to mouse left/right clicks.

Wii U, Switch, Vita, Xbox, and Xbox 360 launch through external emulators:
`cemu` (`OMNICON_WIIU_LAUNCHER`), `Ryubing` (`OMNICON_SWITCH_LAUNCHER`),
`Vita3K` (`OMNICON_VITA_LAUNCHER`), `xemu` (`OMNICON_XBOX_LAUNCHER`), and
`xenia_canary` or `xenia` (`OMNICON_XBOX360_LAUNCHER`) respectively. Install and configure those
emulators, firmware, and keys as required by their projects. For Switch,
download Ryubing (the community Ryujinx fork) from
https://git.ryujinx.app/ryubing/ryujinx/releases and put the `Ryubing`
executable on your `PATH` (or point `OMNICON_SWITCH_LAUNCHER` at it).

OmniCon requests fullscreen for these emulators and keeps the library open
behind them, so it remains visible when they close. Built-in emulators that
require SDL cleanup use a separate fallback screen until the library is
restored. Desktop focus remains subject to the operating system and emulator.

N64 uses the system SDL audio driver by default. Set `OMNICON_N64_AUDIO` to
choose another SDL audio driver; `dummy` disables sound if an audio backend
causes stalls. N64 uses hardware OpenGL when available rather than inheriting
the 3DS software-rendering settings. Set `OMNICON_N64_SOFTWARE_GL=1` to retain
those settings when troubleshooting graphics.

**Switch keys:** place your console's `prod.keys` (and optionally
`title.keys`) in the repo's `Misc BIOS/` folder.  On launch, OmniCon
automatically links them into Ryubing's profile (`~/.config/Ryujinx/system/`
and `~/.config/Ryubing/system/`) so the emulator finds them — it never
overwrites a keys file you installed yourself.

**Switch firmware:** drop the dumped firmware into `Misc BIOS/Firmware X.Y.Z/`
(a flat folder of `.nca` files).  On launch, OmniCon installs the newest such
folder into Ryubing's `bis/system/Contents/registered/` directory (the layout
Ryubing actually reads), so the emulator stops reporting missing firmware.
Files already installed are skipped, and the originals in `Misc BIOS/` are
left untouched.  The Windows-native build (`Ryubing-win`, used on WSL2) reads
its own Windows profile and is not touched. Xbox One and Xbox
Series have no emulator backend; their games come from Xbox Cloud Gaming instead
(see below).

### Toys-to-life (Skylanders, Disney Infinity, amiibo)

A separate bridge app simulates toys-to-life hardware — the Skylanders
Portal of Power, the Disney Infinity base, and amiibo (NTAG215) tags — so
games that need physical toys are playable with figure dumps you own.
Launching a matching title (Skylanders / Disney Infinity on Wii, PS3, Wii U,
Xbox 360, or Switch) starts the app automatically and stages the selected
figures into `toys_bridge/active/<system>/` for the emulator's own emulated
portal/base/NFC support. Amiibo figures are staged for Wii U, Switch, Switch 2,
and 3DS when the bridge app is already running; Lichii users can select the
staged dump from its NFC/amiibo scan flow. Run
`python3 toys_bridge/bridge_app.py` to place or swap figures. See
[toys_bridge/README.md](toys_bridge/README.md) for the protocol, emulator setup,
and figure library layout.

### Xbox One and Xbox Series X|S (Xbox Cloud Gaming)

OmniCon can list the games available to your Microsoft account on Xbox Cloud
Gaming (xCloud) and open them in your browser. Games appear under the **XONE**
(Xbox One) and **XSX** (Xbox Series X|S) filters, with box art.

1. Open the **PC/Xbox** menu in the shell header and pick **Xbox One** or
   **Xbox Series X|S** (also the `XONE` / `XSX` filters). While you are not
   signed in, the list shows a sign-in prompt: press Enter / A (or click) and
   the shell shows a short code and a `microsoft.com/link` address. Enter the
   code on any phone or PC and sign in; the library loads when you finish.
   Esc / B cancels. You can also run `xbox-login` at the OmniCon prompt
   (`xbox-logout` removes the sign-in). The sign-in is stored in
   `~/.omnicon/xbox_cloud_tokens.json` (owner-only permissions). If a signed-in
   list is empty, Enter / A refreshes it and S / Y signs in again.
2. The library is cached in `saves/xbox_cloud_library.json` and refreshed after
   12 hours; if Xbox is unreachable the cached list is used.
3. Selecting a game opens `https://www.xbox.com/play/launch/game/<product id>`
   with `cmd.exe /c start` under WSL or `xdg-open` elsewhere. Xbox Cloud Gaming
   needs a browser that xbox.com supports and, for most games, Game Pass
   Ultimate. Your Microsoft account needs an Xbox profile (gamertag).

No app registration is required. Optional settings go in
`~/.omnicon/xbox.conf` (one `key=value` per line, `#` for comments); the
matching environment variable, when set, wins:

| Key | Environment variable | Meaning |
| --- | --- | --- |
| `scope` | `OMNICON_XBOX_CLOUD_SCOPE` | `mine` (default) or `all` cloud-playable titles (your history games are always included) |
| `launcher` | `OMNICON_XBOX_CLOUD_LAUNCHER` | Browser command, for example `microsoft-edge` |
| `client_id` | `OMNICON_XBOX_CLIENT_ID` | Azure client id for sign-in (default: xbox.com's) |

By default the list combines two sources: cloud-streamable titles your account
can play (owned games and, with Game Pass Ultimate, Game Pass titles), and games
from your Xbox Live game history. History games that cannot be streamed (many
paid games are not cloud-enabled) open their Microsoft Store page instead of
cloud play. Only games you have launched at least once appear in the history,
so a purchase you never started will not show up until you do. Each list ends
with a **+** tile that opens Xbox Cloud Gaming (`xbox.com/play`) so you can add
more games; press F5 (X on a controller) while on an Xbox list, or Enter / A on
an empty list, to refresh and pick them up. A game is shown under Xbox Series X|S only when the
Store lists it as Series-only; everything else is shown under Xbox One.
`scripts/xcloud_library.py` implements the sign-in and library lookup using only
the Python standard library. The xCloud endpoints are undocumented and may
change without notice.

### Wii U archives (Cemu)

Wii U downloads from Archive.org are NUS dumps (`title.tmd`, `title.tik`, and
encrypted `.app` files in a `.7z`). Cemu cannot start those directly, so
OmniCon keeps the archive in `Roms/wiiu/` and converts it on first launch:

1. `7z` unpacks the archive to a temporary folder next to it.
2. The bundled `third_party/cdecrypt` (built automatically on first use, or
   with `make cdecrypt`) decrypts it into Cemu's mlc folder as an installed
   title (`usr/title/<type>/<id>`). No keys file is needed.
3. The install is recorded in `saves/wiiu_converted.tsv`; later launches skip
   straight to Cemu.

To convert everything up front, run `convert-wiiu` (optionally with a folder,
default `Roms/wiiu`) at the OmniCon prompt. Update and DLC archives install
alongside their base game, but only the base game can be launched. Conversion
needs temporary space of about two to three times the archive size, and the
original archive is kept. Cemu's mlc folder defaults to
`~/.local/share/Cemu/mlc01`; set `OMNICON_CEMU_MLC` to use another one.

For original Xbox games, install and configure Xemu (including its required
MCPX ROM, flash ROM, EEPROM, and hard-disk image). If `xemu` is not on the
launcher process `PATH`, set `OMNICON_XBOX_LAUNCHER` to its executable. From
WSL, a Windows installation can be configured with a path such as
`/mnt/c/Program Files/xemu/xemu.exe`. OmniCon also automatically detects an
Xemu binary installed at `$HOME/.local/bin/xemu`.
