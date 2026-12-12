#include <glib.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <json-glib/json-glib.h>
#include <string.h>
#include <wintc/comgtk.h>
#include <wintc/exec.h>
#include <wintc/shcommon.h>
#include <wintc/shellext.h>

#include "../intapi.h"
#include "toolbar.h"

#define WINTC_COMPONENT_QUICK_ACCESS "quick-launch"
#define WINTC_COMPONENT_TASKBAND     "taskband"

// The order of the buttons is kept outside of the Quick Launch folder, since
// every file in there becomes a button
//
#define QACCESS_ORDER_FILENAME "quick-launch.json"

#define QACCESS_DRAG_THRESHOLD 8

//
// FORWARD DECLARATIONS
//
static void wintc_toolbar_quick_access_constructed(
    GObject* object
);
static void wintc_toolbar_quick_access_dispose(
    GObject* object
);

static void wintc_toolbar_quick_access_create_button_for_file(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    const gchar*             path
);
static void wintc_toolbar_quick_access_destroy_button_for_file(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    const gchar*             path
);
static void wintc_toolbar_quick_access_scan_for_files(
    WinTCToolbarQuickAccess* toolbar_qaccess
);

static void wintc_toolbar_quick_access_load_order(
    WinTCToolbarQuickAccess* toolbar_qaccess
);
static void wintc_toolbar_quick_access_save_order(
    WinTCToolbarQuickAccess* toolbar_qaccess
);
static gint wintc_toolbar_quick_access_get_index_for_name(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    const gchar*             name
);
static void wintc_toolbar_quick_access_add_from_uri(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    const gchar*             uri,
    gint                     position
);
static gint wintc_toolbar_quick_access_get_drop_position(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    gint                     x
);
static const gchar* wintc_toolbar_quick_access_get_button_path(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    GtkWidget*               button
);

static void on_monitor_dir_changed(
    GFileMonitor*     self,
    GFile*            file,
    GFile*            other_file,
    GFileMonitorEvent event_type,
    gpointer          user_data
);
static void on_qaccess_button_clicked(
    GtkButton* self,
    gpointer   user_data
);
static gboolean on_qaccess_button_button_press_event(
    GtkWidget*      self,
    GdkEventButton* event,
    gpointer        user_data
);
static gboolean on_qaccess_button_motion_notify_event(
    GtkWidget*      self,
    GdkEventMotion* event,
    gpointer        user_data
);
static gboolean on_qaccess_button_button_release_event(
    GtkWidget*      self,
    GdkEventButton* event,
    gpointer        user_data
);
static void on_box_programs_drag_data_received(
    GtkWidget*        self,
    GdkDragContext*   context,
    gint              x,
    gint              y,
    GtkSelectionData* selection_data,
    guint             info,
    guint             time,
    gpointer          user_data
);
static void on_menu_item_open_activate(
    GtkMenuItem* self,
    gpointer     user_data
);
static void on_menu_item_remove_activate(
    GtkMenuItem* self,
    gpointer     user_data
);
static void on_menu_selection_done(
    GtkMenuShell* self,
    gpointer      user_data
);
static gboolean cb_idle_destroy_widget(
    gpointer user_data
);

//
// STATIC DATA
//
static gchar* S_DIR_QUICK_ACCESS = NULL;
static GQuark S_QUARK_PATH_HASH  = 0;

static GtkTargetEntry S_DROP_TARGETS[] = {
    { "text/uri-list", 0, 0 }
};

//
// GTK OOP CLASS/INSTANCE DEFINITIONS
//
struct _WinTCToolbarQuickAccess
{
    WinTCShextUIController __parent__;

    // UI stuff
    //
    GtkWidget* box_programs;

    // State stuff
    //
    GHashTable*   map_hash_to_path;
    GFileMonitor* monitor_dir;

    // Saved button order - file names (not paths) in the Quick Launch folder
    //
    GPtrArray* order;

    // Drag to reorder
    //
    GtkWidget* drag_button;
    gdouble    drag_start_x;
    gboolean   dragging;
};

//
// GTK TYPE DEFINITION & CTORS
//
G_DEFINE_TYPE(
    WinTCToolbarQuickAccess,
    wintc_toolbar_quick_access,
    WINTC_TYPE_SHEXT_UI_CONTROLLER
)

