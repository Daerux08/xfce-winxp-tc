#include <dlfcn.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <wintc/comgtk.h>

#include "../public/api.h"
#include "impl-wndmgmt-wnck.h"
#include "dll/wnck.h"

//
// FORWARD DECLARATIONS
//
static GdkPixbuf* wnck_window_get_mini_icon_real(
    WinTCWndMgmtWindow* window
);
static void wnck_window_unminimize_real(
    WinTCWndMgmtWindow* window,
    guint64             timestamp
);
static void wnck_window_close_real(
    WinTCWndMgmtWindow* window,
    guint64             timestamp
);

static void init_optional_wnck(void);
static void wnck_screen_toggle_show_desktop_real(
    WinTCWndMgmtScreen* screen
);
static gboolean wnck_window_is_on_active_workspace_real(
    WinTCWndMgmtWindow* window
);
static gboolean wnck_window_is_normal_real(
    WinTCWndMgmtWindow* window
);
static void wnck_window_set_geometry_real(
    WinTCWndMgmtWindow* window,
    gint                x,
    gint                y,
    gint                width,
    gint                height
);

//
// OPTIONAL FUNCS
//
// Resolved separately from the required ones, the matching API functions are
// left NULL if they're missing
//
static GList* (*p_wnck_screen_get_windows) (void* screen) = NULL;
static gboolean (*p_wnck_screen_get_showing_desktop) (void* screen) = NULL;
static void (*p_wnck_screen_toggle_showing_desktop) (
    void*    screen,
    gboolean show
) = NULL;
static void* (*p_wnck_screen_get_active_workspace) (void* screen) = NULL;
static void* (*p_wnck_window_get_screen) (void* window) = NULL;
static gboolean (*p_wnck_window_is_on_workspace) (
    void* window,
    void* workspace
) = NULL;
static gint (*p_wnck_window_get_window_type) (void* window) = NULL;
static void (*p_wnck_window_set_geometry) (
    void* window,
    gint  gravity,
    gint  geometry_mask,
    gint  x,
    gint  y,
    gint  width,
    gint  height
) = NULL;

#define WNCK_WINDOW_NORMAL          0
#define WNCK_WINDOW_GRAVITY_CURRENT 0
#define WNCK_WINDOW_CHANGE_ALL      (1 | 2 | 4 | 8) // X, Y, width, height

//
// PUBLIC FUNCTIONS
//
gboolean init_wndmgmt_wnck_impl(void)
{
    if (!init_dll_wnck())
    {
        WINTC_LOG_USER_DEBUG("%s", "WNDMGMT: Can't use libwnck");
        return FALSE;
    }

    // We're good, implement the API
    //
    wintc_wndmgmt_screen_get_active_window = p_wnck_screen_get_active_window;
    wintc_wndmgmt_screen_get_default       = p_wnck_screen_get_default;
    wintc_wndmgmt_shutdown                 = p_wnck_shutdown;
    wintc_wndmgmt_window_close             = &wnck_window_close_real;
    wintc_wndmgmt_window_get_mini_icon     = &wnck_window_get_mini_icon_real;
    wintc_wndmgmt_window_get_name          = p_wnck_window_get_name;
    wintc_wndmgmt_window_is_maximized      = p_wnck_window_is_maximized;
    wintc_wndmgmt_window_is_minimized      = p_wnck_window_is_minimized;
    wintc_wndmgmt_window_is_skip_tasklist  = p_wnck_window_is_skip_tasklist;
    wintc_wndmgmt_window_maximize          = p_wnck_window_maximize;
    wintc_wndmgmt_window_minimize          = p_wnck_window_minimize;
    wintc_wndmgmt_window_unmaximize        = p_wnck_window_unmaximize;
    wintc_wndmgmt_window_unminimize        = &wnck_window_unminimize_real;

    p_wnck_set_client_type(WNCK_CLIENT_TYPE_PAGER);

    init_optional_wnck();

    return TRUE;
}

