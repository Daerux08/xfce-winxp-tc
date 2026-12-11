#include <glib.h>
#include <wintc/comgtk.h>

#include "../public/action.h"
#include "../public/errors.h"
#include "../public/exec.h"

//
// PRIVATE CONSTANTS
//
#define CPL_PRINTERS_GUID "2ea9a9c1-bea4-41aa-a263-7fca5e22ced0"
#define HELP_URL          "https://github.com/rozniak/xfce-winxp-tc/wiki"

//
// FORWARD DECLARATIONS
//
gboolean launch_exo_fm(
    const gchar* target,
    GError**     error
);

//
// PUBLIC FUNCTIONS
//
gboolean wintc_launch_action(
    WinTCAction action_id,
    GError**    error
)
{
    switch (action_id)
    {
        case WINTC_ACTION_MYDOCS:
            return
                launch_exo_fm(
                    g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS),
                    error
                );

        case WINTC_ACTION_MYPICS:
            return
                launch_exo_fm(
                    g_get_user_special_dir(G_USER_DIRECTORY_PICTURES),
                    error
                );

        case WINTC_ACTION_MYMUSIC:
            return
                launch_exo_fm(
                    g_get_user_special_dir(G_USER_DIRECTORY_MUSIC),
                    error
                );

        // TODO: There isn't really a good option for this at the moment, maybe if we
        //       implement an Explorer replica we can have it open a view of disks
        //
        case WINTC_ACTION_MYCOMP:
            return
                launch_exo_fm(
                    "/",
                    error
                );

        case WINTC_ACTION_CONTROL:
            return wintc_launch_command("xfce4-settings-manager", error);

        case WINTC_ACTION_MIMEMGMT:
            return wintc_launch_command("xfce4-mime-settings", error);

        // Prefer the WinTC Printers and Faxes applet when it's installed,
        // it opens in Explorer via its shell namespace GUID
        //
        case WINTC_ACTION_PRINTERS:
            if (
                g_file_test(
                    WINTC_ASSETS_DIR "/cpl/printers.desktop",
                    G_FILE_TEST_EXISTS
                )
            )
            {
                return
                    wintc_launch_command(
                        "explorer ::{" CPL_PRINTERS_GUID "}",
                        error
                    );
            }

            return
                wintc_launch_command_with_fallbacks(
                    error,
                    "system-config-printer",
                    "systemsettings kcm_printer_manager",
                    NULL
                );

        // TODO: XP shows a submenu of connections here, for now open the
        //       network connections manager that's available
        //
        case WINTC_ACTION_CONNECTTO:
            return
                wintc_launch_command_with_fallbacks(
                    error,
                    "nm-connection-editor",
                    "systemsettings kcm_networkmanagement",
                    "xfce4-settings-manager",
                    NULL
                );

        case WINTC_ACTION_HELP:
            return
                wintc_launch_command_with_fallbacks(
                    error,
                    "exo-open --launch WebBrowser " HELP_URL,
                    "xdg-open " HELP_URL,
                    NULL
                );

        case WINTC_ACTION_RUN:
            // TODO: In future we will handle missing components gracefully (say, if
            //       the Run component is missing here)
            //
            //       See issue #134 for details
            //
            return wintc_launch_command("run", error);

        case WINTC_ACTION_LOGOFF:
            return
                wintc_launch_command_with_fallbacks(
                    error,
                    "wintc-exitwin --user-options",
                    "xfce4-session-logout",
                    NULL
                );

        case WINTC_ACTION_SHUTDOWN:
            return
                wintc_launch_command_with_fallbacks(
                    error,
                    "wintc-exitwin --power-options",
                    "xfce4-session-logout",
                    NULL
                );

        // Use the taskband search popup (the same one Win+S opens) if the
        // Search toolbar extension is installed - the fallbacks below only
        // kick in when a program is missing, and wintc-taskband exists even
        // without the extension, so check for it up front
        //
        case WINTC_ACTION_SEARCH:
            if (
                g_file_test(
                    WINTC_ASSETS_DIR "/toolbar/srchbar.desktop",
                    G_FILE_TEST_EXISTS
                )
            )
            {
                return wintc_launch_command("wintc-taskband --search", error);
            }

            return
                wintc_launch_command_with_fallbacks(
                    error,
                    "catfish",
                    "xfce4-appfinder",
                    NULL
                );

        // Default to 'not implemented' error
        //
        default:
            g_set_error(
                error,
                WINTC_GENERAL_ERROR,
                WINTC_GENERAL_ERROR_NOTIMPL,
                "Action code is not implemented: %d",
                action_id
            );

            return FALSE;
    }
}

//
// PRIVATE FUNCTIONS
//
gboolean launch_exo_fm(
    const gchar* target,
    GError**     error
)
{
    gchar*   cmdline;
    gboolean ret;

    cmdline =
        g_strdup_printf(
            "exo-open --launch FileManager %s",
            target
        );

    ret = wintc_launch_command(cmdline, error);

    g_free(cmdline);

    return ret;
}