static void wintc_toolbar_quick_access_class_init(
    WinTCToolbarQuickAccessClass* klass
)
{
    GObjectClass* object_class = G_OBJECT_CLASS(klass);

    object_class->constructed = wintc_toolbar_quick_access_constructed;
    object_class->dispose     = wintc_toolbar_quick_access_dispose;

    // Sort out profile
    //
    S_DIR_QUICK_ACCESS =
        wintc_profile_get_path(WINTC_COMPONENT_QUICK_ACCESS, "");

    if (!wintc_profile_ensure_exists(WINTC_COMPONENT_QUICK_ACCESS, NULL))
    {
        g_warning(
            "taskband: qaccess: failed to create dir: %s",
            S_DIR_QUICK_ACCESS
        );
    }

    // Set up quark used for storing path hash on buttons for later lookup
    //
    S_QUARK_PATH_HASH = g_quark_from_static_string("qaccess-path");
}

static void wintc_toolbar_quick_access_init(
    WinTCToolbarQuickAccess* self
)
{
    GError* error = NULL;

    // Store a mapping of path hashes to paths, the buttons store the hash in
    // qdata and use it to look up the path to execute in their 'clicked'
    // handlers
    //
    self->map_hash_to_path =
        g_hash_table_new_full(
            g_direct_hash,
            g_direct_equal,
            NULL,
            (GDestroyNotify) g_free
        );

    self->order = g_ptr_array_new_with_free_func(g_free);

    // Initialise UI
    //
    self->box_programs =
        gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    // Keep a little space even when empty, so there is somewhere to drop the
    // first shortcut
    //
    gtk_widget_set_size_request(self->box_programs, 8, -1);

    // Programs and files dropped on the toolbar are added to it
    //
    gtk_drag_dest_set(
        self->box_programs,
        GTK_DEST_DEFAULT_ALL,
        S_DROP_TARGETS,
        G_N_ELEMENTS(S_DROP_TARGETS),
        GDK_ACTION_COPY | GDK_ACTION_LINK
    );

    g_signal_connect(
        self->box_programs,
        "drag-data-received",
        G_CALLBACK(on_box_programs_drag_data_received),
        self
    );

    // Pull the saved order, then existing directory content
    //
    wintc_toolbar_quick_access_load_order(self);
    wintc_toolbar_quick_access_scan_for_files(self);

    // Establish directory monitor
    //
    GFile* file_qaccess = g_file_new_for_path(S_DIR_QUICK_ACCESS);

    self->monitor_dir =
        g_file_monitor_directory(
            file_qaccess,
            G_FILE_MONITOR_WATCH_MOVES,
            NULL,
            &error
        );

    g_object_unref(file_qaccess);

    if (!(self->monitor_dir))
    {
        wintc_log_error_and_clear(&error);
        return;
    }

    g_signal_connect(
        self->monitor_dir,
        "changed",
        G_CALLBACK(on_monitor_dir_changed),
        self
    );
}

//
// CLASS VIRTUAL METHODS
//
static void wintc_toolbar_quick_access_constructed(
    GObject* object
)
{
    (G_OBJECT_CLASS(wintc_toolbar_quick_access_parent_class))
        ->constructed(object);

    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(object);

    wintc_ishext_ui_host_get_ext_widget(
        wintc_shext_ui_controller_get_ui_host(
            WINTC_SHEXT_UI_CONTROLLER(object)
        ),
        WINTC_TASKBAND_HOSTEXT_TOOLBAR,
        GTK_TYPE_WIDGET,
        toolbar_qaccess->box_programs
    );
}

static void wintc_toolbar_quick_access_dispose(
    GObject* object
)
{
    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(object);

    if (toolbar_qaccess->map_hash_to_path)
    {
        g_hash_table_destroy(
            g_steal_pointer(&(toolbar_qaccess->map_hash_to_path))
        );
    }

    if (toolbar_qaccess->order)
    {
        g_ptr_array_unref(g_steal_pointer(&(toolbar_qaccess->order)));
    }

    g_clear_object(&(toolbar_qaccess->monitor_dir));

    (G_OBJECT_CLASS(wintc_toolbar_quick_access_parent_class))
        ->dispose(object);
}

