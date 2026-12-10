#include <gdk/gdk.h>
#include <gdk/gdkkeysyms.h>
#include <gio/gdesktopappinfo.h>
#include <glib.h>
#include <gtk/gtk.h>
#include <wintc/comgtk.h>
#include <wintc/shelldpa.h>
#include <wintc/shellext.h>
#include <wintc/shlang.h>

#include "apps.h"
#include "srchbar.h"

//
// PRIVATE CONSTANTS
//
#define MAX_RESULTS_APPS     8
#define MAX_RESULTS_SETTINGS 6

#define ICON_SIZE_BEST_MATCH 32
#define ICON_SIZE_RESULT     24

// Same as the Start menu - stops the popup instantly re-opening when the
// toggle (button or Win+S) is what made it lose focus and close
//
#define TOGGLE_RATE_LIMIT_US 150000

#define KEY_ROW_APP_INFO "srchbar-app-info"
#define KEY_ROW_SECTION  "srchbar-section"

// FIXME: These strings should be translated (see the plan, step 6)
//
#define STR_SECTION_BEST     "Best match"
#define STR_SECTION_APPS     "Apps"
#define STR_SECTION_SETTINGS "Settings"
#define STR_KIND_APP         "App"
#define STR_KIND_SETTING     "Settings"

//
// FORWARD DECLARATIONS
//
static void wintc_toolbar_search_constructed(
    GObject* object
);
static void wintc_toolbar_search_dispose(
    GObject* object
);

static void wintc_toolbar_search_toggle_popup(
    WinTCToolbarSearch* ctl_srch
);
static void wintc_toolbar_search_update_results(
    WinTCToolbarSearch* ctl_srch
);
static void wintc_toolbar_search_add_result(
    WinTCToolbarSearch* ctl_srch,
    GDesktopAppInfo*    app_info,
    const gchar*        section,
    gboolean            is_best_match,
    gboolean            is_setting
);
static void wintc_toolbar_search_move_selection(
    WinTCToolbarSearch* ctl_srch,
    gint                delta
);
static void wintc_toolbar_search_launch_row(
    WinTCToolbarSearch* ctl_srch,
    GtkListBoxRow*      row
);

static void cb_list_box_header(
    GtkListBoxRow* row,
    GtkListBoxRow* before,
    gpointer       user_data
);
static void cb_weak_ref_widget(
    gpointer user_data,
    GObject* where_the_object_was
);

static void action_toggle_search(
    GSimpleAction* action,
    GVariant*      parameter,
    gpointer       user_data
);

static void on_button_search_clicked(
    GtkButton* self,
    gpointer   user_data
);
static void on_entry_search_activate(
    GtkEntry* self,
    gpointer  user_data
);
static void on_entry_search_changed(
    GtkEditable* self,
    gpointer     user_data
);
static gboolean on_entry_search_key_press_event(
    GtkWidget*   self,
    GdkEventKey* event,
    gpointer     user_data
);
static void on_list_results_row_activated(
    GtkListBox*    self,
    GtkListBoxRow* row,
    gpointer       user_data
);
static void on_popup_hide(
    GtkWidget* self,
    gpointer   user_data
);

//
// GTK OOP CLASS/INSTANCE DEFINITIONS
//
struct _WinTCToolbarSearch
{
    WinTCShextUIController __parent__;

    GtkWidget*     shwnd_widget; // Weak pointer, the host window
    GSimpleAction* action_toggle;

    gint64 time_popup_closed;

    // UI
    //
    GtkWidget* toolbar;
    GtkWidget* button_search;

    GtkWidget* popup;
    GtkWidget* entry_search;
    GtkWidget* label_no_results;
    GtkWidget* list_results;
    GtkWidget* scrolled_results;
    GtkWidget* stack_results;
};

//
// GTK TYPE DEFINITION & CTORS
//
G_DEFINE_TYPE(
    WinTCToolbarSearch,
    wintc_toolbar_search,
    WINTC_TYPE_SHEXT_UI_CONTROLLER
)

static void wintc_toolbar_search_class_init(
    WinTCToolbarSearchClass* klass
)
{
    GObjectClass* object_class = G_OBJECT_CLASS(klass);

    object_class->constructed = wintc_toolbar_search_constructed;
    object_class->dispose     = wintc_toolbar_search_dispose;

    // Add default styles
    //
    GtkCssProvider* css = gtk_css_provider_new();

    gtk_css_provider_load_from_resource(
        css,
        "/uk/oddmatics/wintc/toolbar/srchbar/appstyles.css"
    );

    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_FALLBACK
    );

    g_object_unref(css);
}

