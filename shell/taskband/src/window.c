#include <gdk/gdk.h>
#include <json-glib/json-glib.h>
#include <math.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <wintc/comgtk.h>
#include <wintc/exec.h>
#include <wintc/shelldpa.h>
#include <wintc/shellext.h>

#include "application.h"
#include "intapi.h"
#include "window.h"
#include "qaccess/toolbar.h"
#include "start/toolbar.h"
#include "systray/toolbar.h"
#include "taskbuttons/toolbar.h"

#define TASKBAND_HEIGHT 30

#define TB_LAYOUT_GROUP_NAME "ToolbarLayout"
#define TB_LAYOUT_KEY_PRE    "Pre"
#define TB_LAYOUT_KEY_POST   "Post"

#define PRE_TOOLBARS  0
#define POST_TOOLBARS 1

//
// PRIVATE ENUMS
//
typedef enum
{
    WINTC_TASKBAND_TOOLBAR_START,
    WINTC_TASKBAND_TOOLBAR_QUICK_ACCESS,
    WINTC_TASKBAND_TOOLBAR_PRE_BUTTONS,
    WINTC_TASKBAND_TOOLBAR_BUTTONS,
    WINTC_TASKBAND_TOOLBAR_POST_BUTTONS,
    WINTC_TASKBAND_TOOLBAR_NOTIFICATION_AREA
} WinTCTaskbandToolbarId;

//
// FORWARD DECLARATIONS
//
static void wintc_taskband_window_ishext_shell_window_interface_init(
    WinTCIShextShellWindowInterface* iface
);
static void wintc_taskband_window_ishext_ui_host_interface_init(
    WinTCIShextUIHostInterface* iface
);

static void wintc_taskband_window_dispose(
    GObject* object
);

static void wintc_taskband_window_get_location(
    WinTCIShextShellWindow* shwnd,
    WinTCShextPathInfo*     path_info
);
static WinTCShextBrowserMode wintc_taskband_window_get_mode(
    WinTCIShextShellWindow* shwnd
);
static gboolean wintc_taskband_window_navigate(
    WinTCIShextShellWindow*   shwnd,
    const WinTCShextPathInfo* path_info,
    GError**                  error
);
static gboolean wintc_taskband_window_navigate_simple(
    WinTCIShextShellWindow* shwnd,
    const gchar*            path,
    GError**                error
);

static GtkWidget* wintc_taskband_window_get_ext_widget(
    WinTCIShextUIHost* host,
    guint              ext_id,
    GType              expected_type,
    gpointer           ctx
);

static GtkWidget* wintc_taskband_window_get_context_menu(
    WinTCTaskbandWindow* taskband
);
static void wintc_taskband_window_restore_toolbar_layout(
    WinTCTaskbandWindow* taskband
);
static void wintc_taskband_window_save_toolbar_layout(
    WinTCTaskbandWindow* taskband
);
static void wintc_taskband_window_toggle_toolbar(
    WinTCTaskbandWindow* taskband,
    const gchar*         tb_soname,
    gint                 prefer_region
);

static void action_toolbar_toggle(
    GSimpleAction* self,
    GVariant*      parameter,
    gpointer       user_data
);

static gboolean on_window_button_release_event(
    GtkWidget*      self,
    GdkEventButton* event,
    gpointer        user_data
);
static gboolean on_window_map_event(
    GtkWidget*   self,
    GdkEventAny* event,
    gpointer     user_data
);

//
// STATIC DATA
//
static const WinTCTaskbandToolbarId S_LAYOUT[] = {
    WINTC_TASKBAND_TOOLBAR_START,
    WINTC_TASKBAND_TOOLBAR_QUICK_ACCESS,
    WINTC_TASKBAND_TOOLBAR_PRE_BUTTONS,
    WINTC_TASKBAND_TOOLBAR_BUTTONS,
    WINTC_TASKBAND_TOOLBAR_POST_BUTTONS,
    WINTC_TASKBAND_TOOLBAR_NOTIFICATION_AREA
};

static void action_wm_arrange(
    GSimpleAction* action,
    GVariant*      parameter,
    gpointer       user_data
);
static void action_wm_showdesk(
    GSimpleAction* action,
    GVariant*      parameter,
    gpointer       user_data
);
static void action_taskmgr(
    GSimpleAction* action,
    GVariant*      parameter,
    gpointer       user_data
);
static void action_lock_toggle(
    GSimpleAction* action,
    GVariant*      parameter,
    gpointer       user_data
);
static void wintc_taskband_window_add_grip(
    WinTCTaskbandWindow* taskband
);
static void wintc_taskband_window_update_grips(
    WinTCTaskbandWindow* taskband
);
static gboolean on_grip_draw(
    GtkWidget* widget,
    cairo_t*   cr,
    gpointer   user_data
);
static gboolean load_locked_setting(void);
static void save_locked_setting(
    gboolean locked
);

