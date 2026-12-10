#include <errno.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>
#include <glib.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <wintc/comgtk.h>

#include "userpicdlg.h"

#define USERPIC_THUMB_SIZE   48
#define USERPIC_PREVIEW_SIZE 96
#define USERPIC_SAVE_SIZE    96

#define RESPONSE_BROWSE 1

//
// PRIVATE STRUCTS
//
typedef struct _UserpicDialogData
{
    WinTCUserpicChangedFunc callback;
    gpointer                user_data;

    GtkWidget* flowbox;
    GtkWidget* image_preview;
    GtkWidget* button_ok;

    gchar* selected_path;
} UserpicDialogData;

//
// FORWARD DECLARATIONS
//
static gboolean apply_userpic(
    const gchar* path,
    GError**     error
);
static void browse_for_picture(
    GtkWidget*         dialog,
    UserpicDialogData* data
);
static void notify_accounts_service(
    const gchar* face_path
);
static void populate_flowbox(
    UserpicDialogData* data
);
static void set_selected_path(
    UserpicDialogData* data,
    const gchar*       path
);

static void on_accounts_find_user_finished(
    GObject*      source,
    GAsyncResult* res,
    gpointer      user_data
);
static void on_accounts_set_icon_finished(
    GObject*      source,
    GAsyncResult* res,
    gpointer      user_data
);
static void on_dialog_destroy(
    GtkWidget* widget,
    gpointer   user_data
);
static void on_dialog_response(
    GtkDialog* dialog,
    gint       response_id,
    gpointer   user_data
);
static void on_flowbox_child_activated(
    GtkFlowBox*      flowbox,
    GtkFlowBoxChild* child,
    gpointer         user_data
);
static void on_flowbox_selected_children_changed(
    GtkFlowBox* flowbox,
    gpointer    user_data
);

//
// STATIC DATA
//
static GtkWidget* s_dialog = NULL;

