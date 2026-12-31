#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 将应用的运行期共享库与 Qt 插件打包到 /opt/apps/<appid>/files 下：
#   - 扫描 files/bin 下的 ELF 可执行文件（跳过 t9-onboard 等脚本）；
#   - 通过 ldd 解析完整传递依赖，排除 glibc 核心运行库、动态加载器、GCC C++ 运行库、
#     fcitx 库与 GPU/GL 驱动栈库（KOS 自带这些基线库，主要打包 Qt/DTK 生态库）；
#   - 从构建机 Qt 插件目录复制平台插件（xcb/offscreen/dxcb）、DTK Chameleon Qt 样式插件
#     （styles/libchameleon.so，属于 DTK 生态 dde-qtintegration，为麒麟等不含 DTK Qt 主题的
#     系统显示标准 DTK 界面）、SVG 图像/图标插件、平台主题与 xcb GL 集成插件到
#     files/plugins，并生成 bin/qt.conf；若构建机缺少 styles/libchameleon.so（非 UOS/Deepin
#     发行版），回退到仓库内 linux/vendor/dtk-theme/qt<主版本>/styles/libchameleon.so
#     （Qt5/Qt6 ABI 不通用）；
#   - 复制共享库到 <app-root>/files/lib/<soname>，并以 <soname>\t<源路径> 记录清单；
#   - 二进制通过 INSTALL_RPATH=$ORIGIN/../lib 优先加载随包依赖。
# 适用于 KOS V10/V11 等系统依赖不完整或版本不一致的发行版；可选步骤，不影响默认构建。
#
# 用法：bundle-app-deps.sh <app-root> [<appid>]
# 环境变量：
#   T9_LDD                       覆盖 ldd 可执行文件（测试或交叉环境）
#   T9_QT_PLUGIN_DIR             覆盖 Qt 插件根目录（默认按 Qt 主版本自动探测）
#   T9_DTK_THEME_DIR             覆盖仓库内 DTK 样式插件目录（默认 linux/vendor/dtk-theme/qt<主版本>）
#   T9_BUNDLE_EXTRA_SKIP_REGEX   额外排除的 soname 正则（扩展默认排除列表）
# 依赖：bash、coreutils（head/od/tr/install/readlink/basename）、ldd。
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
repo_root="$(cd -- "${script_dir}/../.." && pwd)"