//
// PRIVATE FUNCTIONS
//
static GdkPixbuf* wnck_window_get_mini_icon_real(
    WinTCWndMgmtWindow* window
)
{
    GdkPixbuf*    icon_from_wnd = p_wnck_window_get_mini_icon(window);
    GdkPixbuf*    icon_resolv;
    GtkIconTheme* icon_theme;
    GdkPixbuf*    ret_icon;
    const gchar*  wm_class;

    ret_icon = icon_from_wnd;

    if (p_wnck_window_get_icon_is_fallback(window))
    {
        // Try resolving an icon in the theme using WM_CLASS
        //
        wm_class = p_wnck_window_get_class_instance_name(window);

        if (wm_class)
        {
            icon_theme = gtk_icon_theme_get_default();

            WINTC_LOG_DEBUG(
                "dpa: look up icon for wnd %p using WM_CLASS %s",
                window,
                wm_class
            );

            icon_resolv =
                gtk_icon_theme_load_icon(
                    icon_theme,
                    wm_class,
                    16, // GTK_ICON_SIZE_MENU
                    GTK_ICON_LOOKUP_FORCE_SIZE,
                    NULL
                );

            if (icon_resolv)
            {
                ret_icon = icon_resolv; // Pass on
            }
        }
    }

    // If we're returning the window's icon, we need to add our own ref
    //
    if (ret_icon == icon_from_wnd)
    {
        g_object_ref(ret_icon);
    }

    return ret_icon;
}

static void wnck_window_unminimize_real(
    WinTCWndMgmtWindow* window,
    guint64             timestamp
)
{
    p_wnck_window_unminimize(
        window,
        (guint32) timestamp
    );
}
static void wnck_window_close_real(
    WinTCWndMgmtWindow* window,
    guint64             timestamp
)
{
    p_wnck_window_close(
        window,
        (guint32) timestamp
    );
}

static void init_optional_wnck(void)
{
    void* dl_wnck = dlopen("libwnck-3.so.0", RTLD_LAZY | RTLD_LOCAL);

    if (!dl_wnck)
    {
        return;
    }

    p_wnck_screen_get_windows =
        dlsym(dl_wnck, "wnck_screen_get_windows");
    p_wnck_screen_get_showing_desktop =
        dlsym(dl_wnck, "wnck_screen_get_showing_desktop");
    p_wnck_screen_toggle_showing_desktop =
        dlsym(dl_wnck, "wnck_screen_toggle_showing_desktop");
    p_wnck_screen_get_active_workspace =
        dlsym(dl_wnck, "wnck_screen_get_active_workspace");
    p_wnck_window_get_screen =
        dlsym(dl_wnck, "wnck_window_get_screen");
    p_wnck_window_is_on_workspace =
        dlsym(dl_wnck, "wnck_window_is_on_workspace");
    p_wnck_window_get_window_type =
        dlsym(dl_wnck, "wnck_window_get_window_type");
    p_wnck_window_set_geometry =
        dlsym(dl_wnck, "wnck_window_set_geometry");

    if (p_wnck_screen_get_windows)
    {
        wintc_wndmgmt_screen_get_windows = p_wnck_screen_get_windows;
    }

    if (
        p_wnck_screen_get_showing_desktop &&
        p_wnck_screen_toggle_showing_desktop
    )
    {
        wintc_wndmgmt_screen_toggle_show_desktop =
            &wnck_screen_toggle_show_desktop_real;
    }

    if (
        p_wnck_screen_get_active_workspace &&
        p_wnck_window_get_screen           &&
        p_wnck_window_is_on_workspace
    )
    {
        wintc_wndmgmt_window_is_on_active_workspace =
            &wnck_window_is_on_active_workspace_real;
    }

    if (p_wnck_window_get_window_type)
    {
        wintc_wndmgmt_window_is_normal = &wnck_window_is_normal_real;
    }

    if (p_wnck_window_set_geometry)
    {
        wintc_wndmgmt_window_set_geometry = &wnck_window_set_geometry_real;
    }
}

static void wnck_screen_toggle_show_desktop_real(
    WinTCWndMgmtScreen* screen
)
{
    p_wnck_screen_toggle_showing_desktop(
        screen,
        !p_wnck_screen_get_showing_desktop(screen)
    );
}

static gboolean wnck_window_is_on_active_workspace_real(
    WinTCWndMgmtWindow* window
)
{
    void* workspace =
        p_wnck_screen_get_active_workspace(
            p_wnck_window_get_screen(window)
        );

    return !workspace || p_wnck_window_is_on_workspace(window, workspace);
}

static gboolean wnck_window_is_normal_real(
    WinTCWndMgmtWindow* window
)
{
    return p_wnck_window_get_window_type(window) == WNCK_WINDOW_NORMAL;
}

static void wnck_window_set_geometry_real(
    WinTCWndMgmtWindow* window,
    gint                x,
    gint                y,
    gint                width,
    gint                height
)
{
    p_wnck_window_set_geometry(
        window,
        WNCK_WINDOW_GRAVITY_CURRENT,
        WNCK_WINDOW_CHANGE_ALL,
        x,
        y,
        width,
        height
    );
}