#define WINTC_COMPONENT_TASKBAND "taskband"
#define TASKBAND_SETTINGS_FILE   "taskband.json"
#define GRIP_WIDTH               7

static gboolean S_LOCKED = TRUE;

static GActionEntry S_ACTIONS[] = {
    {
        .name           = "toolbar-toggle",
        .activate       = action_toolbar_toggle,
        .parameter_type = "s",
        .state          = NULL,
        .change_state   = NULL
    },
    {
        .name           = "wm-cascade",
        .activate       = action_wm_arrange,
        .parameter_type = NULL,
        .state          = NULL,
        .change_state   = NULL
    },
    {
        .name           = "wm-tilehorz",
        .activate       = action_wm_arrange,
        .parameter_type = NULL,
        .state          = NULL,
        .change_state   = NULL
    },
    {
        .name           = "wm-tilevert",
        .activate       = action_wm_arrange,
        .parameter_type = NULL,
        .state          = NULL,
        .change_state   = NULL
    },
    {
        .name           = "wm-showdesk",
        .activate       = action_wm_showdesk,
        .parameter_type = NULL,
        .state          = NULL,
        .change_state   = NULL
    },
    {
        .name           = "taskmgr",
        .activate       = action_taskmgr,
        .parameter_type = NULL,
        .state          = NULL,
        .change_state   = NULL
    },
    {
        .name           = "lock-toggle",
        .activate       = action_lock_toggle,
        .parameter_type = NULL,
        .state          = "true",
        .change_state   = NULL
    }
};

static gchar* S_PATH_TB_LAYOUT_INI = NULL;

//
// GTK OOP CLASS/INSTANCE DEFINITIONS
//
struct _WinTCTaskbandWindow
{
    WinTCDpaPanelWindow __parent__;

    // UI
    //
    GtkWidget* main_box;
    GtkWidget* box_pre;
    GtkWidget* box_post;
    GtkWidget* menu_ctx;

    GSList* toolbars;

    GHashTable* map_lib_to_toolbar_info;
    GtkWidget*  latest_toolbar;

    WinTCShextUIController* uictl_qaccess;
    WinTCShextUIController* uictl_notifarea;
    WinTCShextUIController* uictl_start;
    WinTCShextUIController* uictl_taskbuttons;

    GSList* grips; // Shown between toolbars when the taskband is unlocked
};

//
// GTK TYPE DEFINITION & CTORS
//
G_DEFINE_TYPE_WITH_CODE(
    WinTCTaskbandWindow,
    wintc_taskband_window,
    WINTC_TYPE_DPA_PANEL_WINDOW,
    G_IMPLEMENT_INTERFACE(
        WINTC_TYPE_ISHEXT_SHELL_WINDOW,
        wintc_taskband_window_ishext_shell_window_interface_init
    )
    G_IMPLEMENT_INTERFACE(
        WINTC_TYPE_ISHEXT_UI_HOST,
        wintc_taskband_window_ishext_ui_host_interface_init
    )
)

static void wintc_taskband_window_class_init(
    WinTCTaskbandWindowClass* klass
)
{
    GObjectClass* object_class = G_OBJECT_CLASS(klass);

    object_class->dispose = wintc_taskband_window_dispose;

    S_PATH_TB_LAYOUT_INI =
        wintc_profile_get_path("taskband", "tb-layout.ini");
}

static void wintc_taskband_window_init(
    WinTCTaskbandWindow* self
)
{
    GError* error = NULL;

    self->map_lib_to_toolbar_info =
        g_hash_table_new_full(
            g_str_hash,
            g_str_equal,
            NULL,
            (GDestroyNotify) wintc_shext_toolbar_info_free
        );

    // Init toolbars
    //
    GList* list_toolbars =
        wintc_shext_ext_get_toolbar_apis(
            WINTC_SHEXT_SHWND_KIND_CHROME
        );

    for (GList* iter = list_toolbars; iter; iter = iter->next)
    {
        WinTCShextToolbarInfo* toolbar_info =
            (WinTCShextToolbarInfo*) iter->data;

        if (!toolbar_info->fn_shext(self, &error))
        {
            wintc_log_error_and_clear(&error);
            continue;
        }

        if (!(self->latest_toolbar))
        {
            g_warning(
                "taskband: %s was loaded but didn't create a toolbar",
                toolbar_info->soname
            );

            continue;
        }

        toolbar_info->toolbar = g_steal_pointer(&(self->latest_toolbar));

        g_hash_table_insert(
            self->map_lib_to_toolbar_info,
            toolbar_info->soname,
            g_steal_pointer(&(iter->data)) // toolbar_info
        );
    }

    g_clear_list(
        &list_toolbars,
        (GDestroyNotify) wintc_shext_toolbar_info_free
    );

    //
    // WINDOW SETUP
    //
    wintc_widget_add_style_class(
        GTK_WIDGET(self),
        "wintc-taskband"
    );

    // #654 - The taskband uses the TOOLBAR hint now so that the Address bar
    //        toolbar can receive focus, I set the keep above flag to thus make
    //        sure windows cannot overlap however this causes a problem with
    //        full screen windows that SHOULD overlap the taskband
    //
    //        Disabling keep above until a solution can be found
    //
//    gtk_window_set_keep_above(GTK_WINDOW(self), TRUE);

    // FIXME: This is obviously hard coded rubbish!
    //
    gtk_widget_set_size_request(GTK_WIDGET(self), -1, TASKBAND_HEIGHT);

    // Create main container box
    //
    self->main_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    gtk_container_add(
        GTK_CONTAINER(self),
        self->main_box
    );

    g_signal_connect(
        self,
        "button-release-event",
        G_CALLBACK(on_window_button_release_event),
        NULL
    );

    // Add actions to window
    //
    g_action_map_add_action_entries(
        G_ACTION_MAP(self),
        S_ACTIONS,
        G_N_ELEMENTS(S_ACTIONS),
        self
    );

    // Restore Lock the Taskbar
    //
    S_LOCKED = load_locked_setting();

    g_action_change_state(
        g_action_map_lookup_action(G_ACTION_MAP(self), "lock-toggle"),
        g_variant_new_boolean(S_LOCKED)
    );

    // Connect to map-event signal to spawn toolbars once the window opens
    //
    g_signal_connect(
        self,
        "map-event",
        G_CALLBACK(on_window_map_event),
        NULL
    );
}

