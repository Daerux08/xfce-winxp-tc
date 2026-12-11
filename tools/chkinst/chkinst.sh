#!/usr/bin/env bash

#
# chkinst.sh - Check Installation
#
# This source-code is part of Windows XP stuff for XFCE:
# <<https://www.oddmatics.uk>>
#
# Checks that an installed system is set up to run the WinTC shell for the
# current user: packages, display manager, session, appearance, sounds and
# shortcuts. The script only reads state, it never changes anything.
#

#
# CONSTANTS
#
WINTC_SHARE="/usr/share/wintc"
WINTC_LIB_DIRS=(
    "/usr/lib/x86_64-linux-gnu/wintc"
    "/usr/lib/aarch64-linux-gnu/wintc"
    "/usr/lib/wintc"
    "/usr/lib64/wintc"
    "/usr/local/lib/wintc"
)

REQUIRED_COMMANDS=(
    'wintc-taskband'
    'wintc-desktop'
    'logonui'
    'wintc-exitwin'
    'run'
    'explorer'
)

# Programs that conflict with the WinTC shell when left running
CONFLICTING_PROGRAMS=(
    'xfce4-panel'
    'xfdesktop'
)



#
# STATE
#
NUM_OK=0
NUM_WARN=0
NUM_FAIL=0

if [[ -t 1 ]]
then
    C_OK=$'\e[32m'
    C_WARN=$'\e[33m'
    C_FAIL=$'\e[31m'
    C_HEAD=$'\e[1m'
    C_DIM=$'\e[2m'
    C_RESET=$'\e[0m'
fi



#
# FUNCTIONS
#
section()
{
    echo ""
    echo "${C_HEAD}$1${C_RESET}"
}

ok()
{
    echo "  ${C_OK}[ OK ]${C_RESET} $1"
    ((NUM_OK++))
}

warn()
{
    echo "  ${C_WARN}[WARN]${C_RESET} $1"
    [[ -n "$2" ]] && echo "         ${C_DIM}fix: $2${C_RESET}"
    ((NUM_WARN++))
}

fail()
{
    echo "  ${C_FAIL}[FAIL]${C_RESET} $1"
    [[ -n "$2" ]] && echo "         ${C_DIM}fix: $2${C_RESET}"
    ((NUM_FAIL++))
}

info()
{
    echo "  ${C_DIM}[INFO]${C_RESET} $1"
}

xfconf_get()
{
    xfconf-query -c "$1" -p "$2" 2>/dev/null
}

# Is a sound/icon/cursor/gtk theme with this name installed?
theme_exists()
{
    local kind="$1" # sounds, icons, themes
    local name="$2"
    local dir

    for dir in "${HOME}/.local/share/${kind}" \
               "${HOME}/.${kind}"             \
               "/usr/local/share/${kind}"     \
               "/usr/share/${kind}"
    do
        [[ -d "${dir}/${name}" ]] && return 0
    done

    # Theme names may differ from their directory names (sound themes)
    if [[ "${kind}" == "sounds" ]]
    then
        grep -lqsx "Name=${name}" /usr/share/sounds/*/index.theme \
                                  "${HOME}"/.local/share/sounds/*/index.theme \
            && return 0
    fi

    return 1
}

check_xsetting()
{
    local prop="$1"
    local expected="$2"
    local kind="$3"
    local actual

    actual=$(xfconf_get xsettings "${prop}")

    if [[ -z "${actual}" ]]
    then
        warn "${prop} is not set (expected '${expected}')" \
             "xfconf-query -c xsettings -p ${prop} -n -t string -s '${expected}'"
        return
    fi

    if [[ -n "${kind}" ]] && ! theme_exists "${kind}" "${actual}"
    then
        fail "${prop} is '${actual}', which is not installed" \
             "xfconf-query -c xsettings -p ${prop} -s '${expected}'"
        return
    fi

    if [[ "${actual}" == "${expected}" ]]
    then
        ok "${prop} = '${actual}'"
    else
        warn "${prop} is '${actual}' (setup default is '${expected}')" \
             "xfconf-query -c xsettings -p ${prop} -s '${expected}'"
    fi
}