//
// INTERNAL FUNCTIONS
//
void show_userpic_dialog(
    WinTCUserpicChangedFunc callback,
    gpointer                user_data
)
{
    if (s_dialog)
    {
        gtk_window_present(GTK_WINDOW(s_dialog));
        return;
    }

    UserpicDialogData* data = g_new0(UserpicDialogData, 1);

    data->callback  = callback;
    data->user_data = user_data;

    // Create the dialog
    //
    s_dialog =
        gtk_dialog_new_with_buttons(
            _("User Accounts"),
            NULL,
            0,
            _("_Browse for more pictures..."), RESPONSE_BROWSE,
            _("_Cancel"),                      GTK_RESPONSE_CANCEL,
            _("C_hange Picture"),              GTK_RESPONSE_OK,
            NULL
        );

    data->button_ok =
        gtk_dialog_get_widget_for_response(
            GTK_DIALOG(s_dialog),
            GTK_RESPONSE_OK
        );

    gtk_widget_set_sensitive(data->button_ok, FALSE);
    gtk_dialog_set_default_response(GTK_DIALOG(s_dialog), GTK_RESPONSE_OK);
    gtk_window_set_default_size(GTK_WINDOW(s_dialog), 480, 400);
    gtk_window_set_icon_name(GTK_WINDOW(s_dialog), "system-users");
    gtk_window_set_position(GTK_WINDOW(s_dialog), GTK_WIN_POS_CENTER);

    // Build the content area
    //
    GtkWidget* box_content =
        gtk_dialog_get_content_area(GTK_DIALOG(s_dialog));
    GtkWidget* box_header  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    GtkWidget* box_text    = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget* label_title = gtk_label_new(NULL);
    GtkWidget* label_desc  =
        gtk_label_new(
            _(
                "The picture you choose will appear on the Welcome screen "
                "and on the Start menu."
            )
        );
    GtkWidget* scrolled    = gtk_scrolled_window_new(NULL, NULL);

    gtk_container_set_border_width(GTK_CONTAINER(box_content), 12);
    gtk_box_set_spacing(GTK_BOX(box_content), 12);

    gchar* markup =
        g_markup_printf_escaped(
            "<span size=\"large\" weight=\"bold\">%s</span>",
            _("Pick a new picture for your account")
        );

    gtk_label_set_markup(GTK_LABEL(label_title), markup);
    g_free(markup);

    gtk_label_set_xalign(GTK_LABEL(label_title), 0.0f);
    gtk_label_set_xalign(GTK_LABEL(label_desc),  0.0f);
    gtk_label_set_line_wrap(GTK_LABEL(label_desc), TRUE);

    data->image_preview = gtk_image_new();
    gtk_widget_set_size_request(
        data->image_preview,
        USERPIC_PREVIEW_SIZE,
        USERPIC_PREVIEW_SIZE
    );

    gtk_box_pack_start(GTK_BOX(box_text), label_title, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box_text), label_desc,  FALSE, FALSE, 0);

    gtk_box_pack_start(
        GTK_BOX(box_header),
        data->image_preview,
        FALSE,
        FALSE,
        0
    );
    gtk_box_pack_start(GTK_BOX(box_header), box_text, TRUE, TRUE, 0);

    data->flowbox = gtk_flow_box_new();

    gtk_flow_box_set_selection_mode(
        GTK_FLOW_BOX(data->flowbox),
        GTK_SELECTION_SINGLE
    );
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(data->flowbox), TRUE);
    gtk_flow_box_set_activate_on_single_click(
        GTK_FLOW_BOX(data->flowbox),
        FALSE
    );
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(data->flowbox), 12);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(data->flowbox), 4);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(data->flowbox), 4);
    gtk_widget_set_valign(data->flowbox, GTK_ALIGN_START);

    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(scrolled),
        GTK_POLICY_NEVER,
        GTK_POLICY_AUTOMATIC
    );
    gtk_scrolled_window_set_shadow_type(
        GTK_SCROLLED_WINDOW(scrolled),
        GTK_SHADOW_IN
    );
    gtk_container_add(GTK_CONTAINER(scrolled), data->flowbox);

    gtk_box_pack_start(GTK_BOX(box_content), box_header, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box_content), scrolled,   TRUE,  TRUE,  0);

    populate_flowbox(data);

    // Show the current picture in the preview, if there is one
    //
    gchar* face_path =
        g_build_filename(g_get_home_dir(), ".face", NULL);

    if (g_file_test(face_path, G_FILE_TEST_IS_REGULAR))
    {
        GdkPixbuf* pixbuf =
            gdk_pixbuf_new_from_file_at_scale(
                face_path,
                USERPIC_PREVIEW_SIZE,
                USERPIC_PREVIEW_SIZE,
                TRUE,
                NULL
            );

        if (pixbuf)
        {
            gtk_image_set_from_pixbuf(
                GTK_IMAGE(data->image_preview),
                pixbuf
            );
            g_object_unref(pixbuf);
        }
    }

    g_free(face_path);

    // Signals
    //
    g_signal_connect(
        data->flowbox,
        "selected-children-changed",
        G_CALLBACK(on_flowbox_selected_children_changed),
        data
    );
    g_signal_connect(
        data->flowbox,
        "child-activated",
        G_CALLBACK(on_flowbox_child_activated),
        s_dialog
    );
    g_signal_connect(
        s_dialog,
        "response",
        G_CALLBACK(on_dialog_response),
        data
    );
    g_signal_connect(
        s_dialog,
        "destroy",
        G_CALLBACK(on_dialog_destroy),
        data
    );

    gtk_widget_show_all(s_dialog);
}

//
// PRIVATE FUNCTIONS
//
static gboolean apply_userpic(
    const gchar* path,
    GError**     error
)
{
    GdkPixbuf* pixbuf = gdk_pixbuf_new_from_file(path, error);

    if (!pixbuf)
    {
        return FALSE;
    }

    // Crop to a centred square, then scale
    //
    gint width  = gdk_pixbuf_get_width(pixbuf);
    gint height = gdk_pixbuf_get_height(pixbuf);
    gint side   = MIN(width, height);

    GdkPixbuf* square =
        gdk_pixbuf_new_subpixbuf(
            pixbuf,
            (width  - side) / 2,
            (height - side) / 2,
            side,
            side
        );
    GdkPixbuf* scaled =
        gdk_pixbuf_scale_simple(
            square,
            USERPIC_SAVE_SIZE,
            USERPIC_SAVE_SIZE,
            GDK_INTERP_BILINEAR
        );

    g_object_unref(square);
    g_object_unref(pixbuf);

    // Write to a temp file first, then move it over ~/.face so nothing ever
    // reads a half-written picture
    //
    gboolean success   = FALSE;
    gchar*   face_path = g_build_filename(g_get_home_dir(), ".face", NULL);
    gchar*   temp_path = g_strdup_printf("%s.new", face_path);

    if (gdk_pixbuf_save(scaled, temp_path, "png", error, NULL))
    {
        if (g_rename(temp_path, face_path) == 0)
        {
            success = TRUE;
        }
        else
        {
            int errsv = errno;

            g_set_error(
                error,
                G_FILE_ERROR,
                g_file_error_from_errno(errsv),
                "Unable to replace %s: %s",
                face_path,
                g_strerror(errsv)
            );

            g_unlink(temp_path);
        }
    }

    if (success)
    {
        notify_accounts_service(face_path);
    }

    g_object_unref(scaled);
    g_free(temp_path);
    g_free(face_path);

    return success;
}

