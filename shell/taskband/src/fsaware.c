#include <glib.h>
#include <gdk/gdkx.h>
#include <gtk/gtk.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <wintc/comgtk.h>

#include "fsaware.h"

//
// PRIVATE ENUMS
//
typedef enum
{
    FSAWARE_REL_IGNORE,    // Ours, desktop, dock, hidden or another monitor
    FSAWARE_REL_ON_MONITOR,
    FSAWARE_REL_COVERS
} FsAwareRelation;

//
// PRIVATE STRUCTURES
//
typedef struct _FsAwareData
{
    GtkWindow* window;

    Display*   xdisplay;
    Window     xroot;

    Atom       atom_active_window;
    Atom       atom_client_list_stacking;
    Atom       atom_wm_state;
    Atom       atom_wm_state_fullscreen;
    Atom       atom_wm_window_type;
    Atom       atom_wm_window_type_desktop;
    Atom       atom_wm_window_type_dock;

    Window     watched;      // Topmost window on our monitor, if not ours
    guint      id_update;    // Pending idle update
    gint       keep_above;   // -1 until first set
} FsAwareData;

//
// FORWARD DECLARATIONS
//
static void fsaware_setup(
    FsAwareData* data
);
static void fsaware_queue_update(
    FsAwareData* data
);
static gboolean fsaware_update(
    gpointer user_data
);

static FsAwareRelation window_relation(
    FsAwareData* data,
    Window       xwnd
);
static void watch_window(
    FsAwareData* data,
    Window       xwnd
);

static GdkFilterReturn on_xevent(
    GdkXEvent* gdkxevent,
    GdkEvent*  event,
    gpointer   user_data
);
static void on_window_realize(
    GtkWidget* widget,
    gpointer   user_data
);
static void on_window_destroy(
    GtkWidget* widget,
    gpointer   user_data
);
static gboolean on_window_map_event(
    GtkWidget* widget,
    GdkEvent*  event,
    gpointer   user_data
);

//
// PUBLIC FUNCTIONS
//
void wintc_taskband_fsaware_attach(
    GtkWindow* window
)
{
    if (!GDK_IS_X11_DISPLAY(gtk_widget_get_display(GTK_WIDGET(window))))
    {
        return;
    }

    FsAwareData* data = g_new0(FsAwareData, 1);

    data->window     = window;
    data->keep_above = -1;

    g_signal_connect(
        window,
        "destroy",
        G_CALLBACK(on_window_destroy),
        data
    );

    // Keep above set before the window manager manages the window does not
    // stick, so apply it again once we're mapped
    //
    g_signal_connect(
        window,
        "map-event",
        G_CALLBACK(on_window_map_event),
        data
    );

    if (gtk_widget_get_realized(GTK_WIDGET(window)))
    {
        fsaware_setup(data);
    }
    else
    {
        g_signal_connect(
            window,
            "realize",
            G_CALLBACK(on_window_realize),
            data
        );
    }
}

//
// PRIVATE FUNCTIONS
//
static void fsaware_setup(
    FsAwareData* data
)
{
    if (data->xdisplay)
    {
        return;
    }

    GdkDisplay* display = gtk_widget_get_display(GTK_WIDGET(data->window));

    data->xdisplay = GDK_DISPLAY_XDISPLAY(display);
    data->xroot    = DefaultRootWindow(data->xdisplay);

    data->atom_active_window =
        XInternAtom(data->xdisplay, "_NET_ACTIVE_WINDOW", False);
    data->atom_client_list_stacking =
        XInternAtom(data->xdisplay, "_NET_CLIENT_LIST_STACKING", False);
    data->atom_wm_state =
        XInternAtom(data->xdisplay, "_NET_WM_STATE", False);
    data->atom_wm_state_fullscreen =
        XInternAtom(data->xdisplay, "_NET_WM_STATE_FULLSCREEN", False);
    data->atom_wm_window_type =
        XInternAtom(data->xdisplay, "_NET_WM_WINDOW_TYPE", False);
    data->atom_wm_window_type_desktop =
        XInternAtom(data->xdisplay, "_NET_WM_WINDOW_TYPE_DESKTOP", False);
    data->atom_wm_window_type_dock =
        XInternAtom(data->xdisplay, "_NET_WM_WINDOW_TYPE_DOCK", False);

    // Listen for _NET_ACTIVE_WINDOW and _NET_CLIENT_LIST_STACKING changes,
    // keeping whatever GDK already
    // selected on the root window
    //
    XWindowAttributes attrs;

    XGetWindowAttributes(data->xdisplay, data->xroot, &attrs);
    XSelectInput(
        data->xdisplay,
        data->xroot,
        attrs.your_event_mask | PropertyChangeMask
    );

    gdk_window_add_filter(NULL, on_xevent, data);

    fsaware_update(data);
}

static void fsaware_queue_update(
    FsAwareData* data
)
{
    if (data->id_update)
    {
        return;
    }

    data->id_update = g_idle_add(fsaware_update, data);
}