static void wintc_toolbar_search_init(
    WINTC_UNUSED(WinTCToolbarSearch* self)
) {}

//
// CLASS VIRTUAL METHODS
//
static void wintc_toolbar_search_constructed(
    GObject* object
)
{
    (G_OBJECT_CLASS(wintc_toolbar_search_parent_class))
        ->constructed(object);

    WinTCToolbarSearch* ctl_srch = WINTC_TOOLBAR_SEARCH(object);

    // Create the toolbar and popup contents from builder
    //
    GtkBuilder* builder =
        gtk_builder_new_from_resource(
            "/uk/oddmatics/wintc/toolbar/srchbar/srchbar.ui"
        );

    wintc_lc_builder_preprocess_widget_text(builder);

    GtkWidget* popup_box = NULL;

    wintc_builder_get_objects(
        builder,
        "toolbar",          &(ctl_srch->toolbar),
        "button-search",    &(ctl_srch->button_search),
        "popup-box",        &popup_box,
        "entry-search",     &(ctl_srch->entry_search),
        "label-no-results", &(ctl_srch->label_no_results),
        "list-results",     &(ctl_srch->list_results),
        "stack-results",    &(ctl_srch->stack_results),
        NULL
    );

    ctl_srch->scrolled_results =
        gtk_widget_get_ancestor(
            ctl_srch->list_results,
            GTK_TYPE_SCROLLED_WINDOW
        );

    gtk_list_box_set_header_func(
        GTK_LIST_BOX(ctl_srch->list_results),
        cb_list_box_header,
        NULL,
        NULL
    );

    // Transfer the results + search box into a popup
    //
    ctl_srch->popup =
        wintc_dpa_create_popup(
            ctl_srch->button_search,
            TRUE
        );

    wintc_widget_add_style_class(
        ctl_srch->popup,
        "wintc-srchbar-popup-wnd"
    );

    gtk_container_add(
        GTK_CONTAINER(ctl_srch->popup),
        popup_box
    );

    // Create toolbar in host shell window
    //
    WinTCIShextUIHost* ui_host =
        wintc_shext_ui_controller_get_ui_host(
            WINTC_SHEXT_UI_CONTROLLER(ctl_srch)
        );

    wintc_ishext_ui_host_get_ext_widget(
        ui_host,
        WINTC_SHEXT_SHWND_HOSTEXT_TOOLBAR,
        GTK_TYPE_TOOLBAR,
        ctl_srch->toolbar
    );

    g_object_unref(builder);

    // Register the toggle action on the host window, so that the taskband can
    // open search from the command line (Win+S) even if this toolbar is not
    // currently shown
    //
    ctl_srch->shwnd_widget = GTK_WIDGET(ui_host);

    g_object_add_weak_pointer(
        G_OBJECT(ctl_srch->shwnd_widget),
        (gpointer*) &(ctl_srch->shwnd_widget)
    );

    if (G_IS_ACTION_MAP(ui_host))
    {
        ctl_srch->action_toggle =
            g_simple_action_new(WINTC_SRCHBAR_ACTION_TOGGLE, NULL);

        g_signal_connect(
            ctl_srch->action_toggle,
            "activate",
            G_CALLBACK(action_toggle_search),
            ctl_srch
        );

        g_action_map_add_action(
            G_ACTION_MAP(ui_host),
            G_ACTION(ctl_srch->action_toggle)
        );
    }

    // Connect signals
    //
    g_signal_connect(
        ctl_srch->button_search,
        "clicked",
        G_CALLBACK(on_button_search_clicked),
        ctl_srch
    );
    g_signal_connect(
        ctl_srch->entry_search,
        "activate",
        G_CALLBACK(on_entry_search_activate),
        ctl_srch
    );
    g_signal_connect(
        ctl_srch->entry_search,
        "changed",
        G_CALLBACK(on_entry_search_changed),
        ctl_srch
    );
    g_signal_connect(
        ctl_srch->entry_search,
        "key-press-event",
        G_CALLBACK(on_entry_search_key_press_event),
        ctl_srch
    );
    g_signal_connect(
        ctl_srch->list_results,
        "row-activated",
        G_CALLBACK(on_list_results_row_activated),
        ctl_srch
    );
    g_signal_connect(
        ctl_srch->popup,
        "hide",
        G_CALLBACK(on_popup_hide),
        ctl_srch
    );

    // Listen for when the toolbar is destroyed, and destroy ourselves with it
    //
    g_object_weak_ref(
        G_OBJECT(ctl_srch->toolbar),
        (GWeakNotify) cb_weak_ref_widget,
        ctl_srch
    );
}

