#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 构建小白 T9 Debian 安装包（/opt/apps/<appid> 布局），支持两种依赖策略：
#   --no-bundle-deps（默认）：依赖系统提供 Qt/DTK 等运行库，debian/control 保留 shlibs 依赖；
#   --bundle-deps：将运行期依赖库复制到 /opt/apps/<appid>/files/lib，并将 Qt5/Qt6
#                  平台/图像/图标/DTK 样式插件（含 styles/libchameleon.so）复制到
#                  files/plugins（含 bin/qt.conf），供 KOS V10/V11
#                  等依赖不完整或版本不一致的系统使用（KOS 自带 fcitx 与图形驱动，不打包它们）。
# 适用于 UOS 20 / KOS V10（Qt5/DTK5）与 Deepin 25 / KOS V11 / OpenKylin（Qt6/DTK6）：
# 同一脚本在两条主线分支均可用，通过 --qt/--dtk 选择对应工具链。
#
# 用法：build-deb.sh [选项]
set -euo pipefail

die() {
    printf 'build-deb.sh: %s\n' "$*" >&2
    exit 1
}

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "${script_dir}/.." && pwd)"
repo_root="$(cd -- "${source_dir}/.." && pwd)"
changelog="$repo_root/debian/changelog"
control="$repo_root/debian/control"
rules="$repo_root/debian/rules"

bundle_deps=0
qt_major=AUTO
dtk_major=AUTO
jobs=""
output_dir="$repo_root/dist"
rime_runtime_dir=""
skip_rime_runtime=0
dry_run=0

usage() {
    cat <<'EOF'
用法：linux/scripts/build-deb.sh [选项]

选项：
  --bundle-deps            将运行期依赖库打包到 /opt/apps/<appid>/files/lib
                           （KOS V10/V11 等依赖不全/版本不一致环境；不包含 fcitx 库）
  --no-bundle-deps         不打包依赖库，使用系统 Qt/DTK 等依赖（默认）
  --with-deps              等价于 --bundle-deps
  --without-deps           等价于 --no-bundle-deps
  --qt <auto|5|6>          Qt 主版本（默认 auto：由 CMake 自动检测）
  --dtk <auto|5|6>         DTK 主版本（默认 auto：跟随 Qt）
  --jobs <N>               并行构建任务数（传给 DEB_BUILD_OPTIONS=parallel=N）
  --output-dir <目录>      .deb 输出目录（默认 <仓库根>/dist）
  --rime-runtime-dir <目录> 随包 Rime Lua 运行库目录（默认自动使用 .tmp/rime-lua）
  --no-rime-runtime        显式不随包 Rime Lua 运行库（默认要求随包，缺失时拒绝构建）
  --dry-run                仅打印构建配置与预期产物，不执行构建
  -h, --help               显示此帮助

示例：
  linux/scripts/build-deb.sh --no-bundle-deps
  linux/scripts/build-deb.sh --bundle-deps --qt 5 --dtk 5
  linux/scripts/build-deb.sh --bundle-deps --qt 6 --dtk 6
  linux/scripts/build-deb.sh --bundle-deps --dry-run

说明：
  - 实际构建调用 dpkg-buildpackage -us -uc -b；需要 debhelper、dpkg-dev 与对应 Qt/DTK 开发包。
  - 依赖打包步骤使用 ldd 收集 ELF 可执行文件与 Qt 插件的传递依赖，跳过 glibc 核心库、
    动态加载器、GCC C++ 运行库、fcitx 库与 GPU/GL 驱动栈；随包库位于 files/lib，
    Qt 平台/图像/图标/DTK 样式插件位于 files/plugins（配套 bin/qt.conf），二进制通过
    RPATH=$ORIGIN/../lib 与随包插件优先加载。
  - --bundle-deps 会同时从 deb 的 shlibs:Depends 中移除已随包复制的库所属包依赖；
    libc6 等基线依赖仍保留。
  - 启用翻译目录时需提供可用的 lrelease（qt6-l10n-tools 或 qttools5-dev-tools）。
  - fcitx4 / UOS 基线默认随包 Rime Lua 运行库：自动使用 .tmp/rime-lua（manifest.json 校验通过
    后安装到 files/lib/t9linux/rime-lua）；若未构建会拒绝实际打包，可先运行
    bash linux/vendor/rime-lua/build-rime-lua.sh，或用 --rime-runtime-dir 指定目录。
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --bundle-deps|--bundle|--with-deps)
            bundle_deps=1; shift ;;
        --no-bundle-deps|--no-bundle|--without-deps)
            bundle_deps=0; shift ;;
        --qt)
            [[ $# -ge 2 ]] || die "--qt 需要参数"
            qt_major="$2"; shift 2 ;;
        --dtk)
            [[ $# -ge 2 ]] || die "--dtk 需要参数"
            dtk_major="$2"; shift 2 ;;
        --jobs)
            [[ $# -ge 2 ]] || die "--jobs 需要参数"
            jobs="$2"; shift 2 ;;
        --output-dir)
            [[ $# -ge 2 ]] || die "--output-dir 需要参数"
            output_dir="$2"; shift 2 ;;
        --rime-runtime-dir)
            [[ $# -ge 2 ]] || die "--rime-runtime-dir 需要参数"
            rime_runtime_dir="$2"; shift 2 ;;
        --no-rime-runtime)
            skip_rime_runtime=1; shift ;;
        --dry-run)
            dry_run=1; shift ;;
        -h|--help)
            usage; exit 0 ;;
        *)
            die "未知选项：$1（使用 --help 查看帮助）" ;;
    esac
done

case "$qt_major" in AUTO|5|6) ;; *) die "--qt 仅支持 auto、5、6：$qt_major" ;; esac
case "$dtk_major" in AUTO|5|6) ;; *) die "--dtk 仅支持 auto、5、6：$dtk_major" ;; esac
if [ -n "$jobs" ]; then
    case "$jobs" in
        *[!0-9]*|0) die "--jobs 必须为正整数：$jobs" ;;
    esac
