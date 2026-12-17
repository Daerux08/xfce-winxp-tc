#ifndef __CALENDAR_H__
#define __CALENDAR_H__

#include <glib.h>
#include <gtk/gtk.h>

//
// PUBLIC FUNCTIONS
//

/**
 * Creates a clickable wrapper around the taskbar clock, that opens and closes
 * a pop-up calendar.
 *
 * @param clock The clock widget to wrap.
 * @return The wrapper widget, containing the clock.
 */
GtkWidget* wintc_calendar_button_new(
    GtkWidget* clock
);

#endif
