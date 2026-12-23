# OmniCon polish roadmap

## Goal

A unified library that makes it clear what can be played, downloaded, or opened
in another application, with consistent keyboard, mouse, and controller
navigation. Store links are not substitutes for an owned-game integration.

This is a working implementation and follow-up checklist, not a claim that
every provider or console is fully supported.

## Implemented

- Unified title groups and a launch-source chooser, without deleting source
  entries, game files, or saved identities.
- Search across title, catalog name, source/system, and stored paths or URLs.
  A matching source keeps its other eligible sources available in the chooser.
- Source-specific favorite, progress, and collection actions in the chooser.
- Five additional provider filters in the PC & Xbox dropdown: GOG, EA app,
  Ubisoft, itch.io, and Battle.net. These are not separate top-level tabs.
- Official-store shortcuts for those providers.
- itch.io owned-library code: OAuth PKCE, private token persistence, pagination,
  game-ID deduplication, refresh, and opening official game pages.
- Plain `make` builds the application rather than accidentally running a test
  target. Headers used by the new features are build prerequisites.
- Sequential repeat-safe `load url` and `load bulk`: existing system/URL pairs
  are skipped, including failed rows. Existing row status, local paths, and IDs
  remain untouched. Duplicate page/system lines are skipped within a bulk file.
- One existing-import database lookup per bulk command, with explicit
  cancellation if the lookup fails.
- Per-page import counts for inserted, already-present, and failed links.
- Wrapped download notifications containing the reported failure reason and
  the appropriate retry action. Storage-limit guidance is preserved.
- First-launch Setup & Activity panel, with a remembered shown marker and
  on-demand access through F4, a visible button, or controller Back/Select.
  Existing Start-to-launch behavior remains unchanged.
- Background advisory checks for save-directory access, covers, ROM directory,
  disk space, and optional commands, plus current provider/account summaries.
  Missing optional services do not block library browsing.
- A scrollable activity panel retaining the latest 100 messages for the current
  process, with full-detail copy and recognized credential-field redaction.
  Selection is stable as new messages arrive.
- Exact-download retry actions attached to download failures, rather than
  retrying whichever game happens to be highlighted in the grid.
- Live provider states, asynchronous local-check progress, status badges,
  required/optional action counts, check age, and scrollable setup details.
- Contextual Steam/Epic/itch.io load, sign-in, code-paste, and refresh actions,
  with disabled loading actions and separate documentation/command-copy controls.
- Individual official-app setup links, accurately distinguished from library
  adapters. Copy controls do not execute commands; the scoped dependency
  installer is a separate automatic action.
- Tracked browser handoffs with literal Windows URLs, opening/accepted/failure
  feedback, approved minimization, failure restoration, and checks on return.
- Automatic missing-tool/default-core installation when Setup opens, using a
  scoped noninteractive installer, private progress log, explicit retries,
  concurrent-installer lock, timeout, and actual post-install rechecks.
- Shared named BIOS requirements for built-in libretro launchers and readiness;
  configured BIOS-directory, readable/nonempty-file, default-core ELF-header,
  Linux Switch source-dump, and optional Citra-file checks. No BIOS/key downloads.
- Setup bug fixes: cleared BIOS settings no longer reuse old paths; malformed
  firmware folder versions cannot override valid dumps; completed dependency
  jobs retain final progress/error lines, with explicit bounded-tail truncation.
  Production builds now track changes to the shared system-file requirements.
- Selected-title modern-console readiness (PS2/PS3/PS4/PS5/Switch/Switch 2):
  shared launcher resolution, pre-launch missing-executable recovery into Setup,
  PCSX2 selected-BIOS, RPCS3 dev_flash/VFS, and Lichii keys/custom NAND diagnostics.
  Known default/snap profiles and Windows NAND conversion are checked read-only;
  unsupported profile layouts remain explicitly unverified.