static void wintc_taskband_window_ishext_shell_window_interface_init(
    WinTCIShextShellWindowInterface* iface
)
{
    iface->get_location    = wintc_taskband_window_get_location;
    iface->get_mode        = wintc_taskband_window_get_mode;
    iface->navigate        = wintc_taskband_window_navigate;
    iface->navigate_simple = wintc_taskband_window_navigate_simple;
}

static void wintc_taskband_window_ishext_ui_host_interface_init(
    WinTCIShextUIHostInterface* iface
)
{
    iface->get_ext_widget = wintc_taskband_window_get_ext_widget;
}

//
// CLASS VIRTUAL METHODS
//
static void wintc_taskband_window_dispose(
    GObject* object
)
{
    WinTCTaskbandWindow* taskband = WINTC_TASKBAND_WINDOW(object);

    if (taskband->map_lib_to_toolbar_info)
    {
        wintc_taskband_window_save_toolbar_layout(taskband);

        g_hash_table_destroy(
            g_steal_pointer(&(taskband->map_lib_to_toolbar_info))
        );
    }

    g_clear_slist(&(taskband->toolbars), NULL);

    g_clear_pointer(&(taskband->grips), g_slist_free); // Widgets owned by box
    g_clear_object(&(taskband->uictl_qaccess));
    g_clear_object(&(taskband->uictl_notifarea));
    g_clear_object(&(taskband->uictl_start));
    g_clear_object(&(taskband->uictl_taskbuttons));

    (G_OBJECT_CLASS(wintc_taskband_window_parent_class))->dispose(object);
}

//
// INTERFACE METHODS (WinTCIShextShellWindow)
//
static void wintc_taskband_window_get_location(
    WINTC_UNUSED(WinTCIShextShellWindow* shwnd),
    WINTC_UNUSED(WinTCShextPathInfo* path_info)
) {}

static WinTCShextBrowserMode wintc_taskband_window_get_mode(
    WINTC_UNUSED(WinTCIShextShellWindow* shwnd)
)
{
    return WINTC_SHEXT_BROWSER_MODE_INVALID;
}

static gboolean wintc_taskband_window_navigate(
    WinTCIShextShellWindow*   shwnd,
    const WinTCShextPathInfo* path_info,
    GError**                  error
)
{
    gchar*   path = wintc_shext_path_info_get_as_single_path(path_info);
    gboolean ret  = wintc_taskband_window_navigate_simple(shwnd, path, error);

    g_free(path);

    return ret;
}

static gboolean wintc_taskband_window_navigate_simple(
    WINTC_UNUSED(WinTCIShextShellWindow* shwnd),
    const gchar* path,
    GError**     error
)
{
    gchar*   cmd = g_strdup_printf("explorer %s", path);
    gboolean ret = wintc_launch_command(cmd, error);

    g_free(cmd);

    return ret;
}