//
// PRIVATE FUNCTIONS
//
static void wintc_toolbar_quick_access_create_button_for_file(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    const gchar*             path
)
{
    guint hash = g_str_hash(path);

    // Insert hash->path mapping
    //
    if (
        g_hash_table_contains(
            toolbar_qaccess->map_hash_to_path,
            GUINT_TO_POINTER(hash)
        )
    )
    {
        return;
    }

    g_hash_table_insert(
        toolbar_qaccess->map_hash_to_path,
        GUINT_TO_POINTER(hash),
        g_strdup(path)
    );

    // Files we haven't seen before go on the end
    //
    gchar* name  = g_path_get_basename(path);
    gint   index =
        wintc_toolbar_quick_access_get_index_for_name(toolbar_qaccess, name);

    if (index < 0)
    {
        g_ptr_array_add(toolbar_qaccess->order, g_strdup(name));
        wintc_toolbar_quick_access_save_order(toolbar_qaccess);
    }

    // Set up icon
    //
    GIcon*     icon     = wintc_sh_fs_get_file_path_icon(path);
    GtkWidget* img_icon = gtk_image_new_from_gicon(icon, GTK_ICON_SIZE_MENU);

    gtk_image_set_pixel_size(GTK_IMAGE(img_icon), 16);

    g_object_unref(icon);

    // Set up button
    //
    GtkWidget* button  = gtk_button_new();
    gchar*     tooltip = wintc_sh_fs_get_file_path_title(path);

    wintc_widget_add_style_class(button, "flat");

    gtk_widget_set_tooltip_text(
        button,
        tooltip
    );

    g_object_set_qdata(
        G_OBJECT(button),
        S_QUARK_PATH_HASH,
        GUINT_TO_POINTER(hash)
    );

    gtk_container_add(
        GTK_CONTAINER(button),
        img_icon
    );

    gtk_widget_add_events(button, GDK_BUTTON_MOTION_MASK);

    g_signal_connect(
        button,
        "clicked",
        G_CALLBACK(on_qaccess_button_clicked),
        toolbar_qaccess
    );
    g_signal_connect(
        button,
        "button-press-event",
        G_CALLBACK(on_qaccess_button_button_press_event),
        toolbar_qaccess
    );
    g_signal_connect(
        button,
        "motion-notify-event",
        G_CALLBACK(on_qaccess_button_motion_notify_event),
        toolbar_qaccess
    );
    g_signal_connect(
        button,
        "button-release-event",
        G_CALLBACK(on_qaccess_button_button_release_event),
        toolbar_qaccess
    );

    g_free(tooltip);

    // Put it in its place according to the saved order - before the first
    // button that comes after it
    //
    index =
        wintc_toolbar_quick_access_get_index_for_name(toolbar_qaccess, name);

    GList* children =
        gtk_container_get_children(
            GTK_CONTAINER(toolbar_qaccess->box_programs)
        );
    gint   position = 0;

    for (GList* iter = children; iter; iter = iter->next)
    {
        const gchar* other_path =
            wintc_toolbar_quick_access_get_button_path(
                toolbar_qaccess,
                GTK_WIDGET(iter->data)
            );
        gchar*       other_name = g_path_get_basename(other_path);
        gint         other_idx  =
            wintc_toolbar_quick_access_get_index_for_name(
                toolbar_qaccess,
                other_name
            );

        g_free(other_name);

        if (other_idx > index)
        {
            break;
        }

        position++;
    }

    g_list_free(children);

    gtk_box_pack_start(
        GTK_BOX(toolbar_qaccess->box_programs),
        button,
        FALSE,
        FALSE,
        0
    );
    gtk_box_reorder_child(
        GTK_BOX(toolbar_qaccess->box_programs),
        button,
        position
    );

    gtk_widget_show_all(button);

    g_free(name);
}

