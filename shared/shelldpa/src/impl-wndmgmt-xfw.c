#include <dlfcn.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <wintc/comgtk.h>

#include "../public/api.h"
#include "impl-wndmgmt-xfw.h"
#include "dll/xfw.h"

//
// FORWARD DECLARATIONS
//
static void xfw_shutdown(void);
static void xfw_window_close(
    WinTCWndMgmtWindow* window,
    guint64             timestamp
);
static GdkPixbuf* xfw_window_get_mini_icon(
    WinTCWndMgmtWindow* window
);
static void xfw_window_maximize(
    WinTCWndMgmtWindow* window
);
static void xfw_window_minimize(
    WinTCWndMgmtWindow* window
);
static void xfw_window_unmaximize(
    WinTCWndMgmtWindow* window
);
static void xfw_window_unminimize(
    WinTCWndMgmtWindow* window,
    guint64             timestamp
);

static void init_optional_xfw(void);
static void xfw_screen_toggle_show_desktop(
    WinTCWndMgmtScreen* screen
);
static gboolean xfw_window_is_on_active_workspace(
    WinTCWndMgmtWindow* window
);
static gboolean xfw_window_is_normal(
    WinTCWndMgmtWindow* window
);
static void xfw_window_set_geometry(
    WinTCWndMgmtWindow* window,
    gint                x,
    gint                y,
    gint                width,
    gint                height
);

//
// OPTIONAL FUNCS
//
// Resolved separately so an older libxfce4windowing without them still works,
// the matching API functions are just left NULL
//
static GList* (*p_xfw_screen_get_windows) (void* screen) = NULL;
static gboolean (*p_xfw_screen_get_show_desktop) (void* screen) = NULL;
static void (*p_xfw_screen_set_show_desktop) (
    void*    screen,
    gboolean show
) = NULL;
static void* (*p_xfw_screen_get_workspace_manager) (void* screen) = NULL;
static GList* (*p_xfw_workspace_manager_list_workspace_groups) (
    void* manager
) = NULL;
static void* (*p_xfw_workspace_group_get_active_workspace) (
    void* group
) = NULL;
static gboolean (*p_xfw_window_is_on_workspace) (
    void* window,
    void* workspace
) = NULL;
static gint (*p_xfw_window_get_window_type) (void* window) = NULL;
static gboolean (*p_xfw_window_set_geometry) (
    void*               window,
    const GdkRectangle* rect,
    GError**            error
) = NULL;

#define XFW_WINDOW_TYPE_NORMAL 0

//
// PUBLIC FUNCTIONS
//
gboolean init_wndmgmt_xfw_impl(void)
{
    if (!init_dll_xfw())
    {
        WINTC_LOG_USER_DEBUG("%s", "WNDMGMT: Can't use libxfce4windowing");
        return FALSE;
    }

    // We're good, implement the API
    //
    wintc_wndmgmt_screen_get_active_window = p_xfw_screen_get_active_window;
    wintc_wndmgmt_screen_get_default       = p_xfw_screen_get_default;
    wintc_wndmgmt_shutdown                 = &xfw_shutdown;
    wintc_wndmgmt_window_close             = &xfw_window_close;
    wintc_wndmgmt_window_get_mini_icon     = &xfw_window_get_mini_icon;
    wintc_wndmgmt_window_get_name          = p_xfw_window_get_name;
    wintc_wndmgmt_window_is_minimized      = p_xfw_window_is_minimized;
    wintc_wndmgmt_window_is_maximized      = p_xfw_window_is_maximized;
    wintc_wndmgmt_window_is_skip_tasklist  = p_xfw_window_is_skip_tasklist;
    wintc_wndmgmt_window_maximize          = &xfw_window_maximize;
    wintc_wndmgmt_window_minimize          = &xfw_window_minimize;
    wintc_wndmgmt_window_unmaximize        = &xfw_window_unmaximize;
    wintc_wndmgmt_window_unminimize        = &xfw_window_unminimize;

    init_optional_xfw();

    return TRUE;
}

// PRIVATE FUNCTIONS
//
static void xfw_shutdown(void)
{
    // Nothing to do! xfce4windowing doesn't expose any shutdown method
}

static void xfw_window_close(
    WinTCWndMgmtWindow* window,
    guint64             timestamp
)
{
    GError* error = NULL;

    p_xfw_window_close(window, timestamp, &error);

    wintc_log_error_and_clear(&error);
}

static GdkPixbuf* xfw_window_get_mini_icon(
    WinTCWndMgmtWindow* window
)
{
    GdkPixbuf* icon = p_xfw_window_get_icon(window, 16, 1);

    g_object_ref(icon);

    return icon;
}

