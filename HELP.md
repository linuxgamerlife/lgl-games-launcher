# LGL Games Launcher help

## Getting started

LGL Games Launcher is a local library for Steam and Faugus on Fedora. It reads the library
data each launcher already keeps on disk. No account sign-in is required, and no library data
is uploaded.

- **Steam:** installed and owned-but-uninstalled games, playtime and achievements.
- **Faugus:** games and launchers stored in Faugus, including Ubisoft Connect, EA App and
  Epic Games.
- **Stores:** games installed by those clients inside a Faugus prefix, found wherever the
  store placed them. Owned-but-uninstalled store games are not listed; that needs the
  store's account API.
- Browsing works offline. IGDB lookups are optional and only run when connected.

If a source is missing, make sure the launcher has been started at least once so it has
written its local library.

## The library

- The grid shows every detected entry with its source label and playtime.
- **Search** matches titles, tags, sources and app ids.
- **Sort** by title, recently played or playtime.
- **Source** filters All sources, Steam, Faugus, Epic, EA and Ubisoft. Faugus shows the
  store launchers; Ubisoft, EA and Epic show the games installed by that store.
- **Installed only** hides Steam entries that are not installed. Faugus entries are always
  installed.
- **Favourites** and **Show hidden** control the personal view.
- **Home** (`Ctrl+H`) clears search, favourites, installed-only, source and hidden filters.

Use the mouse Back/Forward buttons or `Alt+Left`/`Alt+Right` to move through history.

## Game details

- **Play** starts the game through Steam or Faugus. Ubisoft/EA games start through
  Faugus's Proton runner. Epic games start through the Epic client, so ownership and DRM are
  handled by Epic. Installed Epic games show **Play**; owned-but-uninstalled games show
  **Install**, which asks Epic to install the game. **Store Page** opens the game's Epic product
  page if Epic does not accept the install request.
- **Install in Steam** opens Steam's install prompt for an uninstalled game.
- **Open Faugus** brings up the Faugus window for Faugus entries.
- **Manage in Steam** opens the Steam details page.
- **Copy title** copies the game name.
- **Favourite**, **Hide**, status (Backlog, Playing, Completed, Abandoned) and tags are stored
  locally in the personal flags database.
- ProtonDB links are shown for Steam games. PCGamingWiki works for every entry.
- Steam achievement progress comes from the public Steam profile XML. Ubisoft games show
  playtime and achievement progress (unlocked / total) from Ubisoft Connect's local cache. Faugus entries do not
  show achievements.

## Connections

IGDB is optional. Add a Twitch developer client ID and secret in **Settings → Connections**
to see critic scores and time-to-beat estimates. The client ID is stored in `settings.ini`;
the secret is stored in the desktop Secret Service and is never written to the database or
logs.

**Epic Games** and **Ubisoft Connect** are optional. Use their sign-in buttons in the same
dialog. The store login page opens inside LGL; your password never reaches the application.
The session is stored in the desktop Secret Service. Once connected, owned games appear in
the library, installed or not, with cover art. The last library is cached locally, so it
appears immediately at startup while LGL refreshes it in the background. Sign out to remove
the session, the cache and the owned entries.

## Troubleshooting

- **A source is not detected.** Start Steam or Faugus once, then use Refresh.
- **A game will not launch.** Check that `steam` or `faugus-launcher` is on `PATH`; Flatpak
  installs are launched through `flatpak run`.
- **No cover art.** Steam covers fall back to the Steam CDN. Store games are matched to Steam by title and use Steam's
  official store asset API, so their real cover and hero are used.
- **IGDB shows an error.** Re-check the client ID and secret, or remove and re-add the
  connection.
- **Epic does not list games.** Sign in again from **Settings → Connections**; check that the
  Secret Service is available.
- **Achievements are unavailable.** The Steam profile must be public; private profiles
  return no achievement data.