static void wintc_toolbar_quick_access_destroy_button_for_file(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    const gchar*             path
)
{
    guint hash = g_str_hash(path);

    // Billy basic linear search through the buttons
    //
    GList* children =
        gtk_container_get_children(
            GTK_CONTAINER(toolbar_qaccess->box_programs)
        );

    for (GList* iter = children; iter; iter = iter->next)
    {
        guint cmp_hash =
            GPOINTER_TO_UINT(
                g_object_get_qdata(
                    G_OBJECT(iter->data),
                    S_QUARK_PATH_HASH
                )
            );

        if (cmp_hash == hash)
        {
            if (toolbar_qaccess->drag_button == iter->data)
            {
                toolbar_qaccess->drag_button = NULL;
                toolbar_qaccess->dragging    = FALSE;
            }

            gtk_widget_destroy(GTK_WIDGET(iter->data));

            g_hash_table_remove(
                toolbar_qaccess->map_hash_to_path,
                GUINT_TO_POINTER(hash)
            );

            break;
        }
    }

    g_list_free(children);

    // Forget its place in the order
    //
    gchar* name  = g_path_get_basename(path);
    gint   index =
        wintc_toolbar_quick_access_get_index_for_name(toolbar_qaccess, name);

    if (index >= 0)
    {
        g_ptr_array_remove_index(toolbar_qaccess->order, index);
        wintc_toolbar_quick_access_save_order(toolbar_qaccess);
    }

    g_free(name);
}

static void wintc_toolbar_quick_access_scan_for_files(
    WinTCToolbarQuickAccess* toolbar_qaccess
)
{
    GList* entries =
        wintc_sh_fs_get_names_as_list(
            S_DIR_QUICK_ACCESS,
            TRUE,
            G_FILE_TEST_EXISTS,
            FALSE,
            NULL
        );

    // Sort so new files (not in the saved order yet) are added in a stable,
    // alphabetical order
    //
    entries = g_list_sort(entries, (GCompareFunc) g_strcmp0);

    for (GList* iter = entries; iter; iter = iter->next)
    {
        wintc_toolbar_quick_access_create_button_for_file(
            toolbar_qaccess,
            (gchar*) iter->data
        );
    }

    g_list_free_full(entries, (GDestroyNotify) g_free);

    // Drop names from the order that no longer exist
    //
    gboolean changed = FALSE;

    for (guint i = toolbar_qaccess->order->len; i > 0; i--)
    {
        gchar* path =
            g_build_filename(
                S_DIR_QUICK_ACCESS,
                g_ptr_array_index(toolbar_qaccess->order, i - 1),
                NULL
            );

        if (!g_file_test(path, G_FILE_TEST_EXISTS))
        {
            g_ptr_array_remove_index(toolbar_qaccess->order, i - 1);
            changed = TRUE;
        }

        g_free(path);
    }

    if (changed)
    {
        wintc_toolbar_quick_access_save_order(toolbar_qaccess);
    }
}

static void wintc_toolbar_quick_access_load_order(
    WinTCToolbarQuickAccess* toolbar_qaccess
)
{
    GError*     error  = NULL;
    gchar*      path   =
        wintc_profile_get_path(
            WINTC_COMPONENT_TASKBAND,
            QACCESS_ORDER_FILENAME
        );
    JsonParser* parser = json_parser_new();

    g_ptr_array_set_size(toolbar_qaccess->order, 0);

    if (!g_file_test(path, G_FILE_TEST_EXISTS))
    {
        goto cleanup;
    }

    if (!json_parser_load_from_file(parser, path, &error))
    {
        wintc_log_error_and_clear(&error);
        goto cleanup;
    }

    // Expect { "order": [ "file name", ... ] }
    //
    JsonNode* root = json_parser_get_root(parser);

    if (!root || !JSON_NODE_HOLDS_OBJECT(root))
    {
        g_warning("taskband: qaccess: ignoring malformed %s", path);
        goto cleanup;
    }

    JsonObject* obj = json_node_get_object(root);

    if (!json_object_has_member(obj, "order"))
    {
        goto cleanup;
    }

    JsonNode* node_order = json_object_get_member(obj, "order");

    if (!JSON_NODE_HOLDS_ARRAY(node_order))
    {
        g_warning("taskband: qaccess: ignoring malformed %s", path);
        goto cleanup;
    }

    JsonArray* array = json_node_get_array(node_order);

    for (guint i = 0; i < json_array_get_length(array); i++)
    {
        JsonNode* element = json_array_get_element(array, i);

        if (
            JSON_NODE_HOLDS_VALUE(element) &&
            json_node_get_value_type(element) == G_TYPE_STRING
        )
        {
            const gchar* name = json_node_get_string(element);

            if (
                name && *name &&
                !strchr(name, G_DIR_SEPARATOR) &&
                wintc_toolbar_quick_access_get_index_for_name(
                    toolbar_qaccess,
                    name
                ) < 0
            )
            {
                g_ptr_array_add(toolbar_qaccess->order, g_strdup(name));
            }
        }
    }

cleanup:
    g_object_unref(parser);
    g_free(path);
}