fi
if [ -n "$qt_major" ] && [ -n "$dtk_major" ] && [ "$qt_major" != "AUTO" ] \
    && [ "$dtk_major" != "AUTO" ] && [ "$qt_major" != "$dtk_major" ]; then
    die "Qt 与 DTK 主版本必须一致（禁止混用）：--qt $qt_major --dtk $dtk_major"
fi

[ -f "$changelog" ] || die "未找到 debian/changelog：$changelog"
[ -f "$control" ] || die "未找到 debian/control：$control"
[ -x "$rules" ] || die "debian/rules 不存在或不可执行：$rules"

package_name=$(sed -n '1s/^\([^ ]*\) (.*/\1/p' "$changelog")
[ -n "$package_name" ] || package_name=$(sed -n 's/^Source:[[:space:]]*//p' "$control" | head -n 1)
[ -n "$package_name" ] || die "无法解析包名"
package_version=$(sed -n '1s/^[^ ]* (\([^)]*\)).*/\1/p' "$changelog")
[ -n "$package_version" ] || die "无法解析 debian/changelog 版本"

resolve_path() {
    if command -v realpath >/dev/null 2>&1; then
        realpath -m -- "$1"
    else
        (cd -- "$(dirname -- "$1")" 2>/dev/null && printf '%s/%s\n' "$(pwd)" "$(basename -- "$1")") \
            || printf '%s\n' "$1"
    fi
}
output_dir=$(resolve_path "$output_dir")
if [ "$skip_rime_runtime" -eq 0 ]; then
    if [ -n "$rime_runtime_dir" ]; then
        rime_runtime_dir=$(resolve_path "$rime_runtime_dir")
    elif [ -n "${T9_RIME_RUNTIME_DIR:-}" ]; then
        rime_runtime_dir=$(resolve_path "${T9_RIME_RUNTIME_DIR}")
    elif [ -f "$repo_root/.tmp/rime-lua/manifest.json" ]; then
        rime_runtime_dir="$repo_root/.tmp/rime-lua"
    fi
fi