static void browse_for_picture(
    GtkWidget*         dialog,
    UserpicDialogData* data
)
{
    GtkFileFilter* filter  = gtk_file_filter_new();
    GtkWidget*     chooser =
        gtk_file_chooser_dialog_new(
            _("Open"),
            GTK_WINDOW(dialog),
            GTK_FILE_CHOOSER_ACTION_OPEN,
            _("_Cancel"), GTK_RESPONSE_CANCEL,
            _("_Open"),   GTK_RESPONSE_ACCEPT,
            NULL
        );

    gtk_file_filter_set_name(filter, _("Image Files"));
    gtk_file_filter_add_pixbuf_formats(filter);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser), filter);

    const gchar* pics_dir =
        g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);

    if (pics_dir)
    {
        gtk_file_chooser_set_current_folder(
            GTK_FILE_CHOOSER(chooser),
            pics_dir
        );
    }

    if (gtk_dialog_run(GTK_DIALOG(chooser)) == GTK_RESPONSE_ACCEPT)
    {
        gchar* path =
            gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));

        if (path)
        {
            gtk_flow_box_unselect_all(GTK_FLOW_BOX(data->flowbox));
            set_selected_path(data, path);
            g_free(path);
        }
    }

    gtk_widget_destroy(chooser);
}

static void notify_accounts_service(
    const gchar* face_path
)
{
    // Best effort - lets the Welcome screen (via AccountsService/LightDM)
    // pick up the new picture too
    //
    GDBusConnection* conn = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);

    if (!conn)
    {
        return;
    }

    g_dbus_connection_call(
        conn,
        "org.freedesktop.Accounts",
        "/org/freedesktop/Accounts",
        "org.freedesktop.Accounts",
        "FindUserByName",
        g_variant_new("(s)", g_get_user_name()),
        G_VARIANT_TYPE("(o)"),
        G_DBUS_CALL_FLAGS_NONE,
        -1,
        NULL,
        on_accounts_find_user_finished,
        g_strdup(face_path)
    );

    g_object_unref(conn);
}

static void populate_flowbox(
    UserpicDialogData* data
)
{
    GError* error   = NULL;
    gchar*  pic_dir =
        g_build_filename(WINTC_ASSETS_DIR, "userpics", "default", NULL);
    GDir*   dir     = g_dir_open(pic_dir, 0, &error);

    if (!dir)
    {
        g_warning("taskband: cannot list user pictures: %s", error->message);
        g_clear_error(&error);
        g_free(pic_dir);
        return;
    }

    // Sort names so the grid order is stable
    //
    GList*       names = NULL;
    const gchar* name;

    while ((name = g_dir_read_name(dir)))
    {
        names = g_list_prepend(names, g_strdup(name));
    }

    g_dir_close(dir);

    names = g_list_sort(names, (GCompareFunc) g_strcmp0);

    for (GList* iter = names; iter; iter = iter->next)
    {
        gchar*     path   = g_build_filename(pic_dir, iter->data, NULL);
        GdkPixbuf* pixbuf =
            gdk_pixbuf_new_from_file_at_scale(
                path,
                USERPIC_THUMB_SIZE,
                USERPIC_THUMB_SIZE,
                TRUE,
                NULL
            );

        if (!pixbuf)
        {
            g_free(path);
            continue;
        }

        GtkWidget* image = gtk_image_new_from_pixbuf(pixbuf);

        g_object_unref(pixbuf);

        gtk_widget_set_margin_top(image, 4);
        gtk_widget_set_margin_bottom(image, 4);
        gtk_widget_set_margin_start(image, 4);
        gtk_widget_set_margin_end(image, 4);

        gtk_flow_box_insert(GTK_FLOW_BOX(data->flowbox), image, -1);

        // The flowbox wraps the image in a GtkFlowBoxChild, attach the path
        // there (takes ownership of path)
        //
        g_object_set_data_full(
            G_OBJECT(gtk_widget_get_parent(image)),
            "userpic-path",
            path,
            g_free
        );
    }

    g_list_free_full(names, g_free);
    g_free(pic_dir);
}