static void wintc_toolbar_quick_access_save_order(
    WinTCToolbarQuickAccess* toolbar_qaccess
)
{
    GError* error = NULL;

    if (!wintc_profile_ensure_exists(WINTC_COMPONENT_TASKBAND, &error))
    {
        wintc_log_error_and_clear(&error);
        return;
    }

    JsonBuilder* builder = json_builder_new();

    json_builder_begin_object(builder);
    json_builder_set_member_name(builder, "order");
    json_builder_begin_array(builder);

    for (guint i = 0; i < toolbar_qaccess->order->len; i++)
    {
        json_builder_add_string_value(
            builder,
            g_ptr_array_index(toolbar_qaccess->order, i)
        );
    }

    json_builder_end_array(builder);
    json_builder_end_object(builder);

    JsonGenerator* generator = json_generator_new();
    JsonNode*      root      = json_builder_get_root(builder);
    gchar*         path      =
        wintc_profile_get_path(
            WINTC_COMPONENT_TASKBAND,
            QACCESS_ORDER_FILENAME
        );

    json_generator_set_root(generator, root);
    json_generator_set_pretty(generator, TRUE);

    if (!json_generator_to_file(generator, path, &error))
    {
        wintc_log_error_and_clear(&error);
    }

    g_free(path);
    json_node_unref(root);
    g_object_unref(generator);
    g_object_unref(builder);
}

static gint wintc_toolbar_quick_access_get_index_for_name(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    const gchar*             name
)
{
    for (guint i = 0; i < toolbar_qaccess->order->len; i++)
    {
        if (g_strcmp0(g_ptr_array_index(toolbar_qaccess->order, i), name) == 0)
        {
            return (gint) i;
        }
    }

    return -1;
}

static void wintc_toolbar_quick_access_add_from_uri(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    const gchar*             uri,
    gint                     position
)
{
    GError* error   = NULL;
    GFile*  src     = g_file_new_for_uri(uri);
    gchar*  name    = g_file_get_basename(src);
    gchar*  dest    = NULL;
    gchar*  src_path = g_file_get_path(src);

    if (!name || !src_path)
    {
        goto cleanup;
    }

    // Dropping something already in the Quick Launch folder (eg. one of our
    // own buttons dragged out and back) - nothing to add
    //
    gchar* parent = g_path_get_dirname(src_path);

    if (g_strcmp0(parent, S_DIR_QUICK_ACCESS) == 0)
    {
        g_free(parent);
        goto cleanup;
    }

    g_free(parent);

    // Pick a name that isn't taken
    //
    gboolean is_desktop = g_str_has_suffix(name, ".desktop");
    gchar*   base       =
        is_desktop ?
            g_strndup(name, strlen(name) - strlen(".desktop")) :
            g_strdup(name);

    for (gint i = 1; i < 100; i++)
    {
        gchar* try_name =
            i == 1 ?
                g_strdup(name) :
                g_strdup_printf(
                    is_desktop ? "%s (%d).desktop" : "%s (%d)",
                    base,
                    i
                );

        g_free(dest);
        dest = g_build_filename(S_DIR_QUICK_ACCESS, try_name, NULL);

        if (
            !g_file_test(dest, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_SYMLINK)
        )
        {
            // Claim its place in the order before the file appears, so the
            // button shows up where it was dropped
            //
            position = CLAMP(position, 0, (gint) toolbar_qaccess->order->len);

            g_ptr_array_insert(
                toolbar_qaccess->order,
                position,
                g_strdup(try_name)
            );
            wintc_toolbar_quick_access_save_order(toolbar_qaccess);

            g_free(try_name);
            break;
        }

        g_free(try_name);
    }

    g_free(base);

    // Launchers are copied (they're small and this keeps working even if the
    // original goes away), anything else gets a link to the original
    //
    GFile* file_dest = g_file_new_for_path(dest);

    if (is_desktop)
    {
        if (
            !g_file_copy(
                src,
                file_dest,
                G_FILE_COPY_NONE,
                NULL,
                NULL,
                NULL,
                &error
            )
        )
        {
            wintc_display_error_and_clear(&error, NULL);
        }
    }
    else
    {
        if (!g_file_make_symbolic_link(file_dest, src_path, NULL, &error))
        {
            wintc_display_error_and_clear(&error, NULL);
        }
    }

    g_object_unref(file_dest);

cleanup:
    g_free(src_path);
    g_free(dest);
    g_free(name);
    g_object_unref(src);
}

