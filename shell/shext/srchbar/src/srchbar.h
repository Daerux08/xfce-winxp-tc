#ifndef __SRCHBAR_H__
#define __SRCHBAR_H__

#include <glib.h>
#include <gtk/gtk.h>
#include <wintc/shellext.h>

//
// PUBLIC DEFINES
//

// The action registered on the host window, the taskband activates this for
// `wintc-taskband --search`
//
#define WINTC_SRCHBAR_ACTION_TOGGLE "toggle-search"

//
// GTK OOP BOILERPLATE
//
#define WINTC_TYPE_TOOLBAR_SEARCH (wintc_toolbar_search_get_type())

G_DECLARE_FINAL_TYPE(
    WinTCToolbarSearch,
    wintc_toolbar_search,
    WINTC,
    TOOLBAR_SEARCH,
    WinTCShextUIController
)

#endif
