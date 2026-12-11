#ifndef __NETWORK_H__
#define __NETWORK_H__

#include <glib.h>
#include <gtk/gtk.h>
#include <wintc/shellext.h>

//
// GTK OOP BOILERPLATE
//
#define WINTC_TYPE_NOTIFICATION_NETWORK (wintc_notification_network_get_type())

G_DECLARE_FINAL_TYPE(
    WinTCNotificationNetwork,
    wintc_notification_network,
    WINTC,
    NOTIFICATION_NETWORK,
    WinTCShextUIController
)

//
// PUBLIC TYPES
//

/**
 * Called for each network connection shown in the notification area.
 *
 * @param connection_name The XP-style name, eg. 'Wireless Network Connection'.
 * @param icon_names      Icon names for the connection's current state.
 * @param handle          Pass to wintc_notification_network_activate_connection().
 * @param user_data       The user data.
 */
typedef void (*WinTCNetConnectionFunc) (
    const gchar*        connection_name,
    const gchar* const* icon_names,
    gpointer            handle,
    gpointer            user_data
);

//
// PUBLIC FUNCTIONS
//

/**
 * Calls a function for each network connection in the notification area,
 * sorted by name.
 *
 * @param func      The function.
 * @param user_data The user data to pass to the function.
 */
void wintc_notification_network_foreach_connection(
    WinTCNetConnectionFunc func,
    gpointer               user_data
);

/**
 * Opens a connection the same way as clicking its notification area icon:
 * Status if connected, otherwise the wireless networks list.
 *
 * @param handle The handle given by
 *               wintc_notification_network_foreach_connection().
 * @return True if the connection still exists and was opened.
 */
gboolean wintc_notification_network_activate_connection(
    gpointer handle
);

#endif