//
// INTERFACE METHODS (WinTCIShextUIHost)
//
static GtkWidget* wintc_taskband_window_get_ext_widget(
    WinTCIShextUIHost* host,
    guint              ext_id,
    GType              expected_type,
    gpointer           ctx
)
{
    WinTCTaskbandWindow* taskband = WINTC_TASKBAND_WINDOW(host);

    switch (ext_id)
    {
        // Shell toolbars - ctx coming in is the toolbar created by the shell
        // extension, we just host it
        //
        case WINTC_SHEXT_SHWND_HOSTEXT_TOOLBAR:
            if (
                expected_type != GTK_TYPE_TOOLBAR ||
                !GTK_IS_TOOLBAR(ctx)
            )
            {
                g_critical(
                    "%s",
                    "taskband: toolbar requested, but toolbar not expected"
                );
                return NULL;
            }

            if (taskband->latest_toolbar)
            {
                g_critical(
                    "%s",
                    "taskband: attempted to create more than one toolbar"
                );
                return NULL;
            }

            taskband->latest_toolbar = GTK_WIDGET(ctx);
            g_object_ref(taskband->latest_toolbar);

            return ctx;

        // Internal toolbars
        //
        case WINTC_TASKBAND_HOSTEXT_TOOLBAR:
            // No special type expected, we host any kind of widget as a 'toolbar'
            //
            if (expected_type != GTK_TYPE_WIDGET || !GTK_IS_WIDGET(ctx))
            {
                g_critical("%s", "taskband: invalid ext widget type");
                return NULL;
            }

            // Go ahead and import the widget
            //
            // FIXME: We expand based on hexpand... this isn't SUPER intuitive when
            //        vertical taskbar support is implemented, but it'll do
            //
            GtkWidget* toolbar = GTK_WIDGET(ctx);
            gboolean   expand  = gtk_widget_get_hexpand(toolbar);

            taskband->toolbars =
                g_slist_append(
                    taskband->toolbars,
                    toolbar
                );

            gtk_box_pack_start(
                GTK_BOX(taskband->main_box),
                toolbar,
                expand,
                expand,
                0
            );

            gtk_widget_show_all(toolbar);

            return ctx;

        default:
            g_critical("taskband: invalid extension requested: %d", ext_id);
            return NULL;
    }
}

//
// PUBLIC FUNCTIONS
//
GtkWidget* wintc_taskband_window_new(
    WinTCTaskbandApplication* app
)
{
    return GTK_WIDGET(
        g_object_new(
            WINTC_TYPE_TASKBAND_WINDOW,
            "application", GTK_APPLICATION(app),
            "type",        GTK_WINDOW_TOPLEVEL,
            "decorated",   FALSE,
            "resizable",   FALSE,
            "type-hint",   GDK_WINDOW_TYPE_HINT_TOOLBAR,
            NULL
        )
    );
}

void wintc_taskband_window_toggle_start_menu(
    WinTCTaskbandWindow* taskband
)
{
    wintc_toolbar_start_toggle_menu(
        WINTC_TOOLBAR_START(taskband->uictl_start)
    );
}

void wintc_taskband_window_toggle_search(
    WinTCTaskbandWindow* taskband
)
{
    // The Search toolbar extension registers this action on the window when
    // it is loaded - it works even if the toolbar itself is turned off
    //
    if (
        !g_action_group_has_action(
            G_ACTION_GROUP(taskband),
            "toggle-search"
        )
    )
    {
        g_message("%s", "taskband: search requested, but the Search toolbar is not installed");
        return;
    }

    g_action_group_activate_action(
        G_ACTION_GROUP(taskband),
        "toggle-search",
        NULL
    );
}

//
// PRIVATE FUNCTIONS
//
static GtkWidget* wintc_taskband_window_get_context_menu(
    WinTCTaskbandWindow* taskband
)
{
    if (taskband->menu_ctx)
    {
        return taskband->menu_ctx;
    }

    // Create the context menu now
    //
    GtkBuilder* builder;
    GtkWidget*  menu;
    GMenuModel* menu_model;
    GMenu*      section_toolbars;

    builder =
        gtk_builder_new_from_resource(
            "/uk/oddmatics/wintc/taskband/taskband-ctx-menu.ui"
        );

    wintc_builder_get_objects(
        builder,
        "context-menu",     &menu,
        "menu-model",       &menu_model,
        "section-toolbars", &section_toolbars,
        NULL
    );

    gtk_menu_attach_to_widget(
        GTK_MENU(menu),
        GTK_WIDGET(taskband),
        NULL
    );

    gtk_menu_shell_bind_model(
        GTK_MENU_SHELL(menu),
        menu_model,
        NULL,
        TRUE
    );

    // Add the toolbars to the menu
    //
    GHashTableIter         iter;
    WinTCShextToolbarInfo* toolbar_info;

    g_hash_table_iter_init(
        &iter,
        taskband->map_lib_to_toolbar_info
    );

    while (g_hash_table_iter_next(&iter, NULL, (gpointer) &toolbar_info))
    {
        GMenuItem* menu_item = g_menu_item_new(NULL, NULL);

        g_menu_item_set_label(menu_item, toolbar_info->name);

        g_menu_item_set_action_and_target(
            menu_item,
            "win.toolbar-toggle",
            "s",
            toolbar_info->soname
        );

        g_menu_append_item(
            section_toolbars,
            menu_item
        );

        g_object_unref(menu_item);
    }

    taskband->menu_ctx = g_object_ref(menu);

    g_object_unref(builder);

    return taskband->menu_ctx;
}