static void wintc_toolbar_search_dispose(
    GObject* object
)
{
    WinTCToolbarSearch* ctl_srch = WINTC_TOOLBAR_SEARCH(object);

    if (ctl_srch->action_toggle)
    {
        g_signal_handlers_disconnect_by_data(
            ctl_srch->action_toggle,
            ctl_srch
        );

        if (ctl_srch->shwnd_widget)
        {
            g_action_map_remove_action(
                G_ACTION_MAP(ctl_srch->shwnd_widget),
                WINTC_SRCHBAR_ACTION_TOGGLE
            );
        }

        g_clear_object(&(ctl_srch->action_toggle));
    }

    if (ctl_srch->shwnd_widget)
    {
        g_object_remove_weak_pointer(
            G_OBJECT(ctl_srch->shwnd_widget),
            (gpointer*) &(ctl_srch->shwnd_widget)
        );

        ctl_srch->shwnd_widget = NULL;
    }

    if (ctl_srch->popup)
    {
        g_signal_handlers_disconnect_by_data(ctl_srch->popup, ctl_srch);
        gtk_widget_destroy(g_steal_pointer(&(ctl_srch->popup)));
    }

    (G_OBJECT_CLASS(wintc_toolbar_search_parent_class))->dispose(object);
}

//
// PRIVATE FUNCTIONS
//
static void wintc_toolbar_search_toggle_popup(
    WinTCToolbarSearch* ctl_srch
)
{
    if (gtk_widget_get_visible(ctl_srch->popup))
    {
        gtk_widget_hide(ctl_srch->popup);
        return;
    }

    if (
        g_get_monotonic_time() - ctl_srch->time_popup_closed <
            TOGGLE_RATE_LIMIT_US
    )
    {
        return;
    }

    // Start from a clean slate each time, like Windows does
    //
    gtk_entry_set_text(GTK_ENTRY(ctl_srch->entry_search), "");
    wintc_toolbar_search_update_results(ctl_srch);

    // Anchor to the toolbar button if it's on the taskband, otherwise anchor
    // to the taskband itself (Win+S still works with the toolbar turned off)
    //
    GtkWidget* owner = ctl_srch->button_search;

    if (!gtk_widget_get_mapped(owner) && ctl_srch->shwnd_widget)
    {
        owner = ctl_srch->shwnd_widget;
    }

    if (!gtk_widget_get_mapped(owner))
    {
        g_warning("%s", "srchbar: nowhere to show the search popup");
        return;
    }

    wintc_dpa_show_popup(ctl_srch->popup, owner);

    gtk_widget_grab_focus(ctl_srch->entry_search);
}

static void wintc_toolbar_search_update_results(
    WinTCToolbarSearch* ctl_srch
)
{
    wintc_container_clear(GTK_CONTAINER(ctl_srch->list_results), TRUE);

    gchar* query =
        g_strstrip(
            g_strdup(
                gtk_entry_get_text(GTK_ENTRY(ctl_srch->entry_search))
            )
        );

    if (!(*query))
    {
        gtk_stack_set_visible_child_name(
            GTK_STACK(ctl_srch->stack_results),
            "hint"
        );

        g_free(query);
        return;
    }

    WinTCSrchAppResults results;

    wintc_srch_search_apps(
        query,
        MAX_RESULTS_APPS,
        MAX_RESULTS_SETTINGS,
        &results
    );

    if (!results.best_match)
    {
        gchar* msg =
            g_strdup_printf("No results for \"%s\"", query);

        gtk_label_set_text(GTK_LABEL(ctl_srch->label_no_results), msg);

        gtk_stack_set_visible_child_name(
            GTK_STACK(ctl_srch->stack_results),
            "none"
        );

        g_free(msg);
        g_free(query);
        return;
    }

    // Best match first, then the groups - like Windows 11
    //
    wintc_toolbar_search_add_result(
        ctl_srch,
        results.best_match,
        STR_SECTION_BEST,
        TRUE,
        results.best_is_setting
    );

    for (GList* iter = results.apps; iter; iter = iter->next)
    {
        wintc_toolbar_search_add_result(
            ctl_srch,
            iter->data,
            STR_SECTION_APPS,
            FALSE,
            FALSE
        );
    }

    for (GList* iter = results.settings; iter; iter = iter->next)
    {
        wintc_toolbar_search_add_result(
            ctl_srch,
            iter->data,
            STR_SECTION_SETTINGS,
            FALSE,
            TRUE
        );
    }

    wintc_srch_app_results_clear(&results);
    g_free(query);

    // Select the best match so Enter launches it, and scroll back to the top
    //
    gtk_list_box_select_row(
        GTK_LIST_BOX(ctl_srch->list_results),
        gtk_list_box_get_row_at_index(
            GTK_LIST_BOX(ctl_srch->list_results),
            0
        )
    );

    gtk_adjustment_set_value(
        gtk_scrolled_window_get_vadjustment(
            GTK_SCROLLED_WINDOW(ctl_srch->scrolled_results)
        ),
        0
    );

    gtk_stack_set_visible_child_name(
        GTK_STACK(ctl_srch->stack_results),
        "results"
    );
}