static gboolean fsaware_update(
    gpointer user_data
)
{
    FsAwareData* data = (FsAwareData*) user_data;

    data->id_update = 0;

    // Find the topmost window on our monitor, the stacking list is bottom to
    // top
    //
    // This rather than the active window, so that focusing a window on
    // another monitor doesn't bring us above a full screen window on ours
    // (#209), while Alt+Tab from a full screen game on our monitor still
    // does, as the window switched to is raised above the game
    //
    GdkDisplay*     display   = gtk_widget_get_display(GTK_WIDGET(data->window));
    Atom            ret_type  = None;
    gint            ret_fmt   = 0;
    gulong          ret_count = 0;
    gulong          ret_after = 0;
    guchar*         ret_data  = NULL;
    Window          topmost   = None;
    FsAwareRelation relation  = FSAWARE_REL_IGNORE;

    gdk_x11_display_error_trap_push(display);

    if (
        XGetWindowProperty(
            data->xdisplay,
            data->xroot,
            data->atom_client_list_stacking,
            0, G_MAXINT32,
            False,
            XA_WINDOW,
            &ret_type, &ret_fmt, &ret_count, &ret_after,
            &ret_data
        ) == Success &&
        ret_data && ret_type == XA_WINDOW
    )
    {
        Window* stacking = (Window*) ret_data;

        for (gulong i = ret_count; i > 0; i--)
        {
            relation = window_relation(data, stacking[i - 1]);

            if (relation != FSAWARE_REL_IGNORE)
            {
                topmost = stacking[i - 1];
                break;
            }
        }
    }

    if (ret_data)
    {
        XFree(ret_data);
    }

    gdk_x11_display_error_trap_pop_ignored(display);

    // If one of our own windows is active (eg. the Start menu opened with the
    // Windows key over a full screen game), we need to be on top too
    //
    gboolean own_active = FALSE;

    ret_data = NULL;

    gdk_x11_display_error_trap_push(display);

    if (
        XGetWindowProperty(
            data->xdisplay,
            data->xroot,
            data->atom_active_window,
            0, 1,
            False,
            XA_WINDOW,
            &ret_type, &ret_fmt, &ret_count, &ret_after,
            &ret_data
        ) == Success &&
        ret_data && ret_type == XA_WINDOW && ret_count == 1
    )
    {
        Window active = *((Window*) ret_data);

        own_active =
            active != None &&
            gdk_x11_window_lookup_for_display(display, active) != NULL;
    }

    if (ret_data)
    {
        XFree(ret_data);
    }

    gdk_x11_display_error_trap_pop_ignored(display);

    watch_window(data, topmost);

    // Stay on top unless that window should cover us
    //
    gint keep_above =
        relation == FSAWARE_REL_COVERS && !own_active ? 0 : 1;

    if (keep_above != data->keep_above)
    {
        data->keep_above = keep_above;

        gtk_window_set_keep_above(data->window, keep_above);
    }

    return G_SOURCE_REMOVE;
}

static FsAwareRelation window_relation(
    FsAwareData* data,
    Window       xwnd
)
{
    if (xwnd == None)
    {
        return FSAWARE_REL_IGNORE;
    }

    GdkDisplay* display = gtk_widget_get_display(GTK_WIDGET(data->window));

    // Our own windows (the taskband, Start menu...) never cover us
    //
    if (gdk_x11_window_lookup_for_display(display, xwnd))
    {
        return FSAWARE_REL_IGNORE;
    }

    FsAwareRelation    relation  = FSAWARE_REL_IGNORE;
    gboolean           fullscreen = FALSE;
    XWindowAttributes  attrs;
    Window             child;
    gint               x = 0;
    gint               y = 0;
    Atom               ret_type  = None;
    gint               ret_fmt   = 0;
    gulong             ret_count = 0;
    gulong             ret_after = 0;
    guchar*            ret_data  = NULL;

    gdk_x11_display_error_trap_push(display);

    // The desktop and docks are not 'covering' windows, even though the
    // desktop is the size of the monitor
    //
    if (
        XGetWindowProperty(
            data->xdisplay,
            xwnd,
            data->atom_wm_window_type,
            0, 32,
            False,
            XA_ATOM,
            &ret_type, &ret_fmt, &ret_count, &ret_after,
            &ret_data
        ) == Success &&
        ret_data && ret_type == XA_ATOM
    )
    {
        Atom* types = (Atom*) ret_data;

        for (gulong i = 0; i < ret_count; i++)
        {
            if (
                types[i] == data->atom_wm_window_type_desktop ||
                types[i] == data->atom_wm_window_type_dock
            )
            {
                XFree(ret_data);
                gdk_x11_display_error_trap_pop_ignored(display);
                return FSAWARE_REL_IGNORE;
            }
        }
    }

    if (ret_data)
    {
        XFree(ret_data);
        ret_data = NULL;
    }

    // Full screen per the window manager?
    //
    if (
        XGetWindowProperty(
            data->xdisplay,
            xwnd,
            data->atom_wm_state,
            0, 32,
            False,
            XA_ATOM,
            &ret_type, &ret_fmt, &ret_count, &ret_after,
            &ret_data
        ) == Success &&
        ret_data && ret_type == XA_ATOM
    )
    {
        Atom* states = (Atom*) ret_data;

        for (gulong i = 0; i < ret_count; i++)
        {
            if (states[i] == data->atom_wm_state_fullscreen)
            {
                fullscreen = TRUE;
                break;
            }
        }
    }

    if (ret_data)
    {
        XFree(ret_data);
    }

    // Where is it? Borderless windowed games are just a window the size of
    // the monitor
    //
    if (
        XGetWindowAttributes(data->xdisplay, xwnd, &attrs) &&
        attrs.map_state == IsViewable &&
        XTranslateCoordinates(
            data->xdisplay,
            xwnd,
            data->xroot,
            0, 0,
            &x, &y,
            &child
        )
    )
    {
        GdkMonitor*  monitor =
            gdk_display_get_monitor_at_window(
                display,
                gtk_widget_get_window(GTK_WIDGET(data->window))
            );
        GdkRectangle geo;
        gint         scale;

        gdk_monitor_get_geometry(monitor, &geo);
        scale = gdk_monitor_get_scale_factor(monitor);

        // X coordinates are device pixels
        //
        gint mon_x = geo.x * scale;
        gint mon_y = geo.y * scale;
        gint mon_r = (geo.x + geo.width)  * scale;
        gint mon_b = (geo.y + geo.height) * scale;
        gint wnd_r = x + attrs.width;
        gint wnd_b = y + attrs.height;

        gboolean on_monitor =
            x < mon_r && wnd_r > mon_x &&
            y < mon_b && wnd_b > mon_y;

        if (on_monitor)
        {
            relation =
                fullscreen ||
                (
                    x <= mon_x && y <= mon_y &&
                    wnd_r >= mon_r && wnd_b >= mon_b
                ) ?
                    FSAWARE_REL_COVERS :
                    FSAWARE_REL_ON_MONITOR;
        }
    }

    gdk_x11_display_error_trap_pop_ignored(display);

    return relation;
}

