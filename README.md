<div align="center">

<img src="packaging/icons/256x256.png" width="128" alt="LGL Games Launcher">

# LGL Games Launcher

**Your game library in one clean GTK window for Fedora.**

[![License: GPL-3.0-or-later](https://img.shields.io/badge/License-GPL--3.0--or--later-8cd3cb.svg)](LICENCE.md)
[![Fedora](https://img.shields.io/badge/Fedora-44-blue?logo=fedora&logoColor=white)](https://fedoraproject.org)
[![GTK](https://img.shields.io/badge/GTK-4-blue?logo=gtk&logoColor=white)](https://www.gtk.org)
[![C++](https://img.shields.io/badge/C++-20-blue?logo=cplusplus&logoColor=white)](https://isocpp.org)

<p align="center">
  <a href="https://ko-fi.com/G2G3V70LW">
    <img src="https://storage.ko-fi.com/cdn/kofi6.png?v=6" height="36" alt="Support on Ko-fi" />
  </a>
</p>
</div>

---

## Overview

A native GTK 4 launcher for your Steam, Faugus and Epic libraries. It shows installed and
owned-but-uninstalled Steam games, Faugus-managed Windows titles, and — after an optional Epic
sign-in — the Epic games you own, installed or not, with real Epic cover art.

It is **local-first**: Steam and Faugus data is read from disk, and the only account connection
is Epic, which you enable explicitly. No telemetry and no background recording.

- One library for Steam games, Faugus entries, and the games installed by the Ubisoft
  Connect, EA App and Epic Games clients that Faugus manages.
- Source filter: Faugus shows the store launchers; Ubisoft, EA and Epic show their games.
- Local artwork first, with a cached Steam CDN fallback for missing Steam covers.
- Search, sort, favourites, hidden games, tags, installed-only filtering and a Home action.
- Rich details page with ProtonDB (Steam) and PCGamingWiki links.
- Optional IGDB insights: critic score, rushed, main + extras and completionist estimates.
- Steam achievement progress and achievement list from the public Steam profile XML.
- Optional Epic Games and Ubisoft Connect sign-in in embedded logins for owned games,
  installed or not.
- Epic cover art from Epic's catalog, with cached images.
- Mouse Back/Forward and `Alt+Left`/`Alt+Right` history navigation.
- SDL 3 gamepad navigation with semantic Header, Filters, Grid, Details, Popup and Modal
  scopes, X/Y/Select/L3/R3 and page actions, dropdown commit/cancel, slider steps and held
  repeat.
- Optional login autostart, configured in Preferences, that opens the normal application
  window and minimizes it.
- No account requirement for Steam/Faugus browsing, no telemetry and no background recording.

The current package release is **0.4.3-1**.

---

## Install

LGL Games Launcher is published from the same COPR as the rest of the LGL toolkit:

```bash
sudo dnf copr enable linuxgamerlife/lgl-toolkit
sudo dnf install lgl-games-launcher
```

Launch **LGL Games Launcher** from the application menu. The current package release is
**0.4.3-1**.

---

## Features

| Area | What it does |
|---|---|
| **Steam discovery** | Reads `libraryfolders.vdf`, installed `appmanifest_*.acf`, `localconfig.vdf`, the per-account library cache and `appinfo.vdf` for names and types |
| **Faugus discovery** | Reads `games.json` from the native or Flatpak Faugus data directory, including Ubisoft Connect, EA App and Epic Games entries, playtime and last-played dates |
| **Store discovery** | Finds games installed by Ubisoft Connect, EA App and Epic Games inside each Faugus prefix, wherever the store placed them (Ubisoft `uplay_install.state`, Epic manifests and the 0.128+ `installations.jsonl` log, EA install directories and registry); store games launch directly through Faugus's Proton runner |
| **Epic library** | Optional Epic sign-in through Epic's own login page; lists owned games, installed or not, with Epic catalog cover art; the last library is cached locally so it appears immediately while it refreshes; installed games show Play and uninstalled games show Install, both through the Epic client, with a Store Page fallback; session token in the Secret Service |
| **Ubisoft library** | Optional Ubisoft Connect sign-in through Ubisoft's own login page; lists owned games, installed or not, with Ubisoft cover art; playtime and achievement progress (unlocked / total) from Ubisoft Connect's local cache; cached library; installed games launch through `uplay://launch/<id>/0`; session in the Secret Service |
| **Library** | Responsive cover grid, title/recent/playtime sorting, search, source filter (All/Steam/Faugus/Epic/EA/Ubisoft), installed-only filter and memory-friendly artwork scaling |
| **Organisation** | Favourites, hidden games with Show hidden, tags, Backlog/Playing/Completed/Abandoned |
| **Home** | Clears search, Favourites, Installed only and Show hidden in one click (`Ctrl+H`) |
| **Details** | Hero artwork, portrait cover, install state, Play/Install in Steam, open the store or Faugus, Manage in Steam, copy title, copy app ID, ProtonDB (Steam) and PCGamingWiki links |
| **IGDB** | Optional Twitch developer credentials; critic score and time-to-beat estimates, cached in memory for the session |
| **Achievements** | Public Steam profile XML; progress bar, unlocked/locked rows, Steam achievement icons cached locally |
| **Cover art** | Local Steam cache first, including hashed asset subdirectories, then the Steam CDN; store games are matched to Steam by title and use Steam's official store asset API for real covers and heroes; Faugus covers and icons come from its data directory |
| **Navigation** | Mouse Back/Forward, `Alt+Left`/`Alt+Right`, SDL 3 gamepad focus, popup/modal navigation and library/details history |
| **Desktop** | Standard LGL GTK header bar, system title bar mode, Preferences with optional minimized login startup, About, notices, single instance |

### Deliberately not included yet

- Other launchers: Heroic, Lutris, GOG, Battle.net, Xodus Nexus, RomM.
- Direct EA account library. Only games installed locally by EA App are shown; owned-but-
  uninstalled EA games need EA's account API. Epic and Ubisoft are supported through sign-in.
- Emulators and ROM folders.
- Play-session recording, statistics or Discord presence.
- Game Mode or the in-game guide overlay.
- Save protection, library backup/restore or highlights.
- Steam Web API owned-library sync, IGDB installation, or Ubisoft/EA account logins.

---

## Security and privacy

LGL is local-first. Steam and Faugus are read-only: the launcher never writes to their
directories, and it does not query the Steam Web API. No telemetry is collected.

**Epic and Ubisoft sign-in.** Both logins happen on the store's own page in an embedded
WebKit view. LGL never sees or stores your passwords. After sign-in, only the resulting session
is handled. Epic's tokens and Ubisoft's ticket/remember-me token are stored in the desktop
Secret Service (libsecret) under `epic-session` and `ubisoft-session`, never in `settings.ini`,
the SQLite database, the cache, logs or process arguments. The web view's cookies and site
storage are cleared after sign-in, and **Sign out** removes the token and the cached library.

**Network use.** Epic and Ubisoft account/library requests and their cover images run only
after you connect that store. Steam store search and the Steam CDN are used for cover art.
IGDB is used only if you add its connection. Nothing is sent anywhere else, and there is no
telemetry.

**Logs and caches.** The optional Epic and Ubisoft diagnostic logs
(`epic.log`, `ubisoft.log`) contain state changes, HTTP status codes, counts and launch URIs —
never tokens or passwords. The library caches store app ids, titles and cached cover paths only.
All are created with private permissions.

**Launching.** LGL does not run a shell for Steam. Store and Epic launches pass a constructed,
shell-quoted command to Faugus's own runner; titles and other user text are never interpolated
into it. Game ids and paths come from local store data.

---

## Build from source

Build from a checkout of this repository:

```bash
git clone https://github.com/linuxgamerlife/lgl-games-launcher.git
cd lgl-games-launcher
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build -j"$(nproc)"
./build/lgl-games-launcher
```

Build dependencies:

```bash
sudo dnf install cmake gcc-c++ ninja-build pkgconf-pkg-config \
  gtk4-devel gtkmm4.0-devel libadwaita-devel glib2-devel \
  sqlite-devel libsoup3-devel json-glib-devel libsecret-devel libxml2-devel SDL3-devel \
  webkitgtk6.0-devel desktop-file-utils appstream
```

Focused CTest coverage includes safe autostart ownership/migration, the complete controller
action map (buttons, trigger axes, stick clicks and unmapped extras), queued transitions,
hotplug state, hysteresis, bounded repeat, grid navigation, and an Xvfb suite that drives the
real window hierarchy: scopes and transitions at several column counts, virtualized
scrolling, resize/filter focus retention, search, paging, menu toggle, dropdowns, switches,
sliders, modal focus trapping, dialog close accessibility, the About version and input-mode
handoff.

---

## Project layout

```text
src/core/     Steam and Faugus discovery, settings, flags database, IGDB, achievements, launch
src/platform/ SDL controller input
src/ui/       GTK window, library grid, details page, theme watcher and gamepad focus
data/         stylesheet, app icon, NO ART placeholder, GResource manifest
packaging/    RPM spec, desktop file, metainfo, icons
```

This is an independent GTK port of [Omakade](https://github.com/btsouth/omakade)
1.18.0. The upstream Qt/QML implementation is reference only and is not built.

---

## License

GPL-3.0-or-later. See [LICENCE.md](LICENCE.md) and the full [LICENSE](LICENSE). Omakade is
Copyright (C) 2026 Tyler South.
Console artwork retains its separate CC BY-SA attribution where present.

---

<div align="center">
Made for <a href="https://fedoraproject.org">Fedora</a> · by
<a href="https://www.youtube.com/@linuxgamerlife">LinuxGamerLife</a>
</div>
