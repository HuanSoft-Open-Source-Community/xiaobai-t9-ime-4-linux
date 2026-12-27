#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 将 CMake 安装前缀（<app-root>/files）整理为 UOS /opt/apps 标准应用布局：
#   <app-root>/entries/applications/<appid>.{installer,settings,keyboard}.desktop
#   <app-root>/entries/icons/hicolor/scalable/apps/<appid>.{installer,settings,keyboard}.svg
# 三个桌面入口（installer/settings/keyboard）的 Exec 均改写为指向
# /opt/apps/<appid>/files/bin/ 下可执行文件的绝对路径：
#   - installer: /opt/apps/<appid>/files/bin/t9-installer
#   - settings:  /opt/apps/<appid>/files/bin/t9-settings
#   - keyboard:  /opt/apps/<appid>/files/bin/t9-onboard --layout xiaobai-t9 --size 380x413
# 其中 t9-onboard 是软键盘启动包装器（读取用户背景并在无需背景时回退到系统 onboard）。
# Icon 字段与 entries/icons 中的图标名一致。files/ 下的 XDG 副本保持安装原样
# （相对 Exec），安装树语义不变。
# 先校验全部入口再写入，避免错误输入留下半成品 entries。
#
# 用法：stage-apps-layout.sh <app-root> [<appid>]
#   <app-root> 末级目录名必须与 <appid> 一致（默认取目录名）；仅写入 <app-root>/entries。
# 依赖：bash、coreutils（install）、sed、grep。
set -euo pipefail

die() {
    printf 'stage-apps-layout: %s\n' "$*" >&2
    exit 1
}

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    printf '用法：%s <app-root> [<appid>]\n' "${0##*/}" >&2
    exit 2
fi

app_root=${1%/}
[ -n "$app_root" ] || die "应用根目录不能为空"
app_id=${2:-$(basename -- "$app_root")}
[ -n "$app_id" ] || die "应用标识不能为空"
case "$app_id" in
    */*|*[[:space:]]*) die "应用标识非法：$app_id" ;;
esac
[ "$(basename -- "$app_root")" = "$app_id" ] \
    || die "应用根目录末级（$(basename -- "$app_root")）必须与应用标识（$app_id）一致"

files_dir="$app_root/files"
[ -d "$files_dir" ] || die "缺少 CMake 安装前缀：$files_dir"
entries_apps="$app_root/entries/applications"
entries_icons="$app_root/entries/icons/hicolor/scalable/apps"

keyboard_exec="t9-onboard --layout xiaobai-t9 --size 380x413"

# 第一阶段：只读校验，任何入口不合法时都不创建或改写 entries/。
for component in installer settings keyboard; do
    if [ "$component" = keyboard ]; then
        binary="t9-onboard"
        relative_exec="$keyboard_exec"
    else
        binary="t9-$component"
        relative_exec="$binary"
    fi
    desktop_name="$app_id.$component.desktop"
    icon_name="$app_id.$component.svg"
    desktop_src="$files_dir/share/applications/$desktop_name"
    icon_src="$files_dir/share/icons/hicolor/scalable/apps/$icon_name"
    exec_target="/opt/apps/$app_id/files/bin/$relative_exec"

    [ -f "$desktop_src" ] || die "缺少桌面入口：$desktop_src"
    [ -s "$desktop_src" ] || die "桌面入口为空：$desktop_src"
    [ -f "$icon_src" ] || die "缺少应用图标：$icon_src"
    [ -s "$icon_src" ] || die "应用图标为空：$icon_src"
    [ -x "$files_dir/bin/$binary" ] || die "缺少可执行文件：$files_dir/bin/$binary"

    exec_lines=$(grep -c '^Exec=' "$desktop_src" || true)
    [ "$exec_lines" -eq 1 ] || die "$desktop_src 必须恰好包含一行 Exec=（当前 $exec_lines 行）"
    # 只接受 CMake 安装出的相对 Exec 或已改写的绝对 Exec，避免覆盖未知内容。
    if ! grep -qx "Exec=$relative_exec" "$desktop_src" \
        && ! grep -qx "Exec=$exec_target" "$desktop_src"; then
        die "$desktop_src 的 Exec 必须为 $relative_exec 或 $exec_target"
    fi
    grep -qx "Icon=$app_id.$component" "$desktop_src" \
        || die "$desktop_src 的 Icon 必须为 $app_id.$component"
    grep -qx "X-Deepin-AppID=$app_id" "$desktop_src" \
        || die "$desktop_src 的 X-Deepin-AppID 必须为 $app_id"
done

# 第二阶段：写入 entries/。
install -d -m 0755 "$entries_apps" "$entries_icons"
for component in installer settings keyboard; do
    desktop_name="$app_id.$component.desktop"
    icon_name="$app_id.$component.svg"
    desktop_src="$files_dir/share/applications/$desktop_name"
    icon_src="$files_dir/share/icons/hicolor/scalable/apps/$icon_name"
    desktop_dst="$entries_apps/$desktop_name"
    icon_dst="$entries_icons/$icon_name"

    install -m 0644 "$desktop_src" "$desktop_dst"
    if [ "$component" = keyboard ]; then
        binary="t9-onboard"
        relative_exec="$keyboard_exec"
    else
        binary="t9-$component"
        relative_exec="$binary"
    fi
    exec_target="/opt/apps/$app_id/files/bin/$relative_exec"
    sed -i "s|^Exec=.*$|Exec=$exec_target|" "$desktop_dst"
    chmod 0644 "$desktop_dst"
    grep -qx "Exec=$exec_target" "$desktop_dst" \
        || die "改写桌面入口失败：$desktop_dst"
    printf 'stage-apps-layout: %s -> %s\n' "$desktop_name" "$exec_target"
    install -m 0644 "$icon_src" "$icon_dst"
    chmod 0644 "$icon_dst"
    [ -s "$icon_dst" ] || die "图标复制失败：$icon_dst"
done