static void wintc_toolbar_search_add_result(
    WinTCToolbarSearch* ctl_srch,
    GDesktopAppInfo*    app_info,
    const gchar*        section,
    gboolean            is_best_match,
    gboolean            is_setting
)
{
    GtkWidget* row = gtk_list_box_row_new();
    GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);

    // Icon
    //
    GIcon*     icon  = g_app_info_get_icon(G_APP_INFO(app_info));
    GtkWidget* image;

    if (icon)
    {
        image = gtk_image_new_from_gicon(icon, GTK_ICON_SIZE_BUTTON);
    }
    else
    {
        image =
            gtk_image_new_from_icon_name(
                "application-x-executable",
                GTK_ICON_SIZE_BUTTON
            );
    }

    gtk_image_set_pixel_size(
        GTK_IMAGE(image),
        is_best_match ? ICON_SIZE_BEST_MATCH : ICON_SIZE_RESULT
    );

    gtk_box_pack_start(GTK_BOX(box), image, FALSE, FALSE, 0);

    // Name, plus what kind of result it is for the best match
    //
    GtkWidget* label_name =
        gtk_label_new(
            g_app_info_get_display_name(G_APP_INFO(app_info))
        );

    gtk_label_set_ellipsize(GTK_LABEL(label_name), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(label_name), 0.0f);

    if (is_best_match)
    {
        GtkWidget* box_text  = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
        GtkWidget* label_kind =
            gtk_label_new(is_setting ? STR_KIND_SETTING : STR_KIND_APP);

        gtk_label_set_xalign(GTK_LABEL(label_kind), 0.0f);

        wintc_widget_add_style_class(label_name, "wintc-srchbar-best-name");
        wintc_widget_add_style_class(label_kind, "wintc-srchbar-kind");

        gtk_widget_set_valign(box_text, GTK_ALIGN_CENTER);

        gtk_box_pack_start(GTK_BOX(box_text), label_name, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(box_text), label_kind, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(box),      box_text,   TRUE,  TRUE,  0);
    }
    else
    {
        gtk_box_pack_start(GTK_BOX(box), label_name, TRUE, TRUE, 0);
    }

    gtk_widget_set_tooltip_text(
        row,
        g_app_info_get_description(G_APP_INFO(app_info))
    );

    // Attach the data we need when the row is activated / grouped
    //
    g_object_set_data_full(
        G_OBJECT(row),
        KEY_ROW_APP_INFO,
        g_object_ref(app_info),
        g_object_unref
    );
    g_object_set_data(
        G_OBJECT(row),
        KEY_ROW_SECTION,
        (gpointer) section
    );

    gtk_container_add(GTK_CONTAINER(row), box);
    gtk_widget_show_all(row);

    gtk_container_add(GTK_CONTAINER(ctl_srch->list_results), row);
}

static void wintc_toolbar_search_move_selection(
    WinTCToolbarSearch* ctl_srch,
    gint                delta
)
{
    GtkListBox*    list_box = GTK_LIST_BOX(ctl_srch->list_results);
    GtkListBoxRow* selected = gtk_list_box_get_selected_row(list_box);

    gint idx = selected ? gtk_list_box_row_get_index(selected) : -1;

    GtkListBoxRow* target =
        gtk_list_box_get_row_at_index(list_box, MAX(0, idx + delta));

    if (!target)
    {
        return;
    }

    gtk_list_box_select_row(list_box, target);

    // Keep the selection in view without moving focus out of the search box
    //
    GtkAllocation alloc;

    gtk_widget_get_allocation(GTK_WIDGET(target), &alloc);

    gtk_adjustment_clamp_page(
        gtk_scrolled_window_get_vadjustment(
            GTK_SCROLLED_WINDOW(ctl_srch->scrolled_results)
        ),
        alloc.y,
        alloc.y + alloc.height
    );
}

