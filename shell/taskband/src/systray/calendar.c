#include <glib.h>
#include <glib/gi18n.h>
#include <gtk/gtk.h>
#include <wintc/comgtk.h>
#include <wintc/shelldpa.h>

#include "calendar.h"

//
// PRIVATE DEFINES
//

// Clicking the clock while the calendar is open takes the focus off the
// calendar, which closes it before we see the click - a click this soon after
// (in microseconds) is that same click, and must not open it again
//
#define REOPEN_GUARD_US (250 * 1000)

//
// PRIVATE STRUCTURES
//
typedef struct _CalendarData
{
    GtkWidget* event_box;
    GtkWidget* popup;
    GtkWidget* box;
    GtkWidget* calendar;
    GtkWidget* button_today;

    gint64     time_hidden;
} CalendarData;

//
// FORWARD DECLARATIONS
//
static void calendar_mark_today(
    CalendarData* data
);
static void calendar_go_to_today(
    CalendarData* data
);
static void calendar_show(
    CalendarData* data
);

static void on_button_today_clicked(
    GtkButton* self,
    gpointer   user_data
);
static void on_calendar_month_changed(
    GtkCalendar* self,
    gpointer     user_data
);
static gboolean on_event_box_button_press_event(
    GtkWidget*      self,
    GdkEventButton* event,
    gpointer        user_data
);
static void on_event_box_destroy(
    GtkWidget* self,
    gpointer   user_data
);
static void on_popup_hide(
    GtkWidget* self,
    gpointer   user_data
);
static gboolean on_popup_key_press_event(
    GtkWidget*   self,
    GdkEventKey* event,
    gpointer     user_data
);

//
// PUBLIC FUNCTIONS
//
GtkWidget* wintc_calendar_button_new(
    GtkWidget* clock
)
{
    static gboolean css_added = FALSE;

    if (!css_added)
    {
        GtkCssProvider* css = gtk_css_provider_new();

        gtk_css_provider_load_from_resource(
            css,
            "/uk/oddmatics/wintc/taskband/calendar-popup.css"
        );

        // The theme styles calendars itself, so this has to go above it
        //
        gtk_style_context_add_provider_for_screen(
            gdk_screen_get_default(),
            GTK_STYLE_PROVIDER(css),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
        );
        g_object_unref(css);

        css_added = TRUE;
    }

    CalendarData* data = g_new0(CalendarData, 1);

    // Clickable area around the clock
    //
    data->event_box = gtk_event_box_new();

    gtk_event_box_set_visible_window(GTK_EVENT_BOX(data->event_box), FALSE);
    gtk_container_add(GTK_CONTAINER(data->event_box), clock);

    // Calendar popup
    //
    data->popup        = wintc_dpa_create_popup(data->event_box, FALSE);
    data->box          = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    data->calendar     = gtk_calendar_new();
    data->button_today = gtk_button_new_with_label("");

    gtk_button_set_relief(GTK_BUTTON(data->button_today), GTK_RELIEF_NONE);
    gtk_widget_set_can_focus(data->button_today, FALSE);

    wintc_widget_add_style_class(data->popup, "wintc-calendar");

    gtk_box_pack_start(
        GTK_BOX(data->box),
        data->calendar,
        TRUE,
        TRUE,
        0
    );
    gtk_box_pack_start(
        GTK_BOX(data->box),
        data->button_today,
        FALSE,
        FALSE,
        0
    );
    gtk_container_add(GTK_CONTAINER(data->popup), data->box);

    g_signal_connect(
        data->button_today,
        "clicked",
        G_CALLBACK(on_button_today_clicked),
        data
    );
    g_signal_connect(
        data->calendar,
        "month-changed",
        G_CALLBACK(on_calendar_month_changed),
        data
    );
    g_signal_connect(
        data->event_box,
        "button-press-event",
        G_CALLBACK(on_event_box_button_press_event),
        data
    );
    g_signal_connect(
        data->event_box,
        "destroy",
        G_CALLBACK(on_event_box_destroy),
        data
    );
    g_signal_connect(
        data->popup,
        "hide",
        G_CALLBACK(on_popup_hide),
        data
    );
    g_signal_connect(
        data->popup,
        "key-press-event",
        G_CALLBACK(on_popup_key_press_event),
        data
    );

    return data->event_box;
}

//
// PRIVATE FUNCTIONS
//
static void calendar_mark_today(
    CalendarData* data
)
{
    GDateTime* now   = g_date_time_new_now_local();
    guint      year  = 0;
    guint      month = 0;

    gtk_calendar_get_date(
        GTK_CALENDAR(data->calendar),
        &year,
        &month,
        NULL
    );
    gtk_calendar_clear_marks(GTK_CALENDAR(data->calendar));

    // GtkCalendar keeps the same day number selected in every month, so only
    // keep a selection in the month it belongs to
    //
    // Note that GtkCalendar months start from 0
    //
    if (
        (gint) year      == g_date_time_get_year(now) &&
        (gint) month + 1 == g_date_time_get_month(now)
    )
    {
        guint day = (guint) g_date_time_get_day_of_month(now);

        gtk_calendar_mark_day(GTK_CALENDAR(data->calendar), day);
        gtk_calendar_select_day(GTK_CALENDAR(data->calendar), day);
    }
    else
    {
        gtk_calendar_select_day(GTK_CALENDAR(data->calendar), 0);
    }

    g_date_time_unref(now);
}

