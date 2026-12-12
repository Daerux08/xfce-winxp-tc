#include <glib.h>

#include "../public/keys.h"

//
// PUBLIC CONSTANTS
//
const gchar* WINTC_CFG_REGKEY_DESKTOP = "HKCU\\Control Panel\\Desktop";

// TaskbarSizeMove (DWORD): 1 if the taskbar is unlocked (Lock the Taskbar)
//
const gchar* WINTC_CFG_REGKEY_EXPLORER_ADVANCED =
    "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";

// PinnedItems (SZ): Start menu pinned programs, one .desktop path per line
//
const gchar* WINTC_CFG_REGKEY_STARTPAGE =
    "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartPage";

// QuickLaunchOrder (SZ): Quick Launch button order, one file name per line
//
const gchar* WINTC_CFG_REGKEY_TASKBAND =
    "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Taskband";