static void xfw_window_maximize(
    WinTCWndMgmtWindow* window
)
{
    p_xfw_window_set_maximized(window, TRUE, NULL);
}

static void xfw_window_minimize(
    WinTCWndMgmtWindow* window
)
{
    p_xfw_window_set_minimized(window, TRUE, NULL);
}

static void xfw_window_unmaximize(
    WinTCWndMgmtWindow* window
)
{
    p_xfw_window_set_maximized(window, FALSE, NULL);
}

static void xfw_window_unminimize(
    WinTCWndMgmtWindow* window,
    guint64             timestamp
)
{
    GError* error = NULL;

    p_xfw_window_activate(window, NULL, timestamp, &error);

    wintc_log_error_and_clear(&error);
}

static void init_optional_xfw(void)
{
    void* dl_xfw =
        dlopen("libxfce4windowing-0.so.0", RTLD_LAZY | RTLD_LOCAL);

    if (!dl_xfw)
    {
        return;
    }

    p_xfw_screen_get_windows =
        dlsym(dl_xfw, "xfw_screen_get_windows");
    p_xfw_screen_get_show_desktop =
        dlsym(dl_xfw, "xfw_screen_get_show_desktop");
    p_xfw_screen_set_show_desktop =
        dlsym(dl_xfw, "xfw_screen_set_show_desktop");
    p_xfw_screen_get_workspace_manager =
        dlsym(dl_xfw, "xfw_screen_get_workspace_manager");
    p_xfw_workspace_manager_list_workspace_groups =
        dlsym(dl_xfw, "xfw_workspace_manager_list_workspace_groups");
    p_xfw_workspace_group_get_active_workspace =
        dlsym(dl_xfw, "xfw_workspace_group_get_active_workspace");
    p_xfw_window_is_on_workspace =
        dlsym(dl_xfw, "xfw_window_is_on_workspace");
    p_xfw_window_get_window_type =
        dlsym(dl_xfw, "xfw_window_get_window_type");
    p_xfw_window_set_geometry =
        dlsym(dl_xfw, "xfw_window_set_geometry");

    if (p_xfw_screen_get_windows)
    {
        wintc_wndmgmt_screen_get_windows = p_xfw_screen_get_windows;
    }

    if (p_xfw_screen_get_show_desktop && p_xfw_screen_set_show_desktop)
    {
        wintc_wndmgmt_screen_toggle_show_desktop =
            &xfw_screen_toggle_show_desktop;
    }

    if (
        p_xfw_screen_get_workspace_manager            &&
        p_xfw_workspace_manager_list_workspace_groups &&
        p_xfw_workspace_group_get_active_workspace    &&
        p_xfw_window_is_on_workspace
    )
    {
        wintc_wndmgmt_window_is_on_active_workspace =
            &xfw_window_is_on_active_workspace;
    }

    if (p_xfw_window_get_window_type)
    {
        wintc_wndmgmt_window_is_normal = &xfw_window_is_normal;
    }

    if (p_xfw_window_set_geometry)
    {
        wintc_wndmgmt_window_set_geometry = &xfw_window_set_geometry;
    }
}

static void xfw_screen_toggle_show_desktop(
    WinTCWndMgmtScreen* screen
)
{
    p_xfw_screen_set_show_desktop(
        screen,
        !p_xfw_screen_get_show_desktop(screen)
    );
}

static gboolean xfw_window_is_on_active_workspace(
    WinTCWndMgmtWindow* window
)
{
    void* manager =
        p_xfw_screen_get_workspace_manager(
            p_xfw_screen_get_default()
        );

    if (!manager)
    {
        return TRUE;
    }

    // Check every workspace group (one per monitor setup, usually just one)
    //
    GList* groups = p_xfw_workspace_manager_list_workspace_groups(manager);

    if (!groups)
    {
        return TRUE;
    }

    for (GList* iter = groups; iter; iter = iter->next)
    {
        void* workspace =
            p_xfw_workspace_group_get_active_workspace(iter->data);

        if (!workspace || p_xfw_window_is_on_workspace(window, workspace))
        {
            return TRUE;
        }
    }

    return FALSE;
}

static gboolean xfw_window_is_normal(
    WinTCWndMgmtWindow* window
)
{
    return p_xfw_window_get_window_type(window) == XFW_WINDOW_TYPE_NORMAL;
}

static void xfw_window_set_geometry(
    WinTCWndMgmtWindow* window,
    gint                x,
    gint                y,
    gint                width,
    gint                height
)
{
    GError*      error = NULL;
    GdkRectangle rect  = { x, y, width, height };

    if (!p_xfw_window_set_geometry(window, &rect, &error))
    {
        wintc_log_error_and_clear(&error);
    }
}
