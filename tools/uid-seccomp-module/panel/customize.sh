#!/system/bin/sh
. "$MODPATH/locale.sh" || abort 'Unable to load language resources'
[ "$ARCH" = arm64 ] || abort "$(hma_message '需要 arm64 设备' 'An arm64 device is required')"
[ "$API" -ge 33 ] || abort "$(hma_message '需要 Android 13 或以上版本' 'Android 13 or later is required')"
if hma_standalone_installed; then
    abort "$(hma_message '已检测到独立版 fgetpriority，请卸载并重启后再安装 HMA++。' 'Uninstall standalone fgetpriority and reboot before installing HMA++.')"
fi
sh "$MODPATH/verify.sh" "$MODPATH" || abort "$(hma_message '模块文件校验失败' 'Module file verification failed')"

# The upstream installer expects the prebuilt drivers under "$MODPATH/ko".
. "$MODPATH/fgetpriority-customize.sh"
[ -f "$MODPATH/ko/fgetpriority.ko" ] ||
    abort "$(hma_message '安装包没有适合当前内核的 fgetpriority 驱动' 'No fgetpriority driver for this kernel is included')"
unset MODULE_HOT_INSTALL_REQUEST MODULE_HOT_RUN_SCRIPT
set_perm "$MODPATH/bin/hma-count" 0 0 0755
ui_print "$(hma_message '重启后在模块信息中查看 HMA 隐藏应用数。' 'Restart and open module information to view the HMA hidden-app count.')"