static gint wintc_toolbar_quick_access_get_drop_position(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    gint                     x
)
{
    // Position in the saved order, based on which button the pointer is over
    // (before its middle = before it)
    //
    GList* children =
        gtk_container_get_children(
            GTK_CONTAINER(toolbar_qaccess->box_programs)
        );
    gint   position = (gint) toolbar_qaccess->order->len;

    GtkAllocation box_alloc;

    gtk_widget_get_allocation(toolbar_qaccess->box_programs, &box_alloc);

    for (GList* iter = children; iter; iter = iter->next)
    {
        GtkAllocation alloc;

        gtk_widget_get_allocation(GTK_WIDGET(iter->data), &alloc);

        if (x < (alloc.x - box_alloc.x) + (alloc.width / 2))
        {
            const gchar* path =
                wintc_toolbar_quick_access_get_button_path(
                    toolbar_qaccess,
                    GTK_WIDGET(iter->data)
                );
            gchar*       name = g_path_get_basename(path);

            position =
                wintc_toolbar_quick_access_get_index_for_name(
                    toolbar_qaccess,
                    name
                );

            g_free(name);
            break;
        }
    }

    g_list_free(children);

    return position;
}

static const gchar* wintc_toolbar_quick_access_get_button_path(
    WinTCToolbarQuickAccess* toolbar_qaccess,
    GtkWidget*               button
)
{
    return g_hash_table_lookup(
        toolbar_qaccess->map_hash_to_path,
        g_object_get_qdata(
            G_OBJECT(button),
            S_QUARK_PATH_HASH
        )
    );
}

//
// CALLBACKS
//
static void on_monitor_dir_changed(
    WINTC_UNUSED(GFileMonitor* self),
    GFile*            file,
    GFile*            other_file,
    GFileMonitorEvent event_type,
    gpointer          user_data
)
{
    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(user_data);

    // Special case for the dir itself, since we need to handle deletion
    //
    if (g_strcmp0(g_file_peek_path(file), S_DIR_QUICK_ACCESS) == 0)
    {
        switch (event_type)
        {
            case G_FILE_MONITOR_EVENT_CREATED:
                wintc_toolbar_quick_access_scan_for_files(toolbar_qaccess);
                break;

            case G_FILE_MONITOR_EVENT_DELETED:
                wintc_container_clear(
                    GTK_CONTAINER(toolbar_qaccess->box_programs),
                    TRUE
                );
                g_hash_table_remove_all(toolbar_qaccess->map_hash_to_path);
                break;

            default: break;
        }

        return;
    }

    // Otherwise, safe to assume it's a file
    //
    switch (event_type)
    {
        case G_FILE_MONITOR_EVENT_CREATED:
        case G_FILE_MONITOR_EVENT_MOVED_IN:
            if (g_file_test(g_file_peek_path(file), G_FILE_TEST_EXISTS))
            {
                wintc_toolbar_quick_access_create_button_for_file(
                    toolbar_qaccess,
                    g_file_peek_path(file)
                );
            }
            break;

        case G_FILE_MONITOR_EVENT_DELETED:
        case G_FILE_MONITOR_EVENT_MOVED_OUT:
            wintc_toolbar_quick_access_destroy_button_for_file(
                toolbar_qaccess,
                g_file_peek_path(file)
            );
            break;

        case G_FILE_MONITOR_EVENT_RENAMED:
            wintc_toolbar_quick_access_destroy_button_for_file(
                toolbar_qaccess,
                g_file_peek_path(file)
            );

            if (other_file)
            {
                wintc_toolbar_quick_access_create_button_for_file(
                    toolbar_qaccess,
                    g_file_peek_path(other_file)
                );
            }
            break;

        default: break;
    }
}

