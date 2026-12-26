# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses semantic
versioning once implementation starts.

## [Unreleased]

### Fixed

- Owned but uninstalled Steam games are listed again. Newer Steam clients replaced
  `appcache/appinfo.vdf` with split files under `appcache/appinfo/`, which are now read.
  The single file remains as a fallback.
- Games hidden in Steam no longer appear unless Show hidden is on.

## [0.4.3-1] - 2026-12-04

### Changed

- New application icon aligned with the other LGL apps: the gold gear, library
  window and game controller artwork replaces the blue circular badge.

### Fixed

- Epic Games Launcher 0.128+ installs are discovered from the new
  `com.epicgames.eglv2/installations.jsonl` file, so games installed by the new launcher are
  no longer reported as not installed. Older v1 manifests and `LauncherInstalled.dat` remain
  as fallbacks.
- Store game discovery now resolves Windows drive paths correctly, fixing install paths for
  Epic, Ubisoft and EA entries.

## [0.4.2-1] - 2026-11-25

### Changed

- Rebuilt controller navigation around explicit Header, Filters, Grid, Details, Popup and
  Modal scopes instead of CSS-class scope routing. The production window hierarchy is now the
  test path under Xvfb.
- B now leaves the library grid through history, closes popups and dialogs, leaves Details and
  exits Search consistently. Directional actions report Unhandled or Boundary truthfully.
- Replaced windowless tray startup with an app-managed login option that creates and minimizes
  the normal application window.
- Preferences and About now use a visible, keyboard-focusable Close button with an accessible
  label and tooltip, and return controller scope and focus as soon as either dialog hides, not
  on the next controller press.

### Added

- Complete controller action model: X for Favourite, Y for Search, LT/RT for page up/down,
  Select/View for filter controls, L3 for Home and R3 for Details, with deterministic SDL
  mappings and trigger press/release thresholds. Guide, the right stick and misc controls
  remain unmapped.
- Controller navigation for dropdown current value, commit and cancel; slider normal and large
  steps; modal focus trapping with a safe B close; header bar controls reachable in modal
  dialogs; and focus restoration when leaving popups, dialogs and the details page.
- Ctrl+D opens Preferences and Ctrl+W closes it, with Escape still dismissing either dialog.
- A one-line SDL gamepad startup summary and a non-blocking notice when no controller opens or
  every detected controller fails to open.
- Opt-in controller navigation diagnostics: `LGL_CONTROLLER_DEBUG=1` logs the registered scopes
  and one compact `[lgl-nav]` line per action (scope, focused control, popup or modal,
  candidates, outcome and resulting focus), with `LGL_CONTROLLER_LOG` for file output. Off by
  default, so it never changes navigation and writes nothing unless requested.

### Fixed

- Controller input pumps SDL events before draining the queue, so input from real HIDAPI
  hardware is generated instead of only stale queued events being read. A one-time log warning
  appears when a gamepad stays open without button or axis input.
- The first D-pad or stick direction that enters controller mode now moves focus immediately
  instead of being discarded, while still applying exactly one movement.
- A focused widget that is rebuilt away no longer leaves a raw pointer in controller focus;
  focus is tracked through a weak reference.
- Grid selection and native list-item focus stay synchronized while scrolling, resizing,
  filtering and recycling virtualized cards.
- Activated FlowBox-wrapped GTK and Adwaita check, toggle, switch, dropdown and button controls
  through their semantic control.
- Initialized popup focus immediately for Start, menu buttons and dropdowns so the first
  directional input moves from the current item instead of only establishing focus.
- The details paging suite fixture is deterministic in a full one-run test invocation.

Automated coverage only: this release is verified with CTest and sanitizer runs under Xvfb.
The About dialog shows the version from the CMake project version (0.4.2). Physical controller
and KineticWE session checks remain manual release-gate work.

## [0.4.1] — 2026-11-25

### Changed

- Replaced windowless tray startup with an app-managed login option that creates and
  minimizes the normal application window.
- Rebuilt controller navigation around queued SDL events, dominant-axis stick hysteresis,
  bounded repeat and explicit popup, modal and page focus scopes.

## [0.4.0] — 2026-11-25

### Added

- Optional app-owned XDG autostart with true windowless StatusNotifier tray startup.
- SDL 3 controller hotplug, semantic navigation, dead zone and bounded held repeat.
- Focused tests for autostart state/content and pure controller/focus behavior.

## [0.3.2] — 2026-11-12

### Fixed

- Memory use: cover art is decoded at the size it is drawn at instead of full resolution,
  and only while a card is on screen. The "no art" placeholder is decoded once and shared
  instead of once per card.
- Scrolling is responsive again: covers are read from a small thumbnail cache generated in
  the background, and decoded textures are kept in a bounded in-memory cache.
- glibc allocator thresholds are pinned at startup so freed artwork is returned to the OS
  instead of growing the process heap.
- The library filter bar wraps instead of forcing a minimum window width, so the window can
  be tiled to any size again.
- Epic and Ubisoft sessions are loaded after the window is shown, so a slow Secret Service
  lookup no longer delays startup.

