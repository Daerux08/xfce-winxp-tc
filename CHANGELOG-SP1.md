# Service Pack 1 changelog

Changes on the `Service-Pack-1` branch that are not in `master`, newest
first. Each entry names the commit that made the change (by its ID, or for
newer entries, by a heading matching the commit title).

## Taskband: calendar when clicking the clock

- Clicking the taskbar clock opens a month calendar in the corner above it,
  styled like XP's calendar, with today highlighted.
- The arrows (or the mouse wheel) change the month and year; "Today" at the
  bottom goes back to the current month.
- Clicking the clock again, clicking elsewhere or pressing Escape closes it.
  Right-clicking the clock still opens the taskbar's menu.

## Taskband: stays on top, except under full screen games

- The taskbar is kept on top of other windows again, like "Keep the taskbar
  on top of other windows" in XP (upstream had turned this off, #654,
  because it covered full screen windows).
- While the active window is full screen, or fills the whole monitor
  (borderless windowed games), the taskbar goes underneath it.
- Alt+Tab (or clicking) away from such a window brings the taskbar back on
  top straight away; switching back to the game puts it underneath again.
- It goes by the topmost window on the taskbar's monitor, not the active
  window, so focusing a window on another monitor doesn't put the taskbar
  over a full screen window on this one (upstream #209).
- Pressing the Windows key over a full screen game shows the taskbar along
  with the Start menu (the same for the taskbar's other popups).

## Taskband: tray icons without Activate show their menu on a left click

- Left-clicking the tray icon of a program that doesn't implement the
  StatusNotifierItem Activate method (Discord and other Electron apps, Steam)
  showed "GDBus.Error:org.freedesktop.DBus.Error.UnknownMethod: No such method
  'Activate'". It now opens the program's menu instead, like other desktops.
- Icons that say they are only a menu (ItemIsMenu) open the menu on a left
  click straight away.
- Right-clicking an icon that has no menu no longer passes a NULL menu to GTK.
- Activate is given screen coordinates, as the spec asks, instead of
  coordinates inside the icon.

## Taskband: keyboard language indicator in the notification area

- New indicator at the left of the notification area showing the active
  keyboard layout (EN, BG, ...), like XP's minimized Language bar. Hovering
  shows the layout's full name.
- Clicking it (left or right) opens a menu of the configured layouts with the
  active one ticked; picking one switches to it.
- It follows layout changes made any other way (e.g. the Win+Space shortcut),
  and reloads when layouts are added or removed in the keyboard settings. It
  hides itself while only one layout is configured.
- New dependency: libX11 (taskband deps and every distro's dependency map).

## Desktop: fix a crash when a monitor is reconnected

- The desktop crashed (leaving a black screen with no icons) when a monitor
  was switched off and on again or reconnected: the new monitor's icon view
  is shown before it has a model, and the icon placement code from "Desktop:
  icons keep a stable order" read its icon list, which doesn't exist yet.
  The view now skips placement until a model is attached.
- The icon list is also cleared when the view's model is detached, instead
  of being left pointing at freed memory.

## Store taskbar, Quick Launch and Start menu settings in the registry

- The settings added on this branch now live in the WinTC registry like the
  rest of the shell's settings, instead of JSON files in
  `~/.config/wintc/taskband`:
  - Lock the Taskbar: `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced`,
    `TaskbarSizeMove` (DWORD, 1 = unlocked; missing or 0 = locked, as on XP)
  - Quick Launch button order: `...\Explorer\Taskband`, `QuickLaunchOrder`
    (string, one file name per line)
  - Start menu pinned programs: `...\Explorer\StartPage`, `PinnedItems`
    (string, one `.desktop` path per line)
- The Start menu notices pin changes by comparing the value with the one it
  last built the menu from (it used to check the file's modified time).
- json-glib is no longer needed (removed from the taskband and search
  toolbar dependencies and from the distro dependency maps); they use
  wintc-registry and wintc-syscfg instead.

## Taskband: task buttons can be reordered while the taskbar is locked

- Locking the taskbar no longer stops task buttons being dragged to reorder
  them; it only fixes Quick Launch and hides the grips.

## Taskband: make Lock the Taskbar work

- **Lock the Taskbar** in the taskbar's right-click menu works, with a tick
  when locked. The taskbar starts locked, like XP, and the choice is saved
  in `~/.config/wintc/taskband/taskband.json` (`{ "locked": true }`).
- Locked: Quick Launch buttons can't be dragged to rearrange them. Adding
  and removing Quick Launch shortcuts still works. Task buttons can always be
  dragged to reorder them, locked or not (like Windows 7 and later).
- Unlocked: XP-style dotted grips appear at the start of Quick Launch and of
  the task buttons, and Quick Launch buttons can be dragged around.
- Letting go of the mouse somewhere other than the task button you pressed
  no longer counts as a click on it (before, it would switch to that
  window).

## Desktop: icons keep a stable order

- Desktop icons no longer come back in a different order every time the
  desktop starts. They are always laid out as My Documents, My Computer,
  My Network Places, Recycle Bin, then folders and files A to Z.
- Cause: the icons were sorted correctly in the list, but placed on screen in
  the order they happened to arrive, which changed between runs (My Network
  Places gets a random ID each start).
- Folder views in Explorer use the same code; their order is unchanged.

## Search: file results, right-click menu, drag results to the desktop

- Win+S also searches your home folder for files and folders by name. It
  starts 3 seconds after you start typing ("Searching for files..." shows
  meanwhile if no apps match), then searches again shortly after each change.
  Up to 8 results appear under "Files" with the folder they are in; names
  starting with the query and shallower items come first. Hidden folders are
  skipped and folder links are not followed; a search stops after 4 seconds
  or 500,000 entries. Enter or a click opens the file with its usual program.
- Right-click any result for **Open**, **Open file location** (opens the
  containing folder in Explorer), **Pin to / Unpin from Quick Launch**,
  **Pin to / Unpin from Start menu** (programs only) and **Create desktop
  shortcut**. Programs are pinned and put on the desktop as a copy of their
  launcher; files and folders as a link ("Shortcut to X" on the desktop).
- The search popup stays open while its right-click menu is shown, and closes
  afterwards if you clicked somewhere else.
- Drag an app or setting result onto the desktop (or Quick Launch) to make a
  shortcut; the popup gets out of the way as the drag starts.
- New dependencies for the search toolbar: json-glib and wintc-exec.

## Start menu pinned items; folders show program names for launchers

- The Start menu shows pinned programs under Internet and E-mail (up to 16).
  They are read from `~/.config/wintc/taskband/start-pinned.json`
  (`{ "pinned": [ "/path/to/app.desktop", ... ] }`), and the menu rebuilds
  itself the next time it opens after that file changes. Programs that no
  longer exist are skipped. (The search popup's "Pin to Start menu" writes
  this file.)
- Desktop and Explorer folders show launchers (`.desktop` files) by their
  program name, e.g. "Mousepad" rather than `org.xfce.mousepad.desktop`, like
  Windows hides `.lnk`. Opening, deleting and the other actions still use the
  real file name.

## Taskband: add shortcuts to Quick Launch by drag and drop, remember their order

- Drop programs, files or folders onto the Quick Launch area (right of the
  Start button) to add a shortcut. Launchers (`.desktop` files) are copied
  into `~/.config/wintc/quick-launch`; anything else gets a link to the
  original. The new button goes where it was dropped. Names already taken get
  " (2)", " (3)" and so on.
- Drag Quick Launch buttons left or right to reorder them; letting go after a
  drag does not launch the program.
- Right-click a Quick Launch button for **Open** and **Remove from Quick
  Launch** (removes only the shortcut, not the original).
- The button order is saved in `~/.config/wintc/taskband/quick-launch.json`
  (`{ "order": [ file names ] }`) and restored on start. New files go on the
  end, in alphabetical order; files that are gone are dropped from the list.
- Folders (and links to folders) in the Quick Launch folder now get buttons
  too; before, only regular files did.
- Renames and moves into or out of the Quick Launch folder are now noticed.
- The Quick Launch area keeps a small width when empty, so there is somewhere
  to drop the first shortcut.
- New dependency: json-glib (added to the taskband deps and every distro's
  dependency map).

## Taskband: make the taskbar context menu work

- **Cascade Windows**, **Tile Windows Horizontally** and **Tile Windows
  Vertically** work: they arrange the normal, non-minimized windows on the
  current workspace within the work area of the taskbar's monitor
  (unmaximizing them first). Horizontal stacks windows top to bottom,
  vertical places them side by side; with more windows both become a grid.
  Cascade makes windows 2/3 of the work area, offset 28px each.
- **Show the Desktop** toggles showing the desktop.
- **Task Manager** opens the Task Manager (`taskmgr`).
- These were all greyed out: the taskbar only provided the Toolbars actions.
  Lock the Taskbar, Properties and New Toolbar are still greyed out (not
  implemented yet).
- The display protocol library (`libwintc-shelldpa`) has new optional window
  management functions for this, for both libxfce4windowing and libwnck:
  list a screen's windows, toggle show desktop, check whether a window is
  normal and on the active workspace, and move/resize a window. They are
  resolved separately from the required functions, so an older library
  without them still works (the menu items then do nothing).

## Desktop and Explorer: working folder menu, Delete key, drop on Recycle Bin

- **Folder right click menu**: Open, Explore, Cut, Copy, Create Shortcut,
  Delete and Rename work; they were all greyed out (they pointed at actions
  that did not exist). Search, Sharing and Security, Send To and Properties
  are still greyed out (not implemented yet).
- **File right click menu**: Create Shortcut works, and Rename is added.
- **Open / Explore on a folder** opens it in Explorer, like double clicking
  it, instead of handing it to the system's default file manager.
- **Rename**: asks for the new name in a dialog, with the name selected up to
  the extension, like Windows.
- **Create Shortcut**: makes a "Shortcut to X" next to the item (a symbolic
  link), or "Shortcut (2) to X" and so on if that name is taken.
- **Keyboard**: Delete sends the selected items to the Recycle Bin, F2 renames
  the selected item. Delete did nothing before.
- **Desktop Recycle Bin icon** accepts drops: dropped files and folders go to
  the Recycle Bin. Before, the drop was refused and the dragged icon was just
  moved next to it.
- **Special desktop items**: My Computer, Recycle Bin etc. in a selection are
  no longer passed to the file actions (Delete, Cut...), which only work on
  real files and folders.
- **Drops copy when the source does not allow moving**: dropping onto the
  desktop or into a folder copies instead of moving when the dragged item can
  only be copied (eg. an app dragged out of search), as well as when Ctrl is
  held.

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
