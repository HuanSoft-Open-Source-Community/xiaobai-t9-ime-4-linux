#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 构建 UOS 20（fcitx4 + librime 1.4.0）兼容的随包 Rime Lua 运行库：
#   - librime 1.4.0 合入 librime-lua d284336（Lua 5.3.6 内置），生成 librime.so.1.4.0；
#   - fcitx-rime 0.3.2 链接上述 librime（RUNPATH=$ORIGIN），生成 fcitx-rime.so；
#   - 输出到仓库根目录 .tmp/rime-lua：fcitx-rime.so、librime.so.1.4.0、librime.so.1（软链）与 manifest.json。
# 二进制产物不纳入源码仓库，按需生成到 .tmp。
#
# 需要：UOS 20 / Debian 系 fcitx4 开发包（fcitx-libs-dev）、libboost-{filesystem,regex,system,locale}-dev、
# libglog-dev、libyaml-cpp-dev、libleveldb-dev、libmarisa-dev、libopencc-dev、libgflags-dev、
# liblua5.3-dev、ninja-build、cmake、pkg-config、curl、patchelf。
# 用法：bash build-rime-lua.sh [--output <目录>] [--work <目录>]
#   默认 --output <仓库根>/.tmp/rime-lua，--work <仓库根>/.tmp/rime-lua-build
set -euo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
OUTPUT="$ROOT/.tmp/rime-lua"
WORK="$ROOT/.tmp/rime-lua-build"