static void set_selected_path(
    UserpicDialogData* data,
    const gchar*       path
)
{
    g_free(data->selected_path);
    data->selected_path = g_strdup(path);

    gtk_widget_set_sensitive(data->button_ok, path != NULL);

    if (!path)
    {
        return;
    }

    GdkPixbuf* pixbuf =
        gdk_pixbuf_new_from_file_at_scale(
            path,
            USERPIC_PREVIEW_SIZE,
            USERPIC_PREVIEW_SIZE,
            TRUE,
            NULL
        );

    if (pixbuf)
    {
        gtk_image_set_from_pixbuf(GTK_IMAGE(data->image_preview), pixbuf);
        g_object_unref(pixbuf);
    }
}

//
// CALLBACKS
//
static void on_accounts_find_user_finished(
    GObject*      source,
    GAsyncResult* res,
    gpointer      user_data
)
{
    GDBusConnection* conn      = G_DBUS_CONNECTION(source);
    gchar*           face_path = (gchar*) user_data;
    GError*          error     = NULL;
    GVariant*        result    =
        g_dbus_connection_call_finish(conn, res, &error);

    if (!result)
    {
        g_warning(
            "taskband: AccountsService user lookup failed: %s",
            error->message
        );
        g_clear_error(&error);
        g_free(face_path);
        return;
    }

    const gchar* object_path;

    g_variant_get(result, "(&o)", &object_path);

    g_dbus_connection_call(
        conn,
        "org.freedesktop.Accounts",
        object_path,
        "org.freedesktop.Accounts.User",
        "SetIconFile",
        g_variant_new("(s)", face_path),
        NULL,
        G_DBUS_CALL_FLAGS_ALLOW_INTERACTIVE_AUTHORIZATION,
        -1,
        NULL,
        on_accounts_set_icon_finished,
        NULL
    );

    g_variant_unref(result);
    g_free(face_path);
}

static void on_accounts_set_icon_finished(
    GObject*      source,
    GAsyncResult* res,
    WINTC_UNUSED(gpointer user_data)
)
{
    GError*   error  = NULL;
    GVariant* result =
        g_dbus_connection_call_finish(G_DBUS_CONNECTION(source), res, &error);

    if (!result)
    {
        g_warning(
            "taskband: AccountsService did not accept the picture: %s",
            error->message
        );
        g_clear_error(&error);
        return;
    }

    g_variant_unref(result);
}

static void on_dialog_destroy(
    WINTC_UNUSED(GtkWidget* widget),
    gpointer user_data
)
{
    UserpicDialogData* data = (UserpicDialogData*) user_data;

    g_free(data->selected_path);
    g_free(data);

    s_dialog = NULL;
}

static void on_dialog_response(
    GtkDialog* dialog,
    gint       response_id,
    gpointer   user_data
)
{
    UserpicDialogData* data = (UserpicDialogData*) user_data;

    if (response_id == RESPONSE_BROWSE)
    {
        browse_for_picture(GTK_WIDGET(dialog), data);
        return;
    }

    if (response_id == GTK_RESPONSE_OK && data->selected_path)
    {
        GError* error = NULL;

        if (!apply_userpic(data->selected_path, &error))
        {
            wintc_nice_error_and_clear(&error, GTK_WINDOW(dialog));
            return;
        }

        if (data->callback)
        {
            data->callback(data->user_data);
        }
    }

    gtk_widget_destroy(GTK_WIDGET(dialog));
}

static void on_flowbox_selected_children_changed(
    GtkFlowBox* flowbox,
    gpointer    user_data
)
{
    UserpicDialogData* data     = (UserpicDialogData*) user_data;
    GList*             selected = gtk_flow_box_get_selected_children(flowbox);

    if (selected)
    {
        set_selected_path(
            data,
            g_object_get_data(G_OBJECT(selected->data), "userpic-path")
        );
    }

    g_list_free(selected);
}

static void on_flowbox_child_activated(
    WINTC_UNUSED(GtkFlowBox*      flowbox),
    WINTC_UNUSED(GtkFlowBoxChild* child),
    gpointer user_data
)
{
    // Double-clicking a picture is the same as clicking Change Picture
    //
    gtk_dialog_response(GTK_DIALOG(user_data), GTK_RESPONSE_OK);
}