## [0.3.1] — 2026-11-09

### Changed

- The About dialog credits only the copyright holders required by the licence
  (LinuxGamerLife and Tyler South) instead of a contributor list.

## [0.3.0] — 2026-11-09

### Added

- Optional Ubisoft Connect sign-in through Ubisoft's own login page.
- Owned Ubisoft library, installed or not, cached locally for immediate display.
- Ubisoft cover art from the owned-library response.
- Ubisoft playtime and achievement progress (unlocked / total) from Ubisoft Connect's local
  statistics cache, with a remote statscard fallback.
- Ubisoft launches through `uplay://launch/<spaceId>/0`; uninstalled entries use the same
  protocol so Ubisoft Connect opens its install prompt.
- Ubisoft session storage in the desktop Secret Service.

## [0.2.0] — 2026-11-09

### Added

- Faugus library discovery from the native or Flatpak `games.json`, including the Ubisoft
  Connect, EA App and Epic Games launchers managed by Faugus.
- Source filter for All sources, Steam, Faugus, Epic, EA and Ubisoft.
- Games installed by Ubisoft Connect, EA App and Epic Games inside each Faugus prefix,
  discovered from Ubisoft install state, Epic manifests and EA install directories.
- Store games resolve real Steam cover and hero art through Steam's official store
  browse API, including new releases whose plain asset paths 404.
- Direct store-game launch through Faugus's Proton runner; Play falls back to the store
  client when no executable is known.
- Optional Epic Games sign-in with an embedded login window, owned-library sync, real Epic
  catalog cover art, and session storage in the Secret Service.
- Epic games launch through the Epic client URI, so Epic handles ownership and DRM.
- Epic owned games show **Install** instead of **Play** until they are installed; Install
  sends Epic's install action, with a Store Page button as a fallback.
- The Epic library is cached locally and shown immediately at startup while it refreshes.
- Faugus playtime, last-played dates, covers and icons.
- Faugus launch through `faugus-launcher --game <id>`, with a Flatpak fallback.
- Open Faugus action on Faugus details pages.

### Changed

- The library and details page are source-agnostic instead of Steam-only.
- The Faugus source filter shows only store launchers; store sources show only games.
- IGDB title lookup works for entries without a Steam app id.

## [0.0.1-2] — 2026-11-09

### Added

- Full GPL-3.0 licence text in `LICENSE`, replacing the design-only placeholder notice.
- `LICENSE` is installed as an RPM licence file alongside `LICENCE.md`.

## [0.0.1] — 2026-11-09

### Added

- Steam-only MVP application:
  - native and Flatpak Steam root discovery;
  - `libraryfolders.vdf` and `appmanifest_*.acf` parsing;
  - local playtime from `localconfig.vdf`;
  - local Steam artwork, recursively including `appcache/librarycache/<appid>/<hash>/`
    assets, with a cached Steam CDN fallback for missing portraits;
  - installed and uninstalled owned Steam games, including names from `appinfo.vdf`;
  - responsive GTK library grid, search, sort, favourites, hidden games and tags;
  - rich details page with hero art, portrait cover, ProtonDB/PCGamingWiki links, install state,
    favourites, hidden, status and tags;
  - stats cards, Steam achievement progress and list, and optional IGDB insights;
  - IGDB exact-title fallback when a Steam app has no external-game mapping.
  - Steam and Flatpak Steam launch;
  - installed-only filter, Home action, copy game title and mouse/keyboard navigation history;
  - single-instance GTK application, standard header bar, menu, About and settings;
  - the supplied LGL Games Launcher icon at 48/64/128/256 and in the header/About;
  - cached Steam achievement icons from the public Steam CDN;
  - mouse Back/Forward buttons and Alt+Left/Alt+Right navigate the library/details history;
  - a clean NO ART placeholder when no cover exists.
- Design package for the GTK 4 port of Omakade 1.18.0 to Fedora 44 with KineticWE and Noctalia.
- Feasibility assessment, product scope, architecture, data model, UI specification and
  feature-parity matrix.
- Threat model, secure design review, privacy documentation and `SEC-*` requirements.
- Implementation plan, roadmap, build/test/packaging/platform/migration guides.
- Standards compliance matrix, acceptance criteria, decision log and glossary.

### Changed

- Target desktop corrected to **KineticWE + Noctalia**, not Fedora Workstation/KDE.
- In-game guide removed from the target: KineticWE does not provide `zwlr_layer_shell_v1`, so
  no GTK layer-shell overlay is possible. `gtk4-layer-shell` is not a dependency.
- Implementation narrowed to a Steam-only MVP covering feature areas 1–4.

### Security

- No shell execution; launch uses argv.
- Steam manifests are read-only.
- Personal flags are stored in a local SQLite database.
- No credentials, no network, no telemetry.

## [0.0.0] — 2026-11-08

- Initial design documentation. Not an application release.

[Unreleased]: https://github.com/linuxgamerlife/lgl-games-launcher/compare/v0.0.0...HEAD
[0.0.0]: https://github.com/linuxgamerlife/lgl-games-launcher/releases/tag/v0.0.0