static void watch_window(
    FsAwareData* data,
    Window       xwnd
)
{
    if (xwnd == data->watched)
    {
        return;
    }

    GdkDisplay* display = gtk_widget_get_display(GTK_WIDGET(data->window));

    // Only ever select input on other programs' windows, never on our own
    // (that would replace GDK's event mask)
    //
    gdk_x11_display_error_trap_push(display);

    if (data->watched != None)
    {
        XSelectInput(data->xdisplay, data->watched, NoEventMask);
    }

    data->watched = None;

    if (
        xwnd != None &&
        !gdk_x11_window_lookup_for_display(display, xwnd)
    )
    {
        // State changes (going full screen) and resizes/moves
        //
        XSelectInput(
            data->xdisplay,
            xwnd,
            PropertyChangeMask | StructureNotifyMask
        );

        data->watched = xwnd;
    }

    gdk_x11_display_error_trap_pop_ignored(display);
}

//
// CALLBACKS
//
static GdkFilterReturn on_xevent(
    GdkXEvent* gdkxevent,
    WINTC_UNUSED(GdkEvent* event),
    gpointer   user_data
)
{
    FsAwareData* data = (FsAwareData*) user_data;
    XEvent*      xev  = (XEvent*) gdkxevent;

    switch (xev->type)
    {
        case PropertyNotify:
            if (
                (
                    xev->xproperty.window == data->xroot &&
                    (
                        xev->xproperty.atom == data->atom_active_window ||
                        xev->xproperty.atom == data->atom_client_list_stacking
                    )
                ) ||
                (
                    xev->xproperty.window == data->watched &&
                    xev->xproperty.atom   == data->atom_wm_state
                )
            )
            {
                fsaware_queue_update(data);
            }

            break;

        case ConfigureNotify:
        case MapNotify:
        case UnmapNotify:
            if (xev->xany.window == data->watched)
            {
                fsaware_queue_update(data);
            }

            break;

        case DestroyNotify:
            if (xev->xdestroywindow.window == data->watched)
            {
                data->watched = None;
                fsaware_queue_update(data);
            }

            break;

        default: break;
    }

    return GDK_FILTER_CONTINUE;
}

static void on_window_realize(
    WINTC_UNUSED(GtkWidget* widget),
    gpointer user_data
)
{
    fsaware_setup((FsAwareData*) user_data);
}

static gboolean on_window_map_event(
    WINTC_UNUSED(GtkWidget* widget),
    WINTC_UNUSED(GdkEvent* event),
    gpointer user_data
)
{
    FsAwareData* data = (FsAwareData*) user_data;

    if (data->xdisplay)
    {
        data->keep_above = -1;
        fsaware_queue_update(data);
    }

    return FALSE;
}

static void on_window_destroy(
    WINTC_UNUSED(GtkWidget* widget),
    gpointer user_data
)
{
    FsAwareData* data = (FsAwareData*) user_data;

    if (data->xdisplay)
    {
        gdk_window_remove_filter(NULL, on_xevent, data);
        watch_window(data, None);
    }

    if (data->id_update)
    {
        g_source_remove(data->id_update);
    }

    g_free(data);
}