static void wintc_taskband_window_restore_toolbar_layout(
    WinTCTaskbandWindow* taskband
)
{
    GError*   error = NULL;
    GKeyFile* ini   = g_key_file_new();

    if (
        !g_key_file_load_from_file(
            ini,
            S_PATH_TB_LAYOUT_INI,
            G_KEY_FILE_NONE,
            &error
        )
    )
    {
        wintc_log_error_and_clear(&error);
        goto cleanup;
    }

    for (gsize i = 0; i <= POST_TOOLBARS; i++)
    {
        gchar* csv =
            g_key_file_get_string(
                ini,
                TB_LAYOUT_GROUP_NAME,
                i == PRE_TOOLBARS ?
                    TB_LAYOUT_KEY_PRE : TB_LAYOUT_KEY_POST,
                &error
            );

        if (!csv)
        {
            wintc_log_error_and_clear(&error);
            continue;
        }

        // Parse out the CSV and handle it
        //
        gchar** csv_iter = g_strsplit(csv, ",", -1);

        for (gchar** tb_soname = csv_iter; *tb_soname; tb_soname++)
        {
            wintc_taskband_window_toggle_toolbar(
                taskband,
                *tb_soname,
                i
            );
        }

        g_strfreev(csv_iter);
        g_free(csv);
    }

cleanup:
    g_key_file_unref(ini);
}

static void wintc_taskband_window_save_toolbar_layout(
    WinTCTaskbandWindow* taskband
)
{
    GList* list_toolbars[2] = { 0 };

    // First step is to figure out what toolbars are active and where
    //
    GHashTableIter         iter;
    WinTCShextToolbarInfo* toolbar_info;

    g_hash_table_iter_init(&iter, taskband->map_lib_to_toolbar_info);

    while (g_hash_table_iter_next(&iter, NULL, (gpointer) &toolbar_info))
    {
        GList**    list;
        GtkWidget* parent = gtk_widget_get_parent(toolbar_info->toolbar);

        if (!parent)
        {
            continue;
        }

        if (parent == taskband->box_pre)
        {
            list = &(list_toolbars[PRE_TOOLBARS]);
        }
        else
        {
            list = &(list_toolbars[POST_TOOLBARS]);
        }

        *list = g_list_append(*list, toolbar_info);
    }

    // Create the CSVs
    //
    gchar* csvs[2]     = { 0 };
    gsize  len_csvs[2] = { 0 };

    for (gsize i = 0; i < G_N_ELEMENTS(list_toolbars); i++)
    {
        // First pass - measure how much space we need
        //
        for (GList* li = list_toolbars[i]; li; li = li->next)
        {
            toolbar_info =
                (WinTCShextToolbarInfo*) li->data;

            len_csvs[i] += strlen(toolbar_info->soname);
        }

        len_csvs[i] +=
            MIN(0, g_list_length(list_toolbars[i]) - 1);

        // Second pass - create the string
        //
        gint idx = 0;

        csvs[i] = g_malloc(len_csvs[i] + 1);

        for (GList* li = list_toolbars[i]; li; li = li->next)
        {
            gsize len;

            toolbar_info =
                (WinTCShextToolbarInfo*) li->data;

            len = strlen(toolbar_info->soname);

            memcpy(
                &(csvs[i][idx]),
                toolbar_info->soname,
                len
            );
            idx += len;

            csvs[i][idx++] = ',';
        }

        csvs[i][len_csvs[i]] = '\0';
    }

    // Store the configuration
    //
    GError*   error = NULL;
    GKeyFile* ini   = g_key_file_new();

    g_key_file_set_string(
        ini,
        TB_LAYOUT_GROUP_NAME,
        TB_LAYOUT_KEY_PRE,
        csvs[PRE_TOOLBARS]
    );
    g_key_file_set_string(
        ini,
        TB_LAYOUT_GROUP_NAME,
        TB_LAYOUT_KEY_POST,
        csvs[POST_TOOLBARS]
    );

    if (
        !wintc_profile_ensure_exists(
            "taskband",
            &error
        ) ||
        !g_key_file_save_to_file(
            ini,
            S_PATH_TB_LAYOUT_INI,
            &error
        )
    )
    {
        wintc_log_error_and_clear(&error);
    }

    g_free(csvs[PRE_TOOLBARS]);
    g_free(csvs[POST_TOOLBARS]);
    g_list_free(list_toolbars[PRE_TOOLBARS]);
    g_list_free(list_toolbars[POST_TOOLBARS]);
    g_key_file_unref(ini);
}

