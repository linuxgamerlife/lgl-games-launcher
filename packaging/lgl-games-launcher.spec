Name:           lgl-games-launcher
Version:        0.4.2
Release:        4%{?dist}
Summary:        Steam and Faugus game library and launcher for Fedora

License:        GPL-3.0-or-later
URL:            https://github.com/linuxgamerlife/lgl-games-launcher
Source0:        %{url}/archive/refs/tags/v%{version}/%{name}-%{version}.tar.gz

BuildRequires:  cmake >= 3.20
BuildRequires:  cmake-rpm-macros
BuildRequires:  gcc-c++
BuildRequires:  ninja-build
BuildRequires:  pkgconfig(gtk4)
BuildRequires:  pkgconfig(gtkmm-4.0) >= 4.20
BuildRequires:  pkgconfig(libadwaita-1) >= 1.6
BuildRequires:  pkgconfig(glib-2.0)
BuildRequires:  pkgconfig(gio-2.0)
BuildRequires:  pkgconfig(sqlite3)
BuildRequires:  pkgconfig(libsoup-3.0)
BuildRequires:  pkgconfig(json-glib-1.0)
BuildRequires:  pkgconfig(libsecret-1)
BuildRequires:  pkgconfig(webkitgtk-6.0)
BuildRequires:  pkgconfig(libxml-2.0)
BuildRequires:  pkgconfig(libarchive)
BuildRequires:  pkgconfig(sdl3)
BuildRequires:  desktop-file-utils
BuildRequires:  appstream

Requires:       hicolor-icon-theme

%description
LGL Games Launcher reads Steam and Faugus games from local library data,
presents them in a GTK library, and launches them through the original
launcher. Faugus entries include the Ubisoft Connect, EA App and Epic Games
launchers it manages, plus the games those clients installed. Epic sign-in can
also list owned Epic games, installed or not. Optional Ubisoft Connect sign-in
does the same for Ubisoft games.

%prep
%autosetup -n %{name}-%{version}

%build
%cmake -DBUILD_TESTING=OFF
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/com.linuxgamerlife.%{name}.desktop
appstreamcli validate --no-net %{buildroot}%{_datadir}/metainfo/com.linuxgamerlife.%{name}.metainfo.xml

%files
%license LICENCE.md LICENSE
%doc README.md CHANGELOG.md HELP.md
%{_bindir}/%{name}
%{_datadir}/applications/com.linuxgamerlife.%{name}.desktop
%{_datadir}/metainfo/com.linuxgamerlife.%{name}.metainfo.xml
%{_datadir}/icons/hicolor/48x48/apps/%{name}.png
%{_datadir}/icons/hicolor/64x64/apps/%{name}.png
%{_datadir}/icons/hicolor/128x128/apps/%{name}.png
%{_datadir}/icons/hicolor/256x256/apps/%{name}.png

%changelog
* Wed Nov 25 2026 LinuxGamerLife - 0.4.2-4
- Pump SDL events before draining so controller input from real hardware is received
- Warn once when a gamepad stays open without any button or axis input

* Wed Nov 25 2026 LinuxGamerLife - 0.4.2-3
- Apply the first directional press that enters controller mode instead of discarding it
- Route B from the library grid, Details, popups, dialogs and Search consistently
- Report unhandled and boundary navigation results truthfully instead of consuming no-op input
- Add a one-line SDL gamepad startup summary and a non-blocking notice when no controller opens
- Harden controller focus lifetime tracking and make the details paging fixture deterministic

* Wed Nov 25 2026 LinuxGamerLife - 0.4.2-2
- Redesign controller navigation around explicit semantic scopes
- Add X, Y, LT/RT, Select/View, L3 and R3 controller actions with deterministic SDL mappings
- Add trigger press/release thresholds, dropdown commit/cancel, slider steps and modal focus trapping
- Drive the production window hierarchy in the Xvfb controller test suite
- Automated CTest and sanitizer verification only; physical controller and KineticWE checks remain manual

* Wed Nov 25 2026 LinuxGamerLife - 0.4.2-1
- Keep grid selection and native list-item focus synchronized through scrolling and virtualization
- Activate wrapped GTK and Adwaita controls by their semantic control
- Focus the first enabled popup action immediately for controller menu navigation

* Wed Nov 25 2026 LinuxGamerLife - 0.4.1-1
- Replace tray startup with an app-managed minimized window on login
- Use queued SDL 3 controller events with dominant-axis hysteresis and focus scopes

* Wed Nov 25 2026 LinuxGamerLife - 0.4.0-1
- Add SDL 3 controller navigation
- Add optional non-interrupting tray autostart

* Thu Nov 12 2026 LinuxGamerLife - 0.3.2-1
- Decode cover art at display size with a background thumbnail cache and bounded texture cache
- Keep the library filter bar wrapping so the window tiles at any width
- Load store sessions after the window is shown
- Pin allocator thresholds so freed artwork returns to the OS

* Mon Nov 09 2026 LinuxGamerLife - 0.3.1-2
- Reduce the About dialog credits to the copyright holders required by the licence

* Mon Nov 09 2026 LinuxGamerLife - 0.3.0-1
- Add optional Ubisoft Connect sign-in and owned-library sync
- Add Ubisoft cover art and uplay:// launch/install handling

* Mon Nov 09 2026 LinuxGamerLife - 0.2.0-1
- Add Faugus discovery, including Ubisoft Connect, EA App and Epic Games entries
- Add store game discovery, art and direct launch for Ubisoft Connect, EA App and Epic Games
- Add optional Epic sign-in and owned-library sync
- Add a source filter for Steam, Faugus, Epic, EA and Ubisoft
- Launch Faugus entries with faugus-launcher and open Faugus from the details page

* Mon Nov 09 2026 LinuxGamerLife - 0.0.1-2
- Ship the full GPL-3.0 licence text in LICENSE as an RPM licence file

* Mon Nov 09 2026 LinuxGamerLife - 0.0.1-1
- Initial Steam-only MVP: discovery, library browsing, details and launch
