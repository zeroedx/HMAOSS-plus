#!/system/bin/sh
# Use the device's primary language for module status and installation messages.
case "${HMA_LANG:-}" in
    zh|en) ;;
    *)
        hma_locale=$(getprop persist.sys.locale 2>/dev/null || true)
        [ -n "$hma_locale" ] || hma_locale=$(getprop persist.sys.language 2>/dev/null || true)
        [ -n "$hma_locale" ] || hma_locale=$(getprop ro.product.locale 2>/dev/null || true)
        case "$hma_locale" in zh|zh-*|zh_*) HMA_LANG=zh;; *) HMA_LANG=en;; esac
        ;;
esac
export HMA_LANG
hma_message() {
    if [ "$HMA_LANG" = zh ]; then printf '%s\n' "$1"; else printf '%s\n' "$2"; fi
}

hma_standalone_installed() {
    [ -f /data/adb/modules/fgetpriority/module.prop ] ||
        [ -f /data/adb/modules_update/fgetpriority/module.prop ]
}