static void wintc_taskband_window_toggle_toolbar(
    WinTCTaskbandWindow* taskband,
    const gchar*         tb_soname,
    gint                 prefer_region
)
{
    WinTCShextToolbarInfo* toolbar_info;

    toolbar_info =
        g_hash_table_lookup(taskband->map_lib_to_toolbar_info, tb_soname);

    if (!toolbar_info)
    {
        g_critical("taskband: unknown toolbar requested: %s", tb_soname);
        return;
    }

    if (gtk_widget_get_mapped(toolbar_info->toolbar))
    {
        gtk_container_remove(
            GTK_CONTAINER(gtk_widget_get_parent(toolbar_info->toolbar)),
            toolbar_info->toolbar
        );
    }
    else
    {
        GtkWidget* box_target =
            prefer_region == PRE_TOOLBARS ?
                taskband->box_pre : taskband->box_post;

        gtk_container_add(
            GTK_CONTAINER(box_target),
            toolbar_info->toolbar
        );

        gtk_widget_show_all(toolbar_info->toolbar);
    }
}

//
// CALLBACKS
//
static void action_toolbar_toggle(
    WINTC_UNUSED(GSimpleAction* self),
    GVariant* parameter,
    gpointer  user_data
)
{
    WinTCTaskbandWindow* taskband = WINTC_TASKBAND_WINDOW(user_data);

    // Just toggle the toolbar
    //
    const gchar* soname = g_variant_get_string(parameter, NULL);

    wintc_taskband_window_toggle_toolbar(
        taskband,
        soname,
        POST_TOOLBARS
    );
}

static gboolean on_window_button_release_event(
    GtkWidget*      self,
    GdkEventButton* event,
    WINTC_UNUSED(gpointer user_data)
)
{
    WinTCTaskbandWindow* taskband = WINTC_TASKBAND_WINDOW(self);

    if (event->button != GDK_BUTTON_SECONDARY)
    {
        return FALSE;
    }

    gtk_menu_popup_at_pointer(
        GTK_MENU(wintc_taskband_window_get_context_menu(taskband)),
        (GdkEvent*) event
    );

    return TRUE;
}

static gboolean on_window_map_event(
    GtkWidget* self,
    WINTC_UNUSED(GdkEventAny* event),
    WINTC_UNUSED(gpointer     user_data)
)
{
    WinTCTaskbandWindow* taskband = WINTC_TASKBAND_WINDOW(self);

    // If we already spawned the toolbars, don't do it again
    //
    if (taskband->toolbars)
    {
        return TRUE;
    }

    // Spawn toolbars
    //
    for (guint i = 0; i < G_N_ELEMENTS(S_LAYOUT); i++)
    {
        switch (S_LAYOUT[i])
        {
            case WINTC_TASKBAND_TOOLBAR_START:
                taskband->uictl_start =
                    wintc_shext_ui_controller_new_from_type(
                        WINTC_TYPE_TOOLBAR_START,
                        WINTC_ISHEXT_UI_HOST(taskband)
                    );

                break;

            case WINTC_TASKBAND_TOOLBAR_QUICK_ACCESS:
                wintc_taskband_window_add_grip(taskband);

                taskband->uictl_qaccess =
                    wintc_shext_ui_controller_new_from_type(
                        WINTC_TYPE_TOOLBAR_QUICK_ACCESS,
                        WINTC_ISHEXT_UI_HOST(taskband)
                    );

                break;

            case WINTC_TASKBAND_TOOLBAR_PRE_BUTTONS:
                taskband->box_pre =
                    gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

                wintc_widget_add_style_class(
                    taskband->box_pre,
                    "wintc-taskband-pre"
                );

                gtk_box_pack_start(
                    GTK_BOX(taskband->main_box),
                    taskband->box_pre,
                    FALSE,
                    FALSE,
                    0
                );
                gtk_widget_show_all(taskband->box_pre);

                break;

            case WINTC_TASKBAND_TOOLBAR_BUTTONS:
                wintc_taskband_window_add_grip(taskband);

                taskband->uictl_taskbuttons =
                    wintc_shext_ui_controller_new_from_type(
                        WINTC_TYPE_TOOLBAR_TASK_BUTTONS,
                        WINTC_ISHEXT_UI_HOST(taskband)
                    );

                break;

            case WINTC_TASKBAND_TOOLBAR_POST_BUTTONS:
                taskband->box_post =
                    gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

                wintc_widget_add_style_class(
                    taskband->box_post,
                    "wintc-taskband-post"
                );

                gtk_box_pack_start(
                    GTK_BOX(taskband->main_box),
                    taskband->box_post,
                    FALSE,
                    FALSE,
                    0
                );
                gtk_widget_show_all(taskband->box_post);

                break;

            case WINTC_TASKBAND_TOOLBAR_NOTIFICATION_AREA:
                taskband->uictl_notifarea =
                    wintc_shext_ui_controller_new_from_type(
                        WINTC_TYPE_TOOLBAR_NOTIF_AREA,
                        WINTC_ISHEXT_UI_HOST(taskband)
                    );

                break;
        }
    }

    wintc_taskband_window_restore_toolbar_layout(taskband);

    WINTC_LOG_DEBUG("taskband: toolbar init complete");

    return TRUE;
}

//
// WINDOW ARRANGEMENT (taskband context menu)
//
#define CASCADE_STEP 28

