#ifndef __INTAPI_H__
#define __INTAPI_H__

#include <glib.h>

//
// PUBLIC CONSTANTS
//

// Taskband host API
//
#define WINTC_TASKBAND_HOSTEXT_TOOLBAR 1000

// Notification area host API
//
#define WINTC_NOTIFAREA_HOSTEXT_ICON 1

//
// INTERNAL FUNCTIONS
//

/**
 * Whether the taskband is locked (Lock the Taskbar) - when locked, things on
 * the taskband can't be dragged around to rearrange them.
 *
 * @return TRUE if the taskband is locked.
 */
gboolean wintc_taskband_is_locked(void);

#endif