print_plan() {
    printf '配置：包=%s 版本=%s Qt=%s DTK=%s 打包依赖=%s\n' \
        "$package_name" "$package_version" "$qt_major" "$dtk_major" "$bundle_deps"
    printf 'T9_BUNDLE_DEPS=%s\n' "$bundle_deps"
    printf 'T9_QT_MAJOR=%s\n' "$qt_major"
    printf 'T9_DTK_MAJOR=%s\n' "$dtk_major"
    if [ -n "$jobs" ]; then
        printf 'DEB_BUILD_OPTIONS=%s\n' "${DEB_BUILD_OPTIONS:+$DEB_BUILD_OPTIONS }parallel=$jobs"
    fi
    printf '输出目录：%s\n' "$output_dir"
    if [ "$skip_rime_runtime" -eq 1 ]; then
        printf 'Rime Lua 运行库：不随包（--no-rime-runtime）\n'
    elif [ -n "$rime_runtime_dir" ] && [ -f "$rime_runtime_dir/manifest.json" ]; then
        printf 'Rime Lua 运行库：%s\n' "$rime_runtime_dir"
    elif [ -n "$rime_runtime_dir" ]; then
        printf 'Rime Lua 运行库：%s（缺少 manifest.json）\n' "$rime_runtime_dir"
    else
        printf 'Rime Lua 运行库：未找到（实际构建前需运行 build-rime-lua.sh 或指定 --rime-runtime-dir/--no-rime-runtime）\n'
    fi
}

if [ "$dry_run" -eq 1 ]; then
    print_plan
    if command -v dpkg-architecture >/dev/null 2>&1; then
        host_arch=$(dpkg-architecture -qDEB_HOST_ARCH)
    elif command -v dpkg >/dev/null 2>&1; then
        host_arch=$(dpkg --print-architecture)
    else
        host_arch='<arch>'
    fi
    printf '预期产物：%s/%s_%s_%s.deb\n' "$output_dir" "$package_name" "$package_version" "$host_arch"
    printf '命令：dpkg-buildpackage -us -uc -b\n'
    exit 0
fi

for tool in dpkg-buildpackage; do
    command -v "$tool" >/dev/null 2>&1 || die "未找到构建工具：$tool（请安装 dpkg-dev/debhelper）"
done
if command -v dpkg-architecture >/dev/null 2>&1; then
    host_arch=$(dpkg-architecture -qDEB_HOST_ARCH)
elif command -v dpkg >/dev/null 2>&1; then
    host_arch=$(dpkg --print-architecture)
else
    die "未找到 dpkg-architecture/dpkg，无法确定目标架构"
fi

if [ "$bundle_deps" -eq 1 ]; then
    for helper in "$source_dir/scripts/bundle-app-deps.sh" "$source_dir/scripts/filter-bundled-shlibdeps.sh"; do
        [ -x "$helper" ] || die "缺少可执行的依赖打包脚本：$helper"
    done
    command -v ldd >/dev/null 2>&1 || die "启用 --bundle-deps 需要 ldd（libc-bin）"
fi

export T9_BUNDLE_DEPS="$bundle_deps"
export T9_QT_MAJOR="$qt_major"
export T9_DTK_MAJOR="$dtk_major"
if [ "$skip_rime_runtime" -eq 1 ]; then
    # CMake 对空值会回落到仓库 .tmp/rime-lua；使用不存在目录显式关闭随包运行库安装。
    export T9_RIME_RUNTIME_DIR="/nonexistent-t9-rime-runtime"
elif [ -n "$rime_runtime_dir" ] && [ -f "$rime_runtime_dir/manifest.json" ]; then
    export T9_RIME_RUNTIME_DIR="$rime_runtime_dir"
else
    die "缺少随包 Rime Lua 运行库：${rime_runtime_dir:-<默认 .tmp/rime-lua 不存在>}（需 manifest.json）；请先运行 bash linux/vendor/rime-lua/build-rime-lua.sh，或使用 --rime-runtime-dir 指定已构建目录，或 --no-rime-runtime 显式跳过"
fi
if [ -n "$jobs" ]; then
    export DEB_BUILD_OPTIONS="${DEB_BUILD_OPTIONS:+$DEB_BUILD_OPTIONS }parallel=$jobs"
fi

print_plan
parent_dir=$(dirname -- "$repo_root")
deb_name="${package_name}_${package_version}_${host_arch}.deb"
deb_source="$parent_dir/$deb_name"

(
    cd -- "$repo_root"
    dpkg-buildpackage -us -uc -b
)

[ -f "$deb_source" ] || die "构建完成后未找到产物：$deb_source"
mkdir -p "$output_dir"
install -m 0644 "$deb_source" "$output_dir/$deb_name"
rm -f "$deb_source"
for suffix in .changes .buildinfo; do
    sidecar="$parent_dir/${package_name}_${package_version}_${host_arch}$suffix"
    if [ -f "$sidecar" ]; then
        install -m 0644 "$sidecar" "$output_dir/$(basename -- "$sidecar")"
        rm -f "$sidecar"
    fi
done
printf '生成：%s\n' "$output_dir/$deb_name"
