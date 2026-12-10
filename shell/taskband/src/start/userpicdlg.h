#ifndef __USERPICDLG_START_H__
#define __USERPICDLG_START_H__

#include <glib.h>

//
// PUBLIC TYPES
//
typedef void (*WinTCUserpicChangedFunc) (gpointer user_data);

//
// INTERNAL FUNCTIONS
//

/**
 * Shows the 'Pick a new picture for your account' dialog. If the dialog is
 * already open, it is brought to the front instead.
 *
 * @param callback  Called after a new picture has been written to ~/.face.
 * @param user_data Passed to the callback.
 */
void show_userpic_dialog(
    WinTCUserpicChangedFunc callback,
    gpointer                user_data
);

#endif