# Prints the commands the Xfce failsafe session starts, one per line
failsafe_commands()
{
    local session="$1"
    local count
    local i

    count=$(xfconf_get xfce4-session "/sessions/${session}/Count")

    [[ -z "${count}" ]] && return

    for ((i = 0; i < count; i++))
    do
        xfconf-query -c xfce4-session \
                     -p "/sessions/${session}/Client${i}_Command" 2>/dev/null \
            | tail -n +3
    done
}

# Is an autostart entry for this desktop file enabled for Xfce?
autostart_enabled()
{
    local name="$1"
    local file

    file="${HOME}/.config/autostart/${name}"

    if [[ ! -f "${file}" ]]
    then
        file="/etc/xdg/autostart/${name}"
    fi

    [[ -f "${file}" ]] || return 1

    # Disabled per-user or system-wide
    grep -qsx "Hidden=true" "${HOME}/.config/autostart/${name}" && return 1
    grep -qsxi "X-XFCE-Autostart-Override=false" \
        "${HOME}/.config/autostart/${name}" && return 1

    return 0
}



#
# MAIN SCRIPT
#
# logonui is installed to sbin, which is not on a normal user PATH
PATH="${PATH}:/usr/local/sbin:/usr/sbin:/sbin"

echo "${C_HEAD}WinTC installation check${C_RESET} (user: ${USER}, host: $(hostname))"

#
# Packages / files
#
section "Installed components"

for cmd in "${REQUIRED_COMMANDS[@]}"
do
    if command -v "${cmd}" >/dev/null 2>&1
    then
        ok "${cmd}"
    else
        fail "${cmd} not found" "build and install its package (packaging/build.sh)"
    fi
done

lib_dir=""

for dir in "${WINTC_LIB_DIRS[@]}"
do
    if [[ -d "${dir}" ]]
    then
        lib_dir="${dir}"
        break
    fi
done

for toolbar in adrbar:libwintc-toolbar-address.so srchbar:libwintc-toolbar-search.so
do
    desktop="${toolbar%%:*}"
    lib="${toolbar##*:}"

    if [[ ! -f "${WINTC_SHARE}/toolbar/${desktop}.desktop" ]]
    then
        warn "toolbar ${desktop} is not installed" \
             "install the shell/shext/${desktop} package"
    elif [[ -z "${lib_dir}" || ! -f "${lib_dir}/toolbar/${lib}" ]]
    then
        fail "toolbar ${desktop} is registered but ${lib} is missing" \
             "reinstall the shell/shext/${desktop} package"
    else
        ok "toolbar ${desktop}"
    fi
done

if [[ -f "${WINTC_SHARE}/cpl/printers.desktop" ]]
then
    ok "Printers and Faxes control panel"
else
    warn "Printers and Faxes control panel is not installed" \
         "install the shell/cpl/printers package"
fi

if command -v dpkg-query >/dev/null 2>&1
then
    broken=$(dpkg-query -W -f='${Package} ${db:Status-Abbrev}\n' \
                 'wintc-*' 'libwintc-*' 2>/dev/null \
             | awk '$2 != "ii" && $2 != "un" { print $1 }')

    if [[ -n "${broken}" ]]
    then
        fail "packages not fully installed: $(echo ${broken})" \
             "sudo apt install -f"
    else
        info "$(dpkg-query -W 'wintc-*' 'libwintc-*' 2>/dev/null | wc -l) wintc packages installed"
    fi
fi

#
# Login screen
#
section "Login screen"

if [[ -f /etc/X11/default-display-manager ]]
then
    dm=$(cat /etc/X11/default-display-manager)

    if [[ "${dm}" == */lightdm ]]
    then
        ok "default display manager is LightDM"
    else
        warn "default display manager is ${dm}, the XP Welcome screen needs LightDM" \
             "echo /usr/sbin/lightdm | sudo tee /etc/X11/default-display-manager"
    fi
fi

if command -v systemctl >/dev/null 2>&1
then
    if systemctl is-enabled lightdm >/dev/null 2>&1
    then
        ok "lightdm.service is enabled"
    else
        warn "lightdm.service is not enabled" "sudo systemctl enable lightdm"
    fi

    for other in sddm gdm gdm3 lxdm
    do
        if systemctl is-enabled "${other}" >/dev/null 2>&1
        then
            warn "${other}.service is also enabled, it may win the race at boot" \
                 "sudo systemctl disable ${other}"
        fi
    done