static GList* get_arrangeable_windows(void)
{
    if (!wintc_wndmgmt_screen_get_windows)
    {
        return NULL;
    }

    // Normal windows on this workspace that are showing - same as what XP
    // would tile/cascade
    //
    GList* ret = NULL;
    GList* all =
        wintc_wndmgmt_screen_get_windows(
            wintc_wndmgmt_screen_get_default()
        );

    for (GList* iter = all; iter; iter = iter->next)
    {
        WinTCWndMgmtWindow* wnd = iter->data;

        if (
            wintc_wndmgmt_window_is_minimized(wnd)    ||
            wintc_wndmgmt_window_is_skip_tasklist(wnd) ||
            (
                wintc_wndmgmt_window_is_normal &&
                !wintc_wndmgmt_window_is_normal(wnd)
            ) ||
            (
                wintc_wndmgmt_window_is_on_active_workspace &&
                !wintc_wndmgmt_window_is_on_active_workspace(wnd)
            )
        )
        {
            continue;
        }

        ret = g_list_prepend(ret, wnd);
    }

    return g_list_reverse(ret);
}

static void action_wm_arrange(
    GSimpleAction* action,
    WINTC_UNUSED(GVariant* parameter),
    gpointer user_data
)
{
    if (!wintc_wndmgmt_window_set_geometry)
    {
        g_message("%s", "taskband: can't arrange windows, not supported");
        return;
    }

    GtkWidget*   taskband = GTK_WIDGET(user_data);
    const gchar* name     = g_action_get_name(G_ACTION(action));
    GList*       windows  = get_arrangeable_windows();
    guint        n        = g_list_length(windows);

    if (!n)
    {
        return;
    }

    // Work in the work area of the monitor the taskband is on (excludes the
    // taskband itself)
    //
    GdkRectangle area;
    GdkMonitor*  monitor  =
        gdk_display_get_monitor_at_window(
            gtk_widget_get_display(taskband),
            gtk_widget_get_window(taskband)
        );

    gdk_monitor_get_workarea(monitor, &area);

    guint i = 0;

    if (g_strcmp0(name, "wm-cascade") == 0)
    {
        gint width  = area.width  * 2 / 3;
        gint height = area.height * 2 / 3;
        gint steps  =
            MAX(
                MIN(
                    (area.width  - width)  / CASCADE_STEP,
                    (area.height - height) / CASCADE_STEP
                ),
                1
            );

        // Stacking order is bottom to top, so the topmost window ends up at
        // the front of the cascade
        //
        for (GList* iter = windows; iter; iter = iter->next, i++)
        {
            gint offset = (i % steps) * CASCADE_STEP;

            wintc_wndmgmt_window_unmaximize(iter->data);
            wintc_wndmgmt_window_set_geometry(
                iter->data,
                area.x + offset,
                area.y + offset,
                width,
                height
            );
        }
    }
    else
    {
        // Horizontal: windows stacked top to bottom (wide), vertical: side by
        // side (tall) - in a grid once there are too many
        //
        gboolean horz  = g_strcmp0(name, "wm-tilehorz") == 0;
        guint    major = MAX((guint) floor(sqrt(n)), 1);
        guint    minor = (n + major - 1) / major;
        guint    cols  = horz ? major : minor;
        guint    rows  = horz ? minor : major;
        gint     cell_w = area.width  / cols;
        gint     cell_h = area.height / rows;

        for (GList* iter = windows; iter; iter = iter->next, i++)
        {
            guint col = horz ? i / rows : i % cols;
            guint row = horz ? i % rows : i / cols;

            wintc_wndmgmt_window_unmaximize(iter->data);
            wintc_wndmgmt_window_set_geometry(
                iter->data,
                area.x + (gint) col * cell_w,
                area.y + (gint) row * cell_h,
                cell_w,
                cell_h
            );
        }
    }

    g_list_free(windows);
}

static void action_wm_showdesk(
    WINTC_UNUSED(GSimpleAction* action),
    WINTC_UNUSED(GVariant* parameter),
    WINTC_UNUSED(gpointer user_data)
)
{
    if (!wintc_wndmgmt_screen_toggle_show_desktop)
    {
        g_message("%s", "taskband: can't show the desktop, not supported");
        return;
    }

    wintc_wndmgmt_screen_toggle_show_desktop(
        wintc_wndmgmt_screen_get_default()
    );
}

static void action_taskmgr(
    WINTC_UNUSED(GSimpleAction* action),
    WINTC_UNUSED(GVariant* parameter),
    gpointer user_data
)
{
    GError* error = NULL;

    if (!wintc_launch_command("taskmgr", &error))
    {
        wintc_display_error_and_clear(&error, GTK_WINDOW(user_data));
    }
}

//
// LOCK THE TASKBAR
//
gboolean wintc_taskband_is_locked(void)
{
    return S_LOCKED;
}

