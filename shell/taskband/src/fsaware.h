#ifndef __FSAWARE_H__
#define __FSAWARE_H__

#include <gtk/gtk.h>

//
// PUBLIC FUNCTIONS
//

/**
 * Keeps the taskband on top of other windows, like 'Keep the taskbar on top
 * of other windows' in XP, except while the active window is full screen or
 * covers the whole monitor (full screen and borderless windowed games). When
 * such a window loses focus, eg. by Alt+Tab, the taskband comes back on top.
 *
 * Does nothing if the display is not X11.
 *
 * @param window The taskband window.
 */
void wintc_taskband_fsaware_attach(
    GtkWindow* window
);

#endif