- Local save/database access readiness: named checks for managed state/settings
  files, direct-write versus atomic-replacement access, blocked staging paths,
  broken links, and bounded native-save directory scans. Existing contents and
  permissions are never changed; read-only atomic targets remain unverified
  where host replacement permissions cannot be certified.
- Configured RetroArch save/state directories and selected standalone save
  profiles: PCSX2 configured folders/enabled memory cards, RPCS3 custom VFS
  user homes, Lichii custom save/NAND paths and portable profiles, and native
  Ryubing saves. Reuses bounded non-destructive access scans; unsupported
  layouts/wrappers and content overrides remain explicitly unverified.
- Optional remote database access diagnostics using the existing configuration:
  authenticated zero-row SELECT and non-executing EXPLAIN INSERT/UPDATE,
  numeric failure details without credentials/server text, client timeouts,
  cancellation and a between-operation budget. No data, schema or grants change.
- Provider-specific Activity recovery for Steam/Epic/itch.io, using current
  account/loading state rather than notification text or the selected game.
  Refresh failures stay visible in Setup; failed refreshes keep existing games.
  itch.io authorization failures are distinguished from transient request
  failures, and Epic worker/start failures no longer leave loading stuck.
- Persistent modern-console launcher recovery: missing-executable/inspection
  failures attach an explicit console target to Activity and open Setup at
  that console's launcher/firmware row after asynchronous checks finish.
  Recovery stays targeted after selection changes; pending checks cannot open
  an unrelated row's help. No emulator/game is started by the recovery action.
- RetroArch host/join netplay for libretro-launched systems, with a validated
  host address/port flow, scoped launcher arguments, and keyboard/controller
  entry points. Unsupported standalone systems open free-service setup guides
  only where a relevant service has been identified.

## Important limitations

- **itch.io sign-in still needs an external prerequisite.** No registered
  OmniCon OAuth application client ID is bundled. Authorization has not been
  verified end to end against a registered application.
- itch.io owned tiles open game pages. Installing games, detecting itch app
  installations, and launching them locally are not implemented.
- GOG, EA app, Ubisoft, and Battle.net currently have store shortcuts, not
  imported owned libraries or installed-game adapters. No suitable complete
  public owned-library API has been verified for these providers.
- Grouping currently ignores capitalization and repeated whitespace only.
  Region, revision, language, punctuation, and edition names remain significant.
- A grid-level favorite/progress/collection action targets the group's first
  source; the chooser provides explicit source selection.
- Import identity is the canonical system name plus the exact URL. Alternate
  URLs are not treated as the same record. Historical duplicates are untouched.
  Simultaneous import processes are not protected by a database uniqueness
  constraint.
- Notifications expire after eight seconds. The Activity panel retains the
  latest 100 messages in memory, not across application restarts. Recognized
  credential fields are redacted; arbitrary unlabeled sensitive text is not
  reliably identifiable, so copied reports still need review before sharing.
- Readiness checks managed local save-file/database access, configured RetroArch
  directories, supported standalone save profiles and remote database
  capabilities, but does not certify save-data validity, file locks, quotas,
  per-game profile overrides or unsupported layouts/wrappers. Unsupported
  EXPLAIN statements (including MariaDB INSERT), CREATE/DELETE grants,
  server read-only/storage restrictions and future schema changes remain
  unverified. Client timeouts/between-operation budgets are not a hard DNS
  wall-clock limit. Custom-core
  compatibility, complete firmware installations, and standalone firmware also
  remain uncertified. Default core files and known BIOS requirements are checked.
  Provider
  summaries update live with OmniCon's provider operations, not a complete
  account audit. Local checks rerun on Refresh and browser return.
- Browser acceptance confirms the opener's exit status, not page loading,
  successful authorization, or guaranteed foreground placement.
- RetroArch netplay depends on each selected core's netplay/state serialization
  support and matching game/core/firmware/settings. Free-service handoffs for
  standalone systems open setup documentation; they do not install, configure,
  or launch those services. Other consoles and per-title support remain
  unverified.
- Modern-console catalog entries and content recognition do not establish
  emulator compatibility or guarantee that a game can run.