fi

greeter=$(cat /etc/lightdm/lightdm.conf /etc/lightdm/lightdm.conf.d/*.conf \
              2>/dev/null | grep -E '^\s*greeter-session\s*=' | tail -n 1 \
              | cut -d= -f2 | tr -d ' ')

if [[ "${greeter}" == "wintc-logonui" ]]
then
    if [[ -f /usr/share/xgreeters/wintc-logonui.desktop ]]
    then
        ok "LightDM greeter is wintc-logonui"
    else
        fail "LightDM greeter is wintc-logonui, but its greeter file is missing" \
             "reinstall the base/logonui package"
    fi
else
    warn "LightDM greeter is '${greeter:-default}', not wintc-logonui" \
         "add 'greeter-session=wintc-logonui' under [Seat:*] in /etc/lightdm/lightdm.conf.d/50-wintc-logonui.conf"
fi

#
# Session
#
section "Desktop session"

for name in wintc-taskband wintc-desktop
do
    if autostart_enabled "${name}.desktop"
    then
        ok "${name} starts at login"
    else
        fail "${name} does not start at login" \
             "re-run the first-run setup, or copy its startup .desktop file to ~/.config/autostart"
    fi
done

for session in Failsafe FailsafeWayland
do
    clients=$(failsafe_commands "${session}")

    for prog in "${CONFLICTING_PROGRAMS[@]}"
    do
        if grep -qx "${prog}" <<< "${clients}"
        then
            fail "${prog} is started by the ${session} session" \
                 "remove it from the session: Settings > Session and Startup, or xfconf-query -c xfce4-session"
        fi
    done
done

for prog in "${CONFLICTING_PROGRAMS[@]}"
do
    if autostart_enabled "${prog}.desktop"
    then
        warn "${prog} has an enabled autostart entry" \
             "printf '[Desktop Entry]\\nHidden=true\\n' > ~/.config/autostart/${prog}.desktop"
    fi

    if pgrep -u "${USER}" -x "${prog}" >/dev/null
    then
        warn "${prog} is running right now (conflicts with the WinTC shell)" \
             "${prog} --quit"
    fi
done

if ls "${HOME}"/.cache/sessions/xfce4-session-* >/dev/null 2>&1 \
   && [[ "$(xfconf_get xfce4-session /general/SaveOnExit)" != "false" ]]
then
    warn "Xfce saves and restores sessions, which can bring back removed programs" \
         "xfconf-query -c xfce4-session -p /general/SaveOnExit -n -t bool -s false"
fi

if [[ -n "${DISPLAY}" ]]
then
    for prog in wintc-taskband wintc-desktop
    do
        if pgrep -u "${USER}" -x "${prog}" >/dev/null
        then
            ok "${prog} is running"
        else
            warn "${prog} is not running in this session" \
                 "setsid -f ${prog}"
        fi
    done
else
    info "no graphical session here, skipping running-process checks"
fi

if command -v xrdp >/dev/null 2>&1 || [[ -f /etc/xrdp/xrdp.ini ]]
then
    if [[ ! -f "${HOME}/.xsession" ]]
    then
        warn "xrdp is installed but ~/.xsession is missing (remote logins may not start Xfce)" \
             "printf '#!/bin/sh\\nexec dbus-run-session -- xfce4-session\\n' > ~/.xsession"
    elif grep -q "dbus-run-session" "${HOME}/.xsession"
    then
        ok "remote desktop logins use their own D-Bus session"
    else
        warn "remote desktop logins share D-Bus with local logins (local Xfce login will quit while remote is active)" \
             "start xfce4-session with 'dbus-run-session --' in ~/.xsession"
    fi
fi

#
# Appearance
#
section "Appearance"

if command -v xfconf-query >/dev/null 2>&1
then
    check_xsetting /Net/ThemeName        "Windows XP style (Blue)" themes
    check_xsetting /Net/IconThemeName    "luna"                    icons
    check_xsetting /Gtk/CursorThemeName  "standard-with-shadow"    icons
    check_xsetting /Gtk/FontName         "Tahoma 8"

    wm_theme=$(xfconf_get xfwm4 /general/theme)

    if [[ -z "${wm_theme}" ]]
    then
        warn "window border theme is not set"
    elif theme_exists themes "${wm_theme}"
    then
        ok "window border theme = '${wm_theme}'"
    else
        fail "window border theme '${wm_theme}' is not installed" \
             "xfconf-query -c xfwm4 -p /general/theme -s 'Windows XP style (Blue)'"
    fi

    layout=$(xfconf_get xfwm4 /general/button_layout)

    if [[ "${layout}" == "O|HMC" ]]
    then
        ok "title bar buttons are Minimize, Maximize, Close"
    else
        warn "title bar button layout is '${layout}' (XP is 'O|HMC')" \
             "xfconf-query -c xfwm4 -p /general/button_layout -s 'O|HMC'"
    fi
else
    fail "xfconf-query not found, cannot read Xfce settings" \
         "sudo apt install xfconf"
fi

#
# Sounds
#
section "Sounds"

check_xsetting /Net/SoundThemeName "Windows XP Default" sounds

if [[ "$(xfconf_get xsettings /Net/EnableEventSounds)" == "true" ]]
then
    ok "event sounds are enabled"
else
    warn "event sounds are disabled" \
         "xfconf-query -c xsettings -p /Net/EnableEventSounds -n -t bool -s true"
fi

gtk_modules="$(xfconf_get xsettings /Gtk/Modules):${GTK_MODULES}"

if [[ "${gtk_modules}" == *canberra-gtk-module* ]]
then
    if compgen -G "/usr/lib/*/gtk-3.0/modules/libcanberra-gtk3-module.so" \
           >/dev/null \
       || compgen -G "/usr/lib*/gtk-3.0/modules/libcanberra-gtk3-module.so" \
           >/dev/null
    then
        ok "GTK sound module is loaded"
    else
        fail "GTK sound module is configured but not installed" \
             "sudo apt install libcanberra-gtk3-module"
    fi
else
    warn "GTK sound module is not loaded, apps will not play dialog or click sounds" \
         "xfconf-query -c xsettings -p /Gtk/Modules -n -t string -s canberra-gtk-module"
fi

if command -v canberra-gtk-play >/dev/null 2>&1
then
    ok "canberra-gtk-play is installed"
else
    warn "canberra-gtk-play is missing, the logon sound cannot play" \
         "sudo apt install gnome-session-canberra"
fi

if command -v pactl >/dev/null 2>&1
then
    if [[ "$(pactl get-sink-mute @DEFAULT_SINK@ 2>/dev/null)" == *yes* ]]
    then
        warn "default audio output is muted" \
             "pactl set-sink-mute @DEFAULT_SINK@ 0"
    elif pactl info >/dev/null 2>&1
    then
        ok "audio output is available and not muted"
    else
        info "no audio server reachable from here"
    fi
fi

#
# Keyboard shortcuts
#
section "Keyboard shortcuts"

check_shortcut()
{
    local key="$1"
    local expected="$2"
    local label="$3"
    local actual

    actual=$(xfconf_get xfce4-keyboard-shortcuts "/commands/custom/${key}")

    if [[ "${actual}" == "${expected}" ]]
    then
        ok "${label} (${key})"
    else
        warn "${key} runs '${actual:-nothing}', expected '${expected}'" \
             "xfconf-query -c xfce4-keyboard-shortcuts -p '/commands/custom/${key}' -n -t string -s '${expected}'"
    fi
}

check_shortcut "Super_L"  "wintc-taskband --start"        "Start menu"
check_shortcut "<Super>s" "wintc-taskband --search"       "Search"
check_shortcut "<Super>l" "wintc-exitwin --user-options" "Log Off / Switch User"

if pgrep -u "${USER}" -x xcape >/dev/null
then
    warn "xcape is running and remaps a Windows key tap, which can fight the Start menu shortcut" \
         "disable ~/.config/autostart/xcape.desktop"
fi

#
# Summary
#
echo ""
echo "${C_HEAD}Summary:${C_RESET} ${C_OK}${NUM_OK} ok${C_RESET}, ${C_WARN}${NUM_WARN} warnings${C_RESET}, ${C_FAIL}${NUM_FAIL} failed${C_RESET}"

if ((NUM_FAIL > 0))
then
    exit 2
elif ((NUM_WARN > 0))
then
    exit 1
fi

exit 0
