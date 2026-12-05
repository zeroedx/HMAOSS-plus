#!/system/bin/sh
MODDIR=${0%/*}
. "$MODDIR/locale.sh" || exit 1
if [ "$KSU_LATE_LOAD" = 1 ] && ! hma_standalone_installed && grep -q '^fgetpriority ' /proc/modules; then
    rmmod fgetpriority >/dev/null 2>&1
fi