## Remaining guided readiness and recovery (P0)

### First-run and settings readiness

- Extend selected-source readiness beyond the implemented modern consoles.
  Complete custom/in-process core runtime validation and installed-firmware
  checks for Windows Ryubing, custom wrappers, PS2 core BIOS selection, PS4/PS5,
  and other standalone emulators. Known BIOS/default catalog and modern
  launcher/default-profile diagnostics are implemented.
- Extend implemented RetroArch/PCSX2/RPCS3/Lichii/native-Ryubing access checks to
  remaining standalone layouts and per-content overrides. Add safe grant
  introspection for servers lacking EXPLAIN INSERT (notably MariaDB), and
  stricter total connection deadlines. Keep credentials out of diagnostics
  and never modify saves or remote data to test access.
- Refine unavailable versus unconfigured states for individual backends, using
  their existing launcher resolution rules and supported executable aliases.
- Extend implemented focused modern-console Setup/Activity recovery with safe
  emulator-GUI setup handoffs where supported, and broader runtime-failure
  context. Existing recovery uses documentation rather than launching an
  emulator. Never ask for passwords or tokens in diagnostic reports.
- Keep checks asynchronous and non-blocking as deeper validation is added.

Acceptance:

- Implemented baseline: a fresh offline installation can close the advisory
  panel and browse local games without account setup.
- Selecting an unavailable source identifies the missing dependency and its
  next action before attempting a doomed launch.
- Implemented: directory and existing managed-file access failures are named;
  read-only atomic targets, linked subdirectories, and incomplete native scans
  are not reported ready. Configured RetroArch/supported standalone profiles
  use the same rules; optional database checks never execute writes or expose
  credentials, and unsupported checks remain unverified.
- Keyboard, mouse, and controller can reach every setup and retry action.

### Persistent actionable errors

- Extend implemented Steam/Epic/itch.io Activity refresh/sign-in recovery to
  additional providers and downstream emulator/runtime failures. Modern
  missing-launcher/inspection errors now reopen targeted Setup diagnostics.
- Distinguish sign-in expiry, network failures, missing dependencies,
  unsupported content, storage limits, and archive validation failures.
- Extend implemented Steam/Epic/itch.io refresh-failure preservation and Setup
  status to other adapters and visible grid-level provider status.
- Keep archive protection intact; provide legitimate recovery instructions
  rather than weakening validation.

Acceptance:

- Implemented: long messages remain readable after their notifications expire,
  and the latest 100 messages remain individually inspectable in this process.
- Implemented: download retry targets the attached source; Steam/Epic/itch.io
  recovery targets its attached provider and uses current account state.
  Loading actions are disabled, ordinary messages have no inferred action,
  and itch.io transient failures do not force sign-in. Modern launcher recovery
  focuses its console diagnostics even after game selection changes or
  notification expiry, without launching a game. Other-provider actions and
  downstream emulator errors still need explicit context.
- Copied diagnostics redact recognized credential fields. Expand redaction
  tests when adding new provider formats; do not promise safe automatic export
  of arbitrary unlabeled text.

Dependencies: source-specific readiness and provider operation/status actions.

## Provider library integration (P1)

### itch.io release prerequisite

- Register the OmniCon OAuth application with the currently supported callback
  `urn:ietf:wg:oauth:2.0:oob` and distribute its public client ID.
- Verify authorization, code expiry, token rejection, refresh, and pagination
  with a real account. Do not publish private tokens or credentials.
- Evaluate a supported callback flow that avoids copy/paste if the provider
  permits it; keep a clearly described fallback.
- Add disconnect/re-authorize actions with explicit private-token removal.
- Implement installed-game discovery and local launch separately from owned
  entitlement import, using supported itch app metadata/integration.

Acceptance: a user can authorize, see the games returned by the owned-keys
API, refresh without duplicate IDs, disconnect, and distinguish installed games
from owned games that only open a page.

### GOG, EA app, Ubisoft, and Battle.net