usage() {
    cat <<'EOF'
用法：build-rime-lua.sh [--output <目录>] [--work <目录>]

  --output <目录>  运行库输出目录（默认 <仓库根>/.tmp/rime-lua）
  --work <目录>    源码下载与构建目录（默认 <仓库根>/.tmp/rime-lua-build）
  -h, --help       显示此帮助
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --output)
            [[ $# -ge 2 ]] || { echo "build-rime-lua.sh: --output 需要参数" >&2; exit 1; }
            OUTPUT="$2"; shift 2 ;;
        --work)
            [[ $# -ge 2 ]] || { echo "build-rime-lua.sh: --work 需要参数" >&2; exit 1; }
            WORK="$2"; shift 2 ;;
        -h|--help)
            usage; exit 0 ;;
        *)
            echo "build-rime-lua.sh: 未知选项：$1（使用 --help 查看帮助）" >&2
            exit 1 ;;
    esac
done

OUTPUT=$(realpath -m -- "$OUTPUT")
WORK=$(realpath -m -- "$WORK")
STAGE="$WORK/stage"
mkdir -p "$WORK/src" "$WORK/logs" "$STAGE" "$OUTPUT"
cd "$WORK/src"

fetch() {
    local url=$1 out=$2
    if [ ! -s "$out" ]; then
        curl -fSL --retry 2 -o "$out" "$url"
    fi
}

fetch "https://api.github.com/repos/rime/librime/tarball/1.4.0" librime-1.4.0.tar.gz
fetch "https://api.github.com/repos/hchunhui/librime-lua/tarball/d284336635330c2cba499d4ece7445cfd4928370" librime-lua.tar.gz
fetch "https://api.github.com/repos/lua/lua/tarball/v5.3.6" lua-5.3.6.tar.gz
fetch "https://api.github.com/repos/fcitx/fcitx-rime/tarball/0.3.2" fcitx-rime-0.3.2.tar.gz

rm -rf librime-1.4.0 librime-lua lua-5.3.6 fcitx-rime
mkdir librime-1.4.0 librime-lua lua-5.3.6 fcitx-rime
tar xzf librime-1.4.0.tar.gz --strip-components=1 -C librime-1.4.0
tar xzf librime-lua.tar.gz --strip-components=1 -C librime-lua
tar xzf lua-5.3.6.tar.gz --strip-components=1 -C lua-5.3.6
tar xzf fcitx-rime-0.3.2.tar.gz --strip-components=1 -C fcitx-rime

# 合入 librime-lua（仅 src/ 与 Lua 5.3.6 源码）。
rm -rf librime-1.4.0/src/rime/lua
mkdir -p librime-1.4.0/src/rime/lua/thirdparty/lua5.3
cp -a librime-lua/src/. librime-1.4.0/src/rime/lua/
if [ -d lua-5.3.6/src ]; then
    cp -a lua-5.3.6/src/. librime-1.4.0/src/rime/lua/thirdparty/lua5.3/
else
    # GitHub lua/lua tarball 将源码直接放在根目录（无 src/）。
    cp -a lua-5.3.6/*.c lua-5.3.6/*.h librime-1.4.0/src/rime/lua/thirdparty/lua5.3/
fi
patch -d librime-1.4.0 -p1 < "$HERE/librime-lua-1.4.0.patch"

python3 - <<'PY'
from pathlib import Path
p = Path("librime-1.4.0/src/CMakeLists.txt")
s = p.read_text()
s = s.replace(
    "aux_source_directory(rime/lever rime_src_lever)\n",
    "aux_source_directory(rime/lever rime_src_lever)\n"
    "aux_source_directory(rime/lua rime_src_lua)\n"
    "aux_source_directory(rime/lua/lib rime_src_lua_lib)\n"
    "aux_source_directory(rime/lua/thirdparty/lua5.3 rime_src_lua_core)\n"
    "include_directories(rime/lua/thirdparty/lua5.3)\n"
    "add_definitions(-DLUA_COMPAT_5_2 -DLUA_USE_POSIX -DLUA_USE_DLOPEN)\n", 1)
s = s.replace(
    "      ${rime_src_lever})\n",
    "      ${rime_src_lever}\n"
    "      ${rime_src_lua}\n"
    "      ${rime_src_lua_lib}\n"
    "      ${rime_src_lua_core})\n")
p.write_text(s)
p = Path("librime-1.4.0/src/rime/setup.cc")
s = p.read_text()
s = s.replace('RIME_REGISTER_MODULE_GROUP(default, "core", "dict", "gears")',
              'RIME_REGISTER_MODULE_GROUP(default, "core", "dict", "gears", "lua")')
s = s.replace('RIME_REGISTER_MODULE_GROUP(deployer, "core", "dict", "levers")',
              'RIME_REGISTER_MODULE_GROUP(deployer, "core", "dict", "levers", "lua")')
p.write_text(s)
PY

cmake -S librime-1.4.0 -B "$WORK/build-librime" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$STAGE" -DENABLE_LOGGING=ON \
    -DBUILD_TEST=OFF \
    > "$WORK/logs/librime-configure.log" 2>&1
ninja -C "$WORK/build-librime" > "$WORK/logs/librime-build.log" 2>&1
ninja -C "$WORK/build-librime" install > "$WORK/logs/librime-install.log" 2>&1

PKG_CONFIG_PATH="$STAGE/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}" \
cmake -S fcitx-rime -B "$WORK/build-fcitx-rime" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$STAGE" \
    -DRIME_DATA_DIR=/usr/share/rime-data \
    > "$WORK/logs/fcitx-rime-configure.log" 2>&1
ninja -C "$WORK/build-fcitx-rime" > "$WORK/logs/fcitx-rime-build.log" 2>&1

# 只安装运行期需要的三个文件；随后固定 fcitx-rime.so 的 RUNPATH 为 $ORIGIN。
rm -f "$OUTPUT/fcitx-rime.so" "$OUTPUT/librime.so.1" "$OUTPUT/librime.so.1.4.0" "$OUTPUT/manifest.json"
cp -f "$WORK/build-fcitx-rime/src/fcitx-rime.so" "$OUTPUT/fcitx-rime.so"
# fcitx-rime.so 与随包 librime.so.1 同目录：强制从 $ORIGIN 加载，
# 避免保留构建机 STAGE 路径或回退到不带 Lua 的系统 librime。
patchelf --set-rpath '$ORIGIN' "$OUTPUT/fcitx-rime.so"
cp -f "$STAGE/lib/librime.so.1.4.0" "$OUTPUT/librime.so.1.4.0"
ln -sfn librime.so.1.4.0 "$OUTPUT/librime.so.1"
chmod 0755 "$OUTPUT/fcitx-rime.so" "$OUTPUT/librime.so.1.4.0"

python3 - "$OUTPUT" <<'PY'
import hashlib, json, os, sys
d = sys.argv[1]
files = []
for name in ("fcitx-rime.so", "librime.so.1", "librime.so.1.4.0"):
    data = open(os.path.join(d, name), "rb").read()
    files.append({"name": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
manifest = {
    "schema": 1, "name": "t9-rime-lua", "framework": "fcitx4",
    "version": "1.4.0+dfsg1-2+lua5.3.6",
    "librime": "1.4.0", "lua": "5.3.6", "fcitx-rime": "0.3.2",
    "files": files,
}
open(os.path.join(d, "manifest.json"), "w", encoding="utf-8").write(
    json.dumps(manifest, ensure_ascii=False, indent=2) + "\n")
PY
echo "runtime built into $OUTPUT"