static void on_qaccess_button_clicked(
    GtkButton* self,
    gpointer   user_data
)
{
    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(user_data);

    // Released after dragging the button to a new place - not a click
    //
    if (g_object_get_data(G_OBJECT(self), "qaccess-dragged"))
    {
        g_object_set_data(G_OBJECT(self), "qaccess-dragged", NULL);
        return;
    }

    const gchar* path =
        wintc_toolbar_quick_access_get_button_path(
            toolbar_qaccess,
            GTK_WIDGET(self)
        );

    if (!path)
    {
        return;
    }

    // Try launching now
    //
    GError* error = NULL;

    if (!wintc_launch_command(path, &error))
    {
        wintc_display_error_and_clear(&error, NULL);
    }
}

static gboolean on_qaccess_button_button_press_event(
    GtkWidget*      self,
    GdkEventButton* event,
    gpointer        user_data
)
{
    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(user_data);

    if (event->type != GDK_BUTTON_PRESS)
    {
        return GDK_EVENT_PROPAGATE;
    }

    // Left button - might be the start of a drag to reorder
    //
    if (event->button == GDK_BUTTON_PRIMARY)
    {
        toolbar_qaccess->drag_button  = self;
        toolbar_qaccess->drag_start_x = event->x_root;
        toolbar_qaccess->dragging     = FALSE;

        return GDK_EVENT_PROPAGATE;
    }

    // Right button - Open / Remove from Quick Launch
    //
    if (event->button == GDK_BUTTON_SECONDARY)
    {
        GtkWidget* menu        = gtk_menu_new();
        GtkWidget* item_open   = gtk_menu_item_new_with_label("Open");
        GtkWidget* item_remove =
            gtk_menu_item_new_with_label("Remove from Quick Launch");

        g_signal_connect(
            item_open,
            "activate",
            G_CALLBACK(on_menu_item_open_activate),
            self
        );
        g_signal_connect(
            item_remove,
            "activate",
            G_CALLBACK(on_menu_item_remove_activate),
            toolbar_qaccess
        );

        g_object_set_data(G_OBJECT(item_remove), "qaccess-button", self);

        gtk_menu_shell_append(GTK_MENU_SHELL(menu), item_open);
        gtk_menu_shell_append(
            GTK_MENU_SHELL(menu),
            gtk_separator_menu_item_new()
        );
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), item_remove);

        gtk_widget_show_all(menu);

        gtk_menu_attach_to_widget(GTK_MENU(menu), self, NULL);

        g_signal_connect(
            menu,
            "selection-done",
            G_CALLBACK(on_menu_selection_done),
            NULL
        );

        gtk_menu_popup_at_pointer(GTK_MENU(menu), (GdkEvent*) event);

        return GDK_EVENT_STOP;
    }

    return GDK_EVENT_PROPAGATE;
}

static gboolean on_qaccess_button_motion_notify_event(
    GtkWidget*      self,
    GdkEventMotion* event,
    gpointer        user_data
)
{
    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(user_data);

    if (
        toolbar_qaccess->drag_button != self ||
        !(event->state & GDK_BUTTON1_MASK)
    )
    {
        return GDK_EVENT_PROPAGATE;
    }

    // Locked taskbar - buttons stay where they are (adding and removing
    // shortcuts still works)
    //
    if (!(toolbar_qaccess->dragging) && wintc_taskband_is_locked())
    {
        return GDK_EVENT_PROPAGATE;
    }

    if (!(toolbar_qaccess->dragging))
    {
        if (
            ABS(event->x_root - toolbar_qaccess->drag_start_x) <
                QACCESS_DRAG_THRESHOLD
        )
        {
            return GDK_EVENT_PROPAGATE;
        }

        // Past the threshold - this is a reorder, not a click
        //
        toolbar_qaccess->dragging = TRUE;

        g_object_set_data(
            G_OBJECT(self),
            "qaccess-dragged",
            GINT_TO_POINTER(TRUE)
        );
    }

    // Move the button to the slot under the pointer
    //
    GtkAllocation self_alloc;

    gtk_widget_get_allocation(self, &self_alloc);

    gint   pointer_x = self_alloc.x + (gint) event->x;
    GList* children  =
        gtk_container_get_children(
            GTK_CONTAINER(toolbar_qaccess->box_programs)
        );
    gint   target    = -1;
    gint   i         = 0;

    for (GList* iter = children; iter; iter = iter->next, i++)
    {
        GtkAllocation alloc;

        gtk_widget_get_allocation(GTK_WIDGET(iter->data), &alloc);

        target = i;

        if (pointer_x < alloc.x + alloc.width)
        {
            break;
        }
    }

    gint current = g_list_index(children, self);

    g_list_free(children);

    if (target >= 0 && target != current)
    {
        gtk_box_reorder_child(
            GTK_BOX(toolbar_qaccess->box_programs),
            self,
            target
        );
    }

    return GDK_EVENT_STOP;
}

