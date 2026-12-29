#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 在启用依赖打包的 deb 构建中，从 debian/<pkg>.substvars 的 shlibs:Depends
# 移除已经随包放入 /opt/apps/<appid>/files/lib 的库所属软件包，避免 KOS V10 等
# 缺少对应系统包/版本不一致时 dpkg 因 Depends 无法满足而拒绝安装。
# 仍保留 libc6 等未随包复制的基线依赖。
#
# 用法：filter-bundled-shlibdeps.sh <substvars> <bundled-libs.manifest>
# 环境变量：
#   T9_DPKG  覆盖 dpkg 可执行文件（测试用）
set -euo pipefail

die() {
    printf 'filter-bundled-shlibdeps: %s\n' "$*" >&2
    exit 1
}

if [ "$#" -ne 2 ]; then
    printf '用法：%s <substvars> <bundled-libs.manifest>\n' "${0##*/}" >&2
    exit 2
fi

substvars=$1
manifest=$2
[ -f "$substvars" ] || die "缺少 substvars 文件：$substvars"
[ -f "$manifest" ] || die "缺少依赖库清单：$manifest"

dpkg_bin=${T9_DPKG:-dpkg}
declare -A bundled_packages=()

while IFS=$'\t' read -r soname source_path _rest; do
    [ -n "$soname" ] || continue
    case "$soname" in
        \#*) continue ;;
    esac
    [ -n "$source_path" ] || continue
    while IFS= read -r owned; do
        [ -n "$owned" ] || continue
        package=${owned%%:*}
        package=${package%% *}
        [ -n "$package" ] || continue
        bundled_packages["$package"]=1
    done < <("$dpkg_bin" -S "$source_path" 2>/dev/null || true)
done < "$manifest"

tmp_file=$(mktemp "${substvars}.XXXXXX")
trap 'rm -f "$tmp_file"' EXIT

while IFS= read -r line || [ -n "$line" ]; do
    case "$line" in
        shlibs:Depends=*)
            deps=${line#shlibs:Depends=}
            IFS=',' read -r -a items <<< "$deps"
            kept=()
            for item in "${items[@]}"; do
                token=${item#"${item%%[![:space:]]*}"}
                token=${token%"${token##*[![:space:]]}"}
                [ -n "$token" ] || continue
                package=${token%% *}
                package=${package%%:*}
                if [ -z "${bundled_packages[$package]+x}" ]; then
                    kept+=("$token")
                fi
            done
            filtered=""
            for i in "${!kept[@]}"; do
                if [ "$i" -gt 0 ]; then
                    filtered+=", "
                fi
                filtered+="${kept[$i]}"
            done
            printf 'shlibs:Depends=%s\n' "$filtered"
            ;;
        *)
            printf '%s\n' "$line"
            ;;
    esac
done < "$substvars" > "$tmp_file"

cat "$tmp_file" > "$substvars"
chmod 0644 "$substvars"
printf 'filter-bundled-shlibdeps: updated %s\n' "$substvars"
