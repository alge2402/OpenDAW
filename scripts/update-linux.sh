#!/bin/bash
set -euo pipefail

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ] || { [ "$#" -eq 2 ] && [ "$2" != --start ]; }; then
    printf '%s\n' 'Usage: install-update.sh /absolute/path/to/the/original-OpenDAW-1.0.0-amd64.deb [--start]' >&2
    exit 2
fi
case "$1" in
    /*) baseline=$1 ;;
    *) printf '%s\n' 'Pass an absolute path to the rollback package.' >&2; exit 2 ;;
esac
if [ "$(id -u)" -ne 0 ]; then
    printf '%s\n' 'Run the update with the privileges required by dpkg.' >&2
    exit 2
fi

bundle=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$bundle"
sha256sum --check --strict SHA256SUMS.txt
{
    IFS= read -r from_version
    IFS= read -r to_version
    IFS= read -r payload
} < VERSION
case "$payload" in
    opendaw_*_amd64.deb) ;;
    *) printf '%s\n' 'The update payload name is invalid.' >&2; exit 2 ;;
esac
if [ "$payload" != "opendaw_${to_version}_amd64.deb" ] ||
    [ "$(dpkg --print-architecture)" != amd64 ] ||
    [ "$(dpkg-query -W -f='${Status} ${Version} ${Architecture}' opendaw)" != "install ok installed $from_version amd64" ] ||
    [ "$(dpkg-deb -f "$baseline" Package)" != opendaw ] ||
    [ "$(dpkg-deb -f "$baseline" Version)" != "$from_version" ] ||
    [ "$(dpkg-deb -f "$baseline" Architecture)" != amd64 ]; then
    printf '%s\n' 'The installed OpenDAW version or rollback package does not match this update.' >&2
    exit 1
fi

umask 077
log=$(mktemp /var/log/opendaw-update.XXXXXXXX)
printf '%s\n' "Update log: $log"
restore()
{
    trap - INT TERM
    if [ "$(dpkg-query -W -f='${Status} ${Version}' opendaw 2>/dev/null || true)" = "install ok installed $from_version" ] &&
        [ ! -e /opt/opendaw/.opendaw-update ] &&
        (cd /opt/opendaw && sha256sum --quiet --strict -c SHA256SUMS.txt) >> "$log" 2>&1; then
        return
    fi
    printf '%s\n' "Restoring OpenDAW $from_version." | tee -a "$log"
    if dpkg -i "$baseline" >> "$log" 2>&1 &&
        [ "$(dpkg-query -W -f='${Status} ${Version}' opendaw 2>/dev/null || true)" = "install ok installed $from_version" ] &&
        [ ! -e /opt/opendaw/.opendaw-update ] &&
        (cd /opt/opendaw && sha256sum --quiet --strict -c SHA256SUMS.txt) >> "$log" 2>&1; then
        printf '%s\n' "OpenDAW $from_version restored." | tee -a "$log"
    else
        printf '%s\n' "Recovery needs attention. Inspect $log and reinstall $baseline." >&2
    fi
}
trap 'restore; exit 1' INT TERM
printf '%s\n' 'Installing the verified update. dpkg will list any OpenDAW processes and prompt before stopping them.'
if dpkg -i "$bundle/$payload" 2>&1 | tee -a "$log" &&
    [ "$(dpkg-query -W -f='${Status} ${Version}' opendaw)" = "install ok installed $to_version" ] &&
    (cd /opt/opendaw && sha256sum --check --strict SHA256SUMS.txt) >> "$log" 2>&1; then
    trap - INT TERM
    printf '%s\n' "OpenDAW $to_version installed." | tee -a "$log"
    if [ "${2:-}" = --start ]; then
        if [ -n "${SUDO_USER:-}" ] && [ "$SUDO_USER" != root ] &&
            { [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ]; } &&
            desktop_uid=$(id -u -- "$SUDO_USER"); then
            runuser -u "$SUDO_USER" -- env -u OPENDAW_PROFILE_DIRECTORY \
                XDG_RUNTIME_DIR="/run/user/$desktop_uid" /usr/bin/opendaw </dev/null >>"$log" 2>&1 &
        else
            printf '%s\n' 'OpenDAW is ready. Start it from the desktop session.'
        fi
    fi
else
    restore
    exit 1
fi