static gboolean on_qaccess_button_button_release_event(
    WINTC_UNUSED(GtkWidget* self),
    GdkEventButton* event,
    gpointer        user_data
)
{
    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(user_data);

    if (event->button != GDK_BUTTON_PRIMARY)
    {
        return GDK_EVENT_PROPAGATE;
    }

    gboolean was_dragging = toolbar_qaccess->dragging;

    toolbar_qaccess->drag_button = NULL;
    toolbar_qaccess->dragging    = FALSE;

    if (!was_dragging)
    {
        return GDK_EVENT_PROPAGATE;
    }

    // Save the new order of the buttons
    //
    GList* children =
        gtk_container_get_children(
            GTK_CONTAINER(toolbar_qaccess->box_programs)
        );

    g_ptr_array_set_size(toolbar_qaccess->order, 0);

    for (GList* iter = children; iter; iter = iter->next)
    {
        const gchar* path =
            wintc_toolbar_quick_access_get_button_path(
                toolbar_qaccess,
                GTK_WIDGET(iter->data)
            );

        if (path)
        {
            g_ptr_array_add(
                toolbar_qaccess->order,
                g_path_get_basename(path)
            );
        }
    }

    g_list_free(children);

    wintc_toolbar_quick_access_save_order(toolbar_qaccess);

    return GDK_EVENT_PROPAGATE;
}

static void on_box_programs_drag_data_received(
    WINTC_UNUSED(GtkWidget* self),
    WINTC_UNUSED(GdkDragContext* context),
    gint              x,
    WINTC_UNUSED(gint y),
    GtkSelectionData* selection_data,
    WINTC_UNUSED(guint info),
    WINTC_UNUSED(guint time),
    gpointer          user_data
)
{
    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(user_data);

    gchar** uris = gtk_selection_data_get_uris(selection_data);

    if (!uris)
    {
        return;
    }

    gint position =
        wintc_toolbar_quick_access_get_drop_position(toolbar_qaccess, x);

    for (gchar** uri = uris; *uri; uri++)
    {
        wintc_toolbar_quick_access_add_from_uri(
            toolbar_qaccess,
            *uri,
            position++
        );
    }

    g_strfreev(uris);
}

static void on_menu_item_open_activate(
    WINTC_UNUSED(GtkMenuItem* self),
    gpointer user_data
)
{
    gtk_button_clicked(GTK_BUTTON(user_data));
}

static void on_menu_item_remove_activate(
    GtkMenuItem* self,
    gpointer     user_data
)
{
    WinTCToolbarQuickAccess* toolbar_qaccess =
        WINTC_TOOLBAR_QUICK_ACCESS(user_data);

    GtkWidget*   button = g_object_get_data(G_OBJECT(self), "qaccess-button");
    const gchar* path   =
        wintc_toolbar_quick_access_get_button_path(toolbar_qaccess, button);

    if (!path)
    {
        return;
    }

    // Only the shortcut in the Quick Launch folder is removed (a copy or a
    // link), the directory monitor then removes the button
    //
    if (g_unlink(path) != 0)
    {
        g_warning("taskband: qaccess: failed to remove %s", path);
    }
}

static void on_menu_selection_done(
    GtkMenuShell* self,
    WINTC_UNUSED(gpointer user_data)
)
{
    // GTK finishes the selection before activating the chosen item, so only
    // get rid of the menu once that's done
    //
    g_idle_add(cb_idle_destroy_widget, self);
}

static gboolean cb_idle_destroy_widget(
    gpointer user_data
)
{
    gtk_widget_destroy(GTK_WIDGET(user_data));

    return G_SOURCE_REMOVE;
}