static void wintc_toolbar_search_launch_row(
    WinTCToolbarSearch* ctl_srch,
    GtkListBoxRow*      row
)
{
    GDesktopAppInfo* app_info =
        g_object_get_data(G_OBJECT(row), KEY_ROW_APP_INFO);

    if (!app_info)
    {
        return;
    }

    g_object_ref(app_info);

    gtk_widget_hide(ctl_srch->popup);

    GError*              error = NULL;
    GdkAppLaunchContext* ctx   =
        gdk_display_get_app_launch_context(
            gtk_widget_get_display(ctl_srch->popup)
        );

    gdk_app_launch_context_set_timestamp(
        ctx,
        gtk_get_current_event_time()
    );

    if (
        !g_app_info_launch(
            G_APP_INFO(app_info),
            NULL,
            G_APP_LAUNCH_CONTEXT(ctx),
            &error
        )
    )
    {
        wintc_nice_error_and_clear(&error, NULL);
    }

    g_object_unref(ctx);
    g_object_unref(app_info);
}

//
// CALLBACKS
//
static void cb_list_box_header(
    GtkListBoxRow* row,
    GtkListBoxRow* before,
    WINTC_UNUSED(gpointer user_data)
)
{
    const gchar* section =
        g_object_get_data(G_OBJECT(row), KEY_ROW_SECTION);
    const gchar* section_before =
        before ? g_object_get_data(G_OBJECT(before), KEY_ROW_SECTION) : NULL;

    if (g_strcmp0(section, section_before) == 0)
    {
        if (gtk_list_box_row_get_header(row))
        {
            gtk_list_box_row_set_header(row, NULL);
        }

        return;
    }

    if (gtk_list_box_row_get_header(row))
    {
        return;
    }

    GtkWidget* label = gtk_label_new(section);

    gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
    wintc_widget_add_style_class(label, "wintc-srchbar-section");

    gtk_widget_show(label);
    gtk_list_box_row_set_header(row, label);
}

static void cb_weak_ref_widget(
    gpointer user_data,
    WINTC_UNUSED(GObject* where_the_object_was)
)
{
    g_object_unref(G_OBJECT(user_data));
}

static void action_toggle_search(
    WINTC_UNUSED(GSimpleAction* action),
    WINTC_UNUSED(GVariant* parameter),
    gpointer user_data
)
{
    wintc_toolbar_search_toggle_popup(WINTC_TOOLBAR_SEARCH(user_data));
}

static void on_button_search_clicked(
    WINTC_UNUSED(GtkButton* self),
    gpointer user_data
)
{
    wintc_toolbar_search_toggle_popup(WINTC_TOOLBAR_SEARCH(user_data));
}

static void on_entry_search_activate(
    WINTC_UNUSED(GtkEntry* self),
    gpointer user_data
)
{
    WinTCToolbarSearch* ctl_srch = WINTC_TOOLBAR_SEARCH(user_data);

    GtkListBoxRow* row =
        gtk_list_box_get_selected_row(GTK_LIST_BOX(ctl_srch->list_results));

    if (!row)
    {
        row =
            gtk_list_box_get_row_at_index(
                GTK_LIST_BOX(ctl_srch->list_results),
                0
            );
    }

    if (row)
    {
        wintc_toolbar_search_launch_row(ctl_srch, row);
    }
}

static void on_entry_search_changed(
    WINTC_UNUSED(GtkEditable* self),
    gpointer user_data
)
{
    wintc_toolbar_search_update_results(WINTC_TOOLBAR_SEARCH(user_data));
}

static gboolean on_entry_search_key_press_event(
    WINTC_UNUSED(GtkWidget* self),
    GdkEventKey* event,
    gpointer     user_data
)
{
    WinTCToolbarSearch* ctl_srch = WINTC_TOOLBAR_SEARCH(user_data);

    switch (event->keyval)
    {
        case GDK_KEY_Escape:
            gtk_widget_hide(ctl_srch->popup);
            return TRUE;

        case GDK_KEY_Down:
        case GDK_KEY_KP_Down:
            wintc_toolbar_search_move_selection(ctl_srch, 1);
            return TRUE;

        case GDK_KEY_Up:
        case GDK_KEY_KP_Up:
            wintc_toolbar_search_move_selection(ctl_srch, -1);
            return TRUE;

        default:
            return FALSE;
    }
}

static void on_list_results_row_activated(
    WINTC_UNUSED(GtkListBox* self),
    GtkListBoxRow* row,
    gpointer       user_data
)
{
    wintc_toolbar_search_launch_row(WINTC_TOOLBAR_SEARCH(user_data), row);
}

static void on_popup_hide(
    WINTC_UNUSED(GtkWidget* self),
    gpointer user_data
)
{
    WINTC_TOOLBAR_SEARCH(user_data)->time_popup_closed =
        g_get_monotonic_time();
}