static void action_lock_toggle(
    GSimpleAction* action,
    WINTC_UNUSED(GVariant* parameter),
    gpointer user_data
)
{
    WinTCTaskbandWindow* taskband = WINTC_TASKBAND_WINDOW(user_data);

    GVariant* state  = g_action_get_state(G_ACTION(action));
    gboolean  locked = !g_variant_get_boolean(state);

    g_variant_unref(state);

    S_LOCKED = locked;

    g_simple_action_set_state(action, g_variant_new_boolean(locked));

    wintc_taskband_window_update_grips(taskband);
    save_locked_setting(locked);
}

static void wintc_taskband_window_add_grip(
    WinTCTaskbandWindow* taskband
)
{
    // XP shows a dotted grip at the start of each toolbar when the taskbar is
    // unlocked
    //
    GtkWidget* grip = gtk_drawing_area_new();

    gtk_widget_set_size_request(grip, GRIP_WIDTH, -1);
    gtk_widget_set_no_show_all(grip, TRUE);
    wintc_widget_add_style_class(grip, "wintc-taskband-grip");

    g_signal_connect(grip, "draw", G_CALLBACK(on_grip_draw), NULL);

    gtk_box_pack_start(GTK_BOX(taskband->main_box), grip, FALSE, FALSE, 0);

    taskband->grips = g_slist_append(taskband->grips, grip);

    gtk_widget_set_visible(grip, !S_LOCKED);
}

static void wintc_taskband_window_update_grips(
    WinTCTaskbandWindow* taskband
)
{
    for (GSList* iter = taskband->grips; iter; iter = iter->next)
    {
        gtk_widget_set_visible(GTK_WIDGET(iter->data), !S_LOCKED);
    }
}

static gboolean on_grip_draw(
    GtkWidget* widget,
    cairo_t*   cr,
    WINTC_UNUSED(gpointer user_data)
)
{
    // A column of embossed dots, light below/right of dark
    //
    gint height = gtk_widget_get_allocated_height(widget);

    for (gint y = 4; y + 2 < height - 3; y += 4)
    {
        cairo_set_source_rgba(cr, 1.0, 1.0, 1.0, 0.6);
        cairo_rectangle(cr, 3, y + 1, 2, 2);
        cairo_fill(cr);

        cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.35);
        cairo_rectangle(cr, 2, y, 2, 2);
        cairo_fill(cr);
    }

    return FALSE;
}

static gboolean load_locked_setting(void)
{
    // { "locked": true } - locked unless the file says otherwise, like XP
    //
    gboolean    locked = TRUE;
    gchar*      path   =
        wintc_profile_get_path(
            WINTC_COMPONENT_TASKBAND,
            TASKBAND_SETTINGS_FILE
        );
    JsonParser* parser = json_parser_new();

    if (
        g_file_test(path, G_FILE_TEST_EXISTS) &&
        json_parser_load_from_file(parser, path, NULL)
    )
    {
        JsonNode* root = json_parser_get_root(parser);

        if (root && JSON_NODE_HOLDS_OBJECT(root))
        {
            JsonObject* obj = json_node_get_object(root);

            if (json_object_has_member(obj, "locked"))
            {
                JsonNode* node = json_object_get_member(obj, "locked");

                if (
                    JSON_NODE_HOLDS_VALUE(node) &&
                    json_node_get_value_type(node) == G_TYPE_BOOLEAN
                )
                {
                    locked = json_node_get_boolean(node);
                }
            }
        }
    }

    g_object_unref(parser);
    g_free(path);

    return locked;
}

static void save_locked_setting(
    gboolean locked
)
{
    GError* error = NULL;

    if (!wintc_profile_ensure_exists(WINTC_COMPONENT_TASKBAND, &error))
    {
        wintc_log_error_and_clear(&error);
        return;
    }

    // Keep anything else that might be in the file
    //
    gchar*      path   =
        wintc_profile_get_path(
            WINTC_COMPONENT_TASKBAND,
            TASKBAND_SETTINGS_FILE
        );
    JsonParser* parser = json_parser_new();
    JsonNode*   root   = NULL;

    if (
        g_file_test(path, G_FILE_TEST_EXISTS) &&
        json_parser_load_from_file(parser, path, NULL) &&
        json_parser_get_root(parser) &&
        JSON_NODE_HOLDS_OBJECT(json_parser_get_root(parser))
    )
    {
        root = json_node_copy(json_parser_get_root(parser));
    }
    else
    {
        root = json_node_init_object(json_node_alloc(), json_object_new());
    }

    json_object_set_boolean_member(
        json_node_get_object(root),
        "locked",
        locked
    );

    JsonGenerator* generator = json_generator_new();

    json_generator_set_root(generator, root);
    json_generator_set_pretty(generator, TRUE);

    if (!json_generator_to_file(generator, path, &error))
    {
        wintc_log_error_and_clear(&error);
    }

    g_object_unref(generator);
    json_node_unref(root);
    g_object_unref(parser);
    g_free(path);
}
