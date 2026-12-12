# Service Pack 1 changelog

Changes on the `Service-Pack-1` branch that are not in `master`, newest
first. Each entry names the commit that made the change (by its ID, or for
newer entries, by a heading matching the commit title).

## Recycle Bin: make Empty the Recycle Bin work

- "Empty the Recycle Bin" in the Explorer task pane works; it failed with
  "Sorry! Operation not implemented: 100". It runs the same code as the
  right click "Empty Recycle Bin", and does nothing if the bin is empty.
- Items trashed on other drives (named like
  `\mnt\Drive\.Trash-1000\files\Some%20Name`) and items with `%` in their
  names can be deleted: their trash URI is now escaped properly. Emptying
  failed on them with "No such file or directory".

## Taskband: drag task buttons to reorder them (`80d75dcf`)

- Dragging a task button sideways past an 8px threshold moves it to the slot
  under the pointer.
- Releasing after a drag is not treated as a click: the window is not
  minimized or raised, and the button keeps its pressed state.

## Desktop and Explorer folder fixes

- **List view grid** (`7d4eff91`)
  - Dropped icons snap to the nearest free cell instead of landing at the raw
    drop position; the search for a free cell prefers going down the same
    column, like Windows.
  - New icons fill the first free cell (columns top to bottom) instead of
    being placed after the last icon, so they fill gaps.
  - Cells are 90px wide; the row height follows the font so two lines of
    label text fit (at least 75px). Labels wrap to two lines and ellipsize
    instead of overlapping the icon below.
- **My Documents desktop icon** (`5468e55f`): points at the Documents folder;
  it had no path before.
- **Extended paths in URIs** (`e71f6164`): a `??` delimiter that arrives
  escaped as `%3F%3F` (eg. `explorer "::{GUID}??/Folder"` passed through a
  GFile URI) is recognised, and the extended path is unescaped.
- **Explorer opens the extended path** (`f81f6d83`): Explorer kept only the
  GUID part of `::{GUID}??/Folder` from its command line, so opening a folder
  on the desktop showed the Desktop. It now navigates to both parts.

## Setup (OOBE) and tools

- **Window manager defaults for new users** (`a17fa22e`): title bar buttons
  are Minimize, Maximize, Close (no Shade); one workspace instead of four;
  Alt+Tab shows the icon grid instead of window previews.
- **GTK sound module for new users** (`109dbcd9`): `Gtk/Modules` is set to
  `canberra-gtk-module` so GTK apps play event sounds from the XP sound
  theme; the module package is a runtime dependency of the setup on every
  packaging target.
- **wmctrl dependency** (`ebde978b`): the setup depends on `wmctrl`, which
  the Win+D (show desktop) shortcut runs, on every packaging target.
- **Installation checker** (`afba7d54`): `tools/chkinst/chkinst.sh`, a
  read-only script that checks the installed shell components, LightDM logon
  screen, session startup (including that `xfce4-panel` and `xfdesktop` are
  not running, and that remote desktop logins use their own D-Bus session),
  appearance, sounds and Win key shortcuts, and prints a suggested fix for
  each problem.

## Start menu

- **Search opens the taskband search popup** (`a30687b7`): the Start menu's
  Search runs `wintc-taskband --search` when the Search toolbar is installed,
  otherwise catfish / xfce4-appfinder as before.
- **Printers and Faxes, Connect To, Help and Support** (`ff5821e9`)
  - Printers and Faxes opens the WinTC Printers applet in Explorer when it is
    installed, otherwise system-config-printer or KDE printer settings.
  - Connect To opens the network connections manager (nm-connection-editor,
    KDE network settings, or Xfce settings).
  - Help and Support opens the project wiki on GitHub in the web browser.
  - The most frequently used list stopped padding itself with programs that
    were never launched (reverted by `70f13f40`, see below).
- **Connect To submenu, MFU filters** (`70f13f40`)
  - Connect To is an XP-style submenu again, listing the same network
    connections as the notification area (opens Status when connected,
    otherwise the wireless networks list), then Show all connections.
  - The most frequently used list is padded with not-yet-used programs again,
    but skips entries only meant for other desktops (`OnlyShowIn`) and command
    lines listed in the user's `~/.config/wintc/shell/mfu-hidden` file (read
    when the taskband starts).
- **Show all connections icon** (`d8599ee9`): loaded with
  `gtk_image_set_from_icon_name`; no visible change (the icon was never
  missing, the Connect To tooltip was covering it).

## Search

- **Search toolbar** (`da04b40d`)
  - New taskband toolbar extension (`shell/shext/srchbar`, package
    `libwintc-toolbar-search`): a Search button that opens a popup with a
    search box, showing Best match, Apps and Settings as you type.
  - Results come from GLib's desktop app search, which matches names,
    keywords and descriptions. The best match is the first app whose name
    starts with the query, otherwise the top result.
  - Enter launches the selected (or first) result, Up/Down move through the
    results, Escape closes the popup. The search box is cleared each time the
    popup opens.
  - `wintc-taskband --search` toggles the popup, also when the Search button
    is not shown on the taskband (right click the taskband, Toolbars > Search
    to show it). Reopening is ignored for 150ms after the popup closes.
  - OOBE binds Win+S to `wintc-taskband --search`.
- **Taskband: user picture, Win key shortcuts, search, icons** (`db2b17fe`)
  - The Start menu user picture opens a picture picker: built-in pictures or
    browse for your own. The choice is saved as a PNG in `~/.face` and sent to
    AccountsService so the logon screen shows it too.
  - OOBE keyboard shortcuts: Win (Start menu), Win+L (Log Off dialog), Win+S
    (search), Win+D (show desktop, via `wmctrl`).
  - The Start menu Search action launches catfish or xfce4-appfinder.
  - Xfce settings app icons are mapped to Luna icons.
  - The taskband README documents the Win key shortcuts.
