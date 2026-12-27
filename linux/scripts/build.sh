#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# 小白 T9 Linux 公共核心库（libt9linux）构建脚本。
#
# 默认行为：配置 → 编译 → 运行全部测试（ctest）。
# 工具链：自动检测 Qt6/DTK6 优先，回退 Qt5/DTK5；也可用 --qt/--dtk 显式指定，
# 两套库不可混用。Qt5/DTK5 分支已在 UOS V20（Qt 5.11.3 / DTK 5.6.16）验证。
#
# 环境变量（可选）：
#   T9_CMAKE      cmake 可执行文件（默认 cmake；沙箱环境可指向宿主根文件系统包装器）
#   T9_CTEST      ctest 可执行文件（默认 ctest）
#   T9_CMAKE_ARGS_FILE  额外的逐行 CMake 配置参数文件（每行一个参数，忽略空行与 # 注释）
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "${script_dir}/.." && pwd)"
project_root="$(cd -- "${source_dir}/.." && pwd)"

build_dir="${source_dir}/build"
qt_major="AUTO"
dtk_major="AUTO"
build_type="RelWithDebInfo"
run_tests=1
configure_only=0
install_prefix=""
jobs=""
cmake_bin="${T9_CMAKE:-cmake}"
ctest_bin="${T9_CTEST:-ctest}"
cmake_args_file="${T9_CMAKE_ARGS_FILE:-}"
declare -a extra_args=()

usage() {
    cat <<'EOF'
用法：linux/scripts/build.sh [选项]

选项：
  --qt <auto|5|6>           Qt 主版本（默认 auto：优先 Qt6，回退 Qt5）
  --dtk <auto|5|6>          DTK 主版本（默认 auto：跟随 Qt 主版本；禁止与 Qt 混用）
  --build-dir <目录>        构建目录（默认 linux/build；建议 Qt5/Qt6 使用不同目录）
  --build-type <类型>       Debug / Release / RelWithDebInfo / MinSizeRel（默认 RelWithDebInfo）
  --jobs <N>                并行编译任务数（默认 CPU 核数）
  --no-tests                不构建、不运行测试
  --configure-only          只执行 CMake 配置
  --install <前缀>          测试通过后安装到指定前缀（--prefix）
  --cmake <路径>            指定 cmake 可执行文件（覆盖 T9_CMAKE）
  --ctest <路径>            指定 ctest 可执行文件（覆盖 T9_CTEST）
  --cmake-args-file <文件>  读取逐行 CMake 参数（覆盖 T9_CMAKE_ARGS_FILE）
  --cmake-arg <参数>        追加一个 CMake 参数（可重复）
  -h, --help                显示本帮助

示例：
  linux/scripts/build.sh
  linux/scripts/build.sh --qt 6 --dtk 6 --build-dir linux/build-qt6
  linux/scripts/build.sh --install "$HOME/.local"

说明：
  - 所有构建产物只写入 --build-dir 指向的 linux/build* 目录（不写源码树）。
  - 构建与测试不会修改系统目录或真实用户配置；测试只写 T9_TEST_TMP（默认构建目录下 test-tmp）。
  - Qt5/DTK5 分支已在 UOS V20（Qt 5.11.3 / DTK 5.6.16）验证。
EOF
}

