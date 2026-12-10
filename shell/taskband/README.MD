# wintc-taskband
This directory contains the source code for the taskband.

![image](https://github.com/rozniak/xfce-winxp-tc/assets/13258281/cb3ccda4-8a8f-402b-a096-19e90b6c681e)

## Keyboard Shortcut
The Start menu can be toggled from outside with `wintc-taskband --start`. The default keyboard shortcuts deployed by OOBE (`base/setup/oobe/src/res/xfconf-xfce4-keyboard-shortcuts.xml`) bind this to the `Win` key (`Super_L` / `Super_R`). On Xfce 4.18+ a lone-modifier shortcut fires on key release, so combinations like `Win`+`R` still work.

| Keys | Action |
|---|---|
| `Win` | Toggle Start menu |
| `Win`+`R` | Run dialog |
| `Win`+`L` | Log Off Windows dialog |
| `Win`+`D` | Show desktop |
| `Win`+`E` | File browser |
| `Win`+`S` | Search apps and settings (Search toolbar) |

## Search
`wintc-taskband --search` toggles the search popup, which finds apps and settings panels, with the best match first. It is provided by the Search toolbar extension (`shell/shext/srchbar`); the popup opens with `Win`+`S` even when the toolbar is not shown on the taskband. To show the search button, right click the taskband and choose **Toolbars > Search**.
