#!/system/bin/sh
MODDIR=${0%/*}
. "$MODDIR/locale.sh" || exit 1
PATH=/data/adb/ksu/bin:$PATH
export PATH

driver_loaded() {
    grep -q '^fgetpriority ' /proc/modules
}

update_description() {
    if command -v ksud >/dev/null 2>&1 &&
        KSU_MODULE=hma_plus_plus ksud module config set --temp override.description "$1" >/dev/null 2>&1; then
        return 0
    fi

    tmp=$(mktemp "$MODDIR/.module.prop.XXXXXX") || return 1
    if awk -v description="$1" '/^description=/ {$0="description=" description; found=1}
        {print} END {if (!found) print "description=" description}' "$MODDIR/module.prop" > "$tmp" &&
        chmod 0644 "$tmp" && mv -f "$tmp" "$MODDIR/module.prop"; then
        return 0
    fi
    rm -f "$tmp"
    return 1
}

active() {
    [ -f "$MODDIR/module.prop" ] && [ ! -e "$MODDIR/disable" ] && [ ! -e "$MODDIR/remove" ]
}

if active && ! hma_standalone_installed && ! driver_loaded; then
    sh "$MODDIR/fgetpriority-service.sh"
fi

(
    waiting=0
    while active && [ "$(getprop sys.boot_completed)" != 1 ] && [ "$waiting" -lt 90 ]; do
        sleep 2
        waiting=$((waiting + 1))
    done

    previous=''
    while active; do
        count=$("$MODDIR/bin/hma-count" 2>/dev/null) || count=''
        case "$count" in
            ''|*[!0-9]*) description=$(hma_message 'HMA 隐藏应用数暂不可用' 'HMA hidden app count unavailable') ;;
            *) description=$(hma_message "HMA 已隐藏 ${count} 个应用" "HMA hidden apps: $count") ;;
        esac
        if hma_standalone_installed; then
            conflict=$(hma_message '与独立版 fgetpriority 冲突' 'Standalone fgetpriority conflict')
            description="$description · $conflict"
        elif ! driver_loaded; then
            load_status=$(hma_message '内核过滤未加载' 'Kernel filter not loaded')
            description="$description · $load_status"
        fi
        if [ "$description" != "$previous" ] && update_description "$description"; then
            previous=$description
        fi
        sleep 30
    done
) </dev/null >/dev/null 2>&1 &