die() {
    echo "build.sh: $*" >&2
    exit 1
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --qt)
            [[ $# -ge 2 ]] || die "--qt 需要参数"
            qt_major="$2"; shift 2 ;;
        --dtk)
            [[ $# -ge 2 ]] || die "--dtk 需要参数"
            dtk_major="$2"; shift 2 ;;
        --build-dir)
            [[ $# -ge 2 ]] || die "--build-dir 需要参数"
            build_dir="$2"; shift 2 ;;
        --build-type)
            [[ $# -ge 2 ]] || die "--build-type 需要参数"
            build_type="$2"; shift 2 ;;
        --jobs)
            [[ $# -ge 2 ]] || die "--jobs 需要参数"
            jobs="$2"; shift 2 ;;
        --no-tests)
            run_tests=0; shift ;;
        --configure-only)
            configure_only=1; shift ;;
        --install)
            [[ $# -ge 2 ]] || die "--install 需要参数"
            install_prefix="$2"; shift 2 ;;
        --cmake)
            [[ $# -ge 2 ]] || die "--cmake 需要参数"
            cmake_bin="$2"; shift 2 ;;
        --ctest)
            [[ $# -ge 2 ]] || die "--ctest 需要参数"
            ctest_bin="$2"; shift 2 ;;
        --cmake-args-file)
            [[ $# -ge 2 ]] || die "--cmake-args-file 需要参数"
            cmake_args_file="$2"; shift 2 ;;
        --cmake-arg)
            [[ $# -ge 2 ]] || die "--cmake-arg 需要参数"
            extra_args+=("$2"); shift 2 ;;
        -h|--help)
            usage; exit 0 ;;
        *)
            die "未知选项：$1（使用 --help 查看帮助）" ;;
    esac
done

case "$qt_major" in AUTO|5|6) ;; *) die "--qt 仅支持 auto、5、6" ;; esac
case "$dtk_major" in AUTO|5|6) ;; *) die "--dtk 仅支持 auto、5、6" ;; esac
case "$build_type" in Debug|Release|RelWithDebInfo|MinSizeRel) ;; *) die "--build-type 不合法：$build_type" ;; esac

if [[ -z "$jobs" ]]; then
    jobs="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"
fi

# 构建目录安全校验：只允许写入 linux/build* 或项目内 .tmp/ 下。
resolve_path() {
    if command -v realpath >/dev/null 2>&1; then
        realpath -m -- "$1"
    else
        (cd -- "$(dirname -- "$1")" 2>/dev/null && printf '%s/%s\n' "$(pwd)" "$(basename -- "$1")") || printf '%s\n' "$1"
    fi
}
build_dir_abs="$(resolve_path "$build_dir")"
project_root_abs="$(resolve_path "$project_root")"
allowed=0
case "$build_dir_abs" in
    "$source_dir"/build|"$source_dir"/build-*|"$source_dir"/build/*) allowed=1 ;;
    "$project_root"/.tmp) allowed=1 ;;
    "$project_root"/.tmp/*) allowed=1 ;;
esac
if [[ "$allowed" -ne 1 ]]; then
    die "构建目录必须位于 linux/build* 或 ${project_root}/.tmp/ 下，拒绝写入：${build_dir_abs}"
fi

declare -a configure_args=(
    -DCMAKE_BUILD_TYPE="$build_type"
    -DT9_QT_MAJOR="$qt_major"
    -DT9_DTK_MAJOR="$dtk_major"
)
if [[ "$run_tests" -eq 1 ]]; then
    configure_args+=(-DT9_BUILD_TESTS=ON)
else
    configure_args+=(-DT9_BUILD_TESTS=OFF)
fi

if [[ -n "$cmake_args_file" ]]; then
    [[ -r "$cmake_args_file" ]] || die "无法读取 CMake 参数文件：$cmake_args_file"
    while IFS= read -r line || [[ -n "$line" ]]; do
        line="${line%$'\r'}"
        [[ -z "$line" || "$line" == \#* ]] && continue
        configure_args+=("$line")
    done < "$cmake_args_file"
fi
if [[ ${#extra_args[@]} -gt 0 ]]; then
    configure_args+=("${extra_args[@]}")
fi

echo "==> 配置：${source_dir} → ${build_dir_abs}（Qt=${qt_major}，DTK=${dtk_major}，类型=${build_type}）"
"$cmake_bin" -S "$source_dir" -B "$build_dir_abs" "${configure_args[@]}"

if [[ "$configure_only" -eq 1 ]]; then
    echo "==> 仅配置模式，结束。"
    exit 0
fi

echo "==> 编译（并行 ${jobs}）"
"$cmake_bin" --build "$build_dir_abs" --parallel "$jobs"

if [[ "$run_tests" -eq 1 ]]; then
    echo "==> 运行测试"
    (
        cd -- "$build_dir_abs"
        "$ctest_bin" --output-on-failure
    )
fi

if [[ -n "$install_prefix" ]]; then
    echo "==> 安装到：${install_prefix}"
    "$cmake_bin" --install "$build_dir_abs" --prefix "$install_prefix"
fi

echo "==> 完成。"
