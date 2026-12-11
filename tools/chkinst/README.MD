# Installation Checker
`chkinst.sh` checks that an installed system is set up to run the WinTC shell for the current user. It only reads state and never changes anything, so it is safe to run at any time, no `sudo` needed.

```
tools/chkinst/chkinst.sh
```

## What it checks
- **Installed components** - the shell programs, the Address and Search toolbars, the Printers and Faxes control panel, and any half-installed `wintc` packages
- **Login screen** - LightDM is the display manager, uses the `wintc-logonui` greeter, and no other display manager is enabled
- **Desktop session** - the taskband and desktop start at login, `xfce4-panel` and `xfdesktop` are not started or running, and xrdp logins get their own D-Bus session
- **Appearance** - Xfce settings for theme, icons, cursors, font and title bar buttons, compared with the first-run setup defaults, and whether the chosen themes are installed
- **Sounds** - sound theme, event sounds, the GTK sound module (`canberra-gtk-module`) and whether audio output is muted
- **Keyboard shortcuts** - Windows key (Start menu), Win+S (Search) and Win+L (Log Off)

Every warning or failure prints a suggested command to fix it.

## Results
Each line is `OK`, `WARN` (works, but differs from the XP setup) or `FAIL` (something is broken or missing).

The exit code is `0` when everything passes, `1` when there are only warnings, and `2` when anything failed.