static void calendar_go_to_today(
    CalendarData* data
)
{
    GDateTime* now  = g_date_time_new_now_local();
    gchar*     date = g_date_time_format(now, "%x");
    gchar*     text = g_strdup_printf(_("Today: %s"), date);

    gtk_button_set_label(GTK_BUTTON(data->button_today), text);

    gtk_calendar_select_month(
        GTK_CALENDAR(data->calendar),
        (guint) g_date_time_get_month(now) - 1,
        (guint) g_date_time_get_year(now)
    );
    calendar_mark_today(data);

    g_free(text);
    g_free(date);
    g_date_time_unref(now);
}

static void calendar_show(
    CalendarData* data
)
{
    calendar_go_to_today(data);

    if (wintc_get_display_protocol_in_use() != WINTC_DISPPROTO_X11)
    {
        wintc_dpa_show_popup(data->popup, data->event_box);
        return;
    }

    // wintc_dpa_show_popup() lines the popup up with the left of its owner,
    // the clock is in the corner so that would go off the screen - sit in the
    // corner above the taskband instead
    //
    GdkWindow*     wnd_taskband =
        gtk_widget_get_window(gtk_widget_get_toplevel(data->event_box));
    GdkMonitor*    monitor      =
        gdk_display_get_monitor_at_window(
            gtk_widget_get_display(data->event_box),
            wnd_taskband
        );
    GdkRectangle   geo;
    GtkRequisition size;
    gint           taskband_y = 0;

    gdk_monitor_get_geometry(monitor, &geo);
    gdk_window_get_origin(wnd_taskband, NULL, &taskband_y);

    gtk_widget_show_all(data->box);
    gtk_widget_get_preferred_size(data->popup, NULL, &size);

    gtk_window_move(
        GTK_WINDOW(data->popup),
        geo.x + geo.width - size.width,
        taskband_y - size.height
    );
    gtk_window_present_with_time(
        GTK_WINDOW(data->popup),
        gtk_get_current_event_time()
    );

    gtk_widget_grab_focus(data->calendar);
}

//
// CALLBACKS
//
static void on_button_today_clicked(
    WINTC_UNUSED(GtkButton* self),
    gpointer user_data
)
{
    calendar_go_to_today((CalendarData*) user_data);
}

static void on_calendar_month_changed(
    WINTC_UNUSED(GtkCalendar* self),
    gpointer user_data
)
{
    calendar_mark_today((CalendarData*) user_data);
}

static gboolean on_event_box_button_press_event(
    WINTC_UNUSED(GtkWidget* self),
    GdkEventButton* event,
    gpointer        user_data
)
{
    CalendarData* data = (CalendarData*) user_data;

    // Leave right clicks for the taskband's own menu
    //
    if (event->button != GDK_BUTTON_PRIMARY)
    {
        return GDK_EVENT_PROPAGATE;
    }

    if (event->type != GDK_BUTTON_PRESS)
    {
        return GDK_EVENT_STOP;
    }

    if (gtk_widget_get_visible(data->popup))
    {
        gtk_widget_hide(data->popup);
        data->time_hidden = 0;
    }
    else if (
        data->time_hidden == 0 ||
        g_get_monotonic_time() - data->time_hidden > REOPEN_GUARD_US
    )
    {
        calendar_show(data);
    }

    return GDK_EVENT_STOP;
}

static void on_event_box_destroy(
    WINTC_UNUSED(GtkWidget* self),
    gpointer user_data
)
{
    CalendarData* data = (CalendarData*) user_data;

    g_signal_handlers_disconnect_by_data(data->popup, data);
    g_signal_handlers_disconnect_by_data(data->calendar, data);
    g_signal_handlers_disconnect_by_data(data->button_today, data);
    g_signal_handlers_disconnect_by_data(data->event_box, data);

    gtk_widget_destroy(data->popup);

    g_free(data);
}

static void on_popup_hide(
    WINTC_UNUSED(GtkWidget* self),
    gpointer user_data
)
{
    ((CalendarData*) user_data)->time_hidden = g_get_monotonic_time();
}

static gboolean on_popup_key_press_event(
    GtkWidget*   self,
    GdkEventKey* event,
    WINTC_UNUSED(gpointer user_data)
)
{
    if (event->keyval != GDK_KEY_Escape)
    {
        return GDK_EVENT_PROPAGATE;
    }

    gtk_widget_hide(self);

    return GDK_EVENT_STOP;
}