die() {
    printf 'bundle-app-deps: %s\n' "$*" >&2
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
bin_dir="$files_dir/bin"
lib_dir="$files_dir/lib"
plugins_dir="$files_dir/plugins"
manifest_path="$lib_dir/t9linux/bundled-libs.manifest"
[ -d "$bin_dir" ] || die "缺少可执行文件目录：$bin_dir"

ldd_bin=${T9_LDD:-ldd}
if [[ "$ldd_bin" == */* ]]; then
    [ -x "$ldd_bin" ] || die "T9_LDD 不可执行：$ldd_bin"
else
    command -v "$ldd_bin" >/dev/null 2>&1 || die "未找到 ldd：$ldd_bin"
fi

# 这些库来自目标系统基线，随包复制会与系统动态加载器/glibc 冲突。
# KOS 自带 fcitx，不随包复制 fcitx 库。
default_skip_regex='^(linux-vdso\.so|linux-gate\.so|ld-linux[^[:space:]]*\.so|ld-musl-[^[:space:]]*\.so|libc\.so\.|libm\.so\.|libpthread\.so\.|libdl\.so\.|librt\.so\.|libresolv\.so\.|libutil\.so\.|libnsl\.so\.|libanl\.so\.|libBrokenLocale\.so\.|libthread_db\.so\.|libmvec\.so\.|libstdc\+\+\.so\.|libgcc_s\.so\.|libgomp\.so\.|libatomic\.so\.|libquadmath\.so\.|libitm\.so\.|lib[Ff]citx[^[:space:]]*\.so.*|libGL\.so\.|libGLX\.so\.|libGLdispatch\.so\.|libOpenGL\.so\.|libEGL\.so\.|libGLESv[12][^[:space:]]*\.so.*|libdrm\.so\.|libdrm_[^[:space:]]*\.so.*|libgbm\.so\.|libglapi\.so\.|libvulkan\.so\.*)'
extra_skip_regex=${T9_BUNDLE_EXTRA_SKIP_REGEX:-}

is_elf() {
    local magic
    magic=$(head -c 4 -- "$1" 2>/dev/null | od -An -tx1 | tr -d ' \n') || return 1
    [ "$magic" = "7f454c46" ]
}

binaries=()
shopt -s nullglob
for candidate in "$bin_dir"/t9-*; do
    [ -f "$candidate" ] || continue
    [ -x "$candidate" ] || continue
    if is_elf "$candidate"; then
        binaries+=("$candidate")
    fi
done
shopt -u nullglob
[ "${#binaries[@]}" -gt 0 ] || die "未在 $bin_dir 找到可打包依赖的 ELF 可执行文件"

declare -A seen=()
sonames=()
sources=()
missing=()
qt_major=""

collect_file_deps() {
    local file=$1
    local context=$2
    local ldd_output line soname resolved
    if ! ldd_output=$("$ldd_bin" "$file" 2>&1); then
        printf '%s\n' "$ldd_output" >&2
        die "ldd 执行失败：$context"
    fi
    while IFS= read -r line; do
        line="${line%$'\r'}"
        if [ -z "$qt_major" ]; then
            case "$line" in
                *libQt5Core.so*) qt_major=5 ;;
                *libQt6Core.so*) qt_major=6 ;;
            esac
        fi
        if [[ "$line" =~ ^[[:space:]]*([^[:space:]]+)[[:space:]]+=\>[[:space:]]+not[[:space:]]+found ]]; then
            missing+=("${BASH_REMATCH[1]}（$context）")
            continue
        fi
        soname=""
        resolved=""
        if [[ "$line" =~ ^[[:space:]]*([^[:space:]]+)[[:space:]]+=\>[[:space:]]+(/[^[:space:]]+) ]]; then
            soname="${BASH_REMATCH[1]}"
            resolved="${BASH_REMATCH[2]}"
        elif [[ "$line" =~ ^[[:space:]]*(/[^[:space:]]+)[[:space:]]+\(0x ]]; then
            resolved="${BASH_REMATCH[1]}"
            soname=$(basename -- "$resolved")
        else
            continue
        fi
        if [[ "$soname" =~ $default_skip_regex ]]; then
            continue
        fi
        if [ -n "$extra_skip_regex" ] && [[ "$soname" =~ $extra_skip_regex ]]; then
            continue
        fi
        case "$resolved" in
            "$app_root"/*) continue ;;
        esac
        [ -f "$resolved" ] || die "ldd 返回的依赖库不存在：$resolved（$context）"
        if [ -z "${seen[$soname]+x}" ]; then
            seen["$soname"]=1
            sonames+=("$soname")
            sources+=("$resolved")
        fi
    done <<< "$ldd_output"
}

for binary in "${binaries[@]}"; do
    collect_file_deps "$binary" "$binary"
done
if [ "${#missing[@]}" -gt 0 ]; then
    die "以下依赖库未解析到（无法打包）：$(IFS='、'; printf '%s' "${missing[*]}")"
fi

find_qt_plugins_root() {
    local major=$1
    local candidate
    if [ -n "${T9_QT_PLUGIN_DIR:-}" ]; then
        if [ -d "$T9_QT_PLUGIN_DIR" ] && [ -f "$T9_QT_PLUGIN_DIR/platforms/libqxcb.so" ]; then
            printf '%s\n' "$T9_QT_PLUGIN_DIR"
            return 0
        fi
        die "T9_QT_PLUGIN_DIR 无效或不含 platforms/libqxcb.so：$T9_QT_PLUGIN_DIR"
    fi
    for candidate in \
        /usr/lib/qt"${major}"/bin/qmake \
        /usr/lib/qt"${major}"/bin/qmake6 \
        "/usr/bin/qmake-qt${major}" \
        "/usr/bin/qmake${major}"; do
        [ -x "$candidate" ] || continue
        local queried
        queried=$("$candidate" -query QT_INSTALL_PLUGINS 2>/dev/null || true)
        if [ -n "$queried" ] && [ -f "$queried/platforms/libqxcb.so" ]; then
            printf '%s\n' "$queried"
            return 0
        fi
    done
    for candidate in \
        /usr/lib/*/qt"${major}"/plugins \
        /usr/lib/qt"${major}"/plugins \
        /usr/lib64/qt"${major}"/plugins; do
        if [ -d "$candidate" ] && [ -f "$candidate/platforms/libqxcb.so" ]; then
            printf '%s\n' "$candidate"
            return 0
        fi
    done
    return 1
}

plugin_sources=()
plugin_rel_paths=()
dtk_theme_dir=${T9_DTK_THEME_DIR:-"$repo_root/linux/vendor/dtk-theme/qt${qt_major}"}
add_plugin_file() {
    local rel=$1
    local src="$qt_plugins_root/$rel"
    if [ "$rel" = "styles/libchameleon.so" ]; then
        if [ -n "${T9_DTK_THEME_DIR:-}" ]; then
            src="$T9_DTK_THEME_DIR/$rel"
            [ -f "$src" ] || die "T9_DTK_THEME_DIR 缺少 DTK Chameleon Qt 样式插件：$src"
        elif [ -f "$dtk_theme_dir/$rel" ]; then
            src="$dtk_theme_dir/$rel"
        fi
    fi
    [ -f "$src" ] || return 0
    plugin_rel_paths+=("$rel")
    plugin_sources+=("$src")
}

if [ -z "$qt_major" ]; then
    die "未从 ELF 可执行文件的依赖中识别到 Qt5/Qt6 运行库，无法确定 Qt 插件目录"
fi
qt_plugins_root=$(find_qt_plugins_root "$qt_major") \
    || die "未找到 Qt${qt_major} 平台插件目录（需包含 platforms/libqxcb.so；可用 T9_QT_PLUGIN_DIR 指定）"

for rel in \
    platforms/libqxcb.so \
    platforms/libqoffscreen.so \
    platforms/libqminimal.so \
    platforms/libdxcb.so \
    platformthemes/libqdeepin.so \
    styles/libchameleon.so \
    imageformats/libqsvg.so \
    imageformats/libdsvg.so \
    imageformats/libdci.so \
    imageformats/libqgif.so \
    imageformats/libqico.so \
    imageformats/libqjpeg.so \
    imageformats/libqtiff.so \
    imageformats/libqwebp.so \
    iconengines/libqsvgicon.so \
    iconengines/libdsvgicon.so \
    iconengines/libdtkbuiltin.so \
    iconengines/libdtkdciicon.so \
    iconengines/libdtkiconproxy.so \
    iconengines/libdicon.so \
    xcbglintegrations/libqxcb-glx-integration.so \
    xcbglintegrations/libqxcb-egl-integration.so; do
    add_plugin_file "$rel"
done
if [[ " ${plugin_rel_paths[*]} " != *" styles/libchameleon.so "* ]]; then
    die "未找到 DTK Chameleon Qt 样式插件 styles/libchameleon.so（系统 Qt${qt_major} 插件目录：${qt_plugins_root}；仓库回退：${dtk_theme_dir}/styles/libchameleon.so）"
fi
# Qt 版本自带的其余 iconengines 插件也一并复制（体积小且与图标主题直接相关）。
shopt -s nullglob
for src in "$qt_plugins_root"/iconengines/*.so; do
    rel="iconengines/$(basename -- "$src")"
    if [[ " ${plugin_rel_paths[*]} " != *" $rel "* ]]; then
        add_plugin_file "$rel"
    fi
done
shopt -u nullglob
[ "${#plugin_sources[@]}" -gt 0 ] \
    || die "Qt 插件目录中未找到可打包插件：$qt_plugins_root"

for i in "${!plugin_sources[@]}"; do
    collect_file_deps "${plugin_sources[$i]}" "${plugin_rel_paths[$i]}"
done

if [ "${#missing[@]}" -gt 0 ]; then
    die "以下依赖库未解析到（无法打包）：$(IFS='、'; printf '%s' "${missing[*]}")"
fi
[ "${#sonames[@]}" -gt 0 ] || die "未解析到需要打包的依赖库"

install -d -m 0755 "$lib_dir" "$(dirname -- "$manifest_path")" "$plugins_dir" "$bin_dir"
for i in "${!sonames[@]}"; do
    soname=${sonames[$i]}
    source_path=${sources[$i]}
    resolved_source=$(readlink -f -- "$source_path" 2>/dev/null || printf '%s' "$source_path")
    [ -f "$resolved_source" ] || die "依赖库源文件不存在：$source_path"
    install -m 0755 "$resolved_source" "$lib_dir/$soname"
done
for i in "${!plugin_sources[@]}"; do
    rel=${plugin_rel_paths[$i]}
    dest="$plugins_dir/$rel"
    install -d -m 0755 "$(dirname -- "$dest")"
    install -m 0755 "${plugin_sources[$i]}" "$dest"
done
cat > "$bin_dir/qt.conf" <<'EOF'
[Paths]
Prefix = ..
Plugins = plugins
EOF
chmod 0644 "$bin_dir/qt.conf"

{
    printf '# Bundled runtime libraries for %s\n' "$app_id"
    printf '# soname\tsource-path\n'
    for i in "${!sonames[@]}"; do
        printf '%s\t%s\n' "${sonames[$i]}" "${sources[$i]}"
    done
} > "$manifest_path"

printf 'bundle-app-deps: bundled %d libraries and %d Qt plugins into %s\n' \
    "${#sonames[@]}" "${#plugin_sources[@]}" "$files_dir"