- Investigate supported local manifests and official launcher handoffs for
  installed games, separately for Windows and WSL environments.
- Prefer documented official APIs when they actually provide the needed data;
  otherwise label installed-only discovery accurately.
- Do not present Battle.net game-data endpoints as a complete owned library.
- Separate owned, installed, playable, and store-discovery states.
- Preserve source IDs so favorites, collections, and progress survive refresh.

Acceptance: fixture-backed discovery does not omit supported installed games,
source refresh does not duplicate entries, and launch handoff targets the
correct game. Unavailable entitlement data is labeled, not fabricated.

Dependencies: provider capability verification, lawful local fixtures, and
supported launcher installation paths.

## Unified-library refinements (P1)

- **Pending user decision:** whether region/revision/language ROM metadata
  should be ignored for grouping. Keep full variant names in the chooser and
  preserve Deluxe/Remastered editions as distinct titles.
- Offer a remembered preferred launch source, with a clear way to change it.
  If it becomes unavailable, show the chooser instead of silently substituting.
- Clarify group-level versus source-level favorite/progress/collection behavior.
- Improve empty states: no installed games, no search matches, account not
  connected, refresh running, and unsupported provider.
- Consider more visible provider navigation without crowding the header.

Acceptance: refresh and search preserve selection, intentional editions remain
separate, and cancellation never launches a game or changes its source.

## Import and catalog hardening (P1)

- Add database-enforced concurrency protection for system/URL identity through
  a reviewed migration. Audit historical duplicates before changing constraints.
- Provide a preview/report for optional historical duplicate reconciliation;
  never delete rows with saved/downloaded associations automatically.
- Add a cancellable import UI with overall totals, per-page errors, and retry.
- Evaluate URL canonicalization only with explicit rules that preserve
  case-sensitive paths, query semantics, mirrors, editions, and console variants.
- Add isolated database integration tests for existing failed/downloaded rows,
  reconnects, and concurrent import attempts. Current focused import tests use
  database stubs and do not modify the live games database.

Acceptance: sequential reruns remain no-ops for existing records, distinct
systems sharing a URL remain distinct, failed insertions can be retried, and
concurrent runs cannot create duplicates after the migration.

## Accessibility, performance, and release finish (P2)

- Configurable text size, strong focus visibility, readable contrast, and
  non-color-only status labels.
- Consistent controller shortcuts, hotplug behavior, scrolling, and cancellation
  across source selection, setup, accounts, collections, and error panels.
- Stable placeholders and bounded background cover/network work for large
  catalogs; preserve navigation responsiveness during failures and refreshes.
- A visible build/version identifier and clear instructions that rebuilding
  does not reload an already-running process.
- Review `run`/`restart` semantics separately: `run` currently uses the existing
  binary, while `restart` builds and runs but does not stop an existing instance.
  Do not terminate another running instance implicitly.

Acceptance: the app remains navigable while offline or refreshing, large text
does not hide required actions, and users can identify the build they are running.

## Verification checklist

- Focused commands for the current phase:
  `make test-setup-readiness`, `make test-setup-shell`,
  `make test-bulk-load`, `make test-game-source-groups`,
  `make test-game-sources-shell`, `make test-retroarch-netplay`, and
  production `make`.
  Provider recovery:
  `make test-itch-library test-itch-shell test-steam-auto-shell test-setup-shell`.
- Existing regression targets as relevant:
  `test-provider-stores`, `test-itch-library`, `test-itch-shell`,
  `test-game-source-groups`, `test-game-progress`, and `test-game-collections`.
- Resolve the existing SDL dummy-video paging/controller focus issue before
  treating that test as reliable release evidence.
- Add visual checks for wrapped/long errors and accessibility at supported
  resolutions; a headless interaction test is not a full visual review.
- Verify real OAuth and supported external launcher handoffs separately from
  mocked network/unit tests.
- Preserve users' downloaded maps, achievements, saves, collections, import
  lists, and original game/source identities throughout upgrades.