- **Controller focus is stuck, jumps or disappears.** Start LGL with `LGL_CONTROLLER_DEBUG=1`
  to log the registered scopes at startup and one compact `[lgl-nav]` line per controller
  action to stderr: input mode, current and target scope, the focused control and its state,
  any popup or dialog, the candidate count and chosen candidate for directional moves, the
  outcome and the resulting focus. Add `LGL_CONTROLLER_LOG=/path/to/file` to append the same
  lines to a file created with mode 0600 instead of stderr. Both variables are read once at
  startup; without `LGL_CONTROLLER_DEBUG=1` nothing is logged and no file is written. The log
  records decisions and never changes them.

## Keyboard shortcuts

| Shortcut | Action |
|---|---|
| `Ctrl+H` | Home: clear filters |
| `Ctrl+D` | Open Preferences |
| `Ctrl+W` | Close Preferences or About |
| `Esc` | Close a dialog or menu |
| `Ctrl+Q` | Quit |
| `Alt+Left` | Back |
| `Alt+Right` | Forward |

## Desktop integration

### Minimized startup

Open the main menu, choose **Preferences…**, then enable **Start minimized on login** to create
the app-managed XDG autostart entry. A login launch creates the ordinary LGL window and asks
the desktop to minimize it as soon as it is mapped. It remains visible as a running application
in the dock and window switcher. Closing the window exits normally; **Quit** always exits.
Disable the preference to remove a semantically matching LGL entry. Conflicting custom entries
and symlinks are never overwritten or removed.

Preferences opens with `Ctrl+D`. The Preferences and About dialogs have a visible Close button;
`Ctrl+W` or `Esc` closes them and returns focus to the control that opened them.

### Controller navigation

SDL 3 gamepads are detected while LGL is running. Controller focus moves through four page
areas (the header, the filter controls, the game grid and the game details page), plus
popups and modal dialogs.

| Input | Action |
|---|---|
| D-pad / left stick | Move focus. The first direction also enters controller mode and moves immediately. In the grid, Up and Down keep the column; the first row moves into the filters and the last row stays in the grid. |
| A | Activate, toggle, open or confirm the focused control. |
| B | Close the current menu, dismiss a dialog, leave Details, exit Search and return to the previous focus, or move back through library history. At the library root it is a safe no-op. |
| X | Favourite the focused game tile. |
| Y | Focus Search. B returns to the previous focus. |
| LB / RB | History back and forward. |
| LT / RT | Page up and page down through the grid or the details page. |
| Select / View | Focus the filter controls; press again to return to the previous area. |
| L3 | Home: show all games and clear filters. |
| R3 | Open Details for the selected game. |
| Start | Open or close the main menu. |

Guide, the right stick, the touchpad, back paddles and other extra buttons do not trigger an
action in this phase. Only the D-pad and left stick repeat while held; triggers use a press
threshold and never repeat.

Menus and dialogs trap controller focus. B closes them and returns focus to the control that
opened them. Dropdowns open on the current value: Up/Down changes the indicated item, A
selects it and B keeps the old value. Sliders step with Left/Right and move a larger step with
LT/RT. A dialog whose default button is destructive is never confirmed by B.

Controller prompts and a high-contrast focus ring appear after controller input. Moving the
pointer or typing switches back to mouse/keyboard input; the next controller action resumes
the last controller focus.

Each launch logs a one-line SDL gamepad summary with detected, opened and failed counts. If no
controller opens, a short in-window notice explains that the device may be claimed by Steam
Input or blocked by permissions; that notice is not persistent and does not block the window.
If an opened controller sends no button or axis input for five seconds, the log warns once that
SDL event pumping or Steam Input may be at fault.

Text entry, including search and embedded WebKit sign-in pages, requires a keyboard in this
phase. On-screen keyboard integration, remapping, Guide-button actions and multi-controller
ownership are roadmap items.

## About

LGL Games Launcher is GPL-3.0-or-later. It is an independent GTK port of
[Omakade](https://github.com/btsouth/omakade) by Tyler South. The project page and issue
tracker are at <https://github.com/linuxgamerlife/lgl-games-launcher>.
