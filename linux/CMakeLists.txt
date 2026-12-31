# SPDX-License-Identifier: GPL-3.0-or-later
# 小白 T9 Linux 公共核心库（libt9linux）
#
# 双工具链兼容设计（DTK 官方模板）：
#   - Qt6 + DTK6：find_package(Qt6 ...) + find_package(Dtk6 REQUIRED COMPONENTS Core) → Dtk6::Core
#   - Qt5 + DTK5：find_package(Qt5 ...) + find_package(Dtk REQUIRED COMPONENTS Core)   → Dtk::Core
# 自动检测优先 Qt6/DTK6；显式指定 -DT9_QT_MAJOR=5 -DT9_DTK_MAJOR=5 时走 DTK5 模板。
# 两套库不允许混用。当前已在 Deepin 25（Qt6/DTK6/fcitx5）与 UOS 20（Qt5.11/DTK5/fcitx4）
# 环境实际构建验证；其中 UOS 20 使用 Qt 5.11.3 + DTK 5.6.x（glibc 2.28）。

cmake_minimum_required(VERSION 3.16)

project(t9linux VERSION 0.1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_AUTORCC OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "CMake build type" FORCE)
endif()

option(T9_BUILD_TESTS "构建 libt9linux 单元/集成测试" ON)
option(T9_INSTALL "安装 libt9linux 库、公共头文件与 CMake 包配置" ON)
option(T9_BUILD_SETTINGS "构建控制中心 GUI（t9-settings）" ON)
option(T9_BUILD_INSTALLER "构建一键部署安装工具 GUI（t9-installer）" ON)
option(T9_BUILD_TRANSLATIONS "用 lrelease 编译 Qt 翻译（.ts → .qm）" ON)
set(T9_LRELEASE_EXECUTABLE "" CACHE FILEPATH "可选：lrelease 可执行文件（留空则自动查找 Qt 工具链）")
set(T9_LUPDATE_EXECUTABLE "" CACHE FILEPATH "可选：lupdate 可执行文件（用于 t9-update-translations 目标，留空则自动查找 Qt 工具链）")
set(T9_RIME_RUNTIME_DIR "" CACHE PATH "可选：Rime Lua 运行库目录（默认 <仓库根>/.tmp/rime-lua）")

get_filename_component(_t9_repo_root "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
if(T9_RIME_RUNTIME_DIR STREQUAL "")
    set(_t9_rime_runtime_dir "${_t9_repo_root}/.tmp/rime-lua")
else()
    set(_t9_rime_runtime_dir "${T9_RIME_RUNTIME_DIR}")
endif()
if(EXISTS "${_t9_rime_runtime_dir}/manifest.json")
    set(_t9_rime_runtime_available TRUE)
else()
    set(_t9_rime_runtime_available FALSE)
endif()

set(_t9_need_widgets OFF)
if(T9_BUILD_SETTINGS OR T9_BUILD_INSTALLER)
    set(_t9_need_widgets ON)
endif()
set(_t9_qt_components Core DBus Gui)
if(_t9_need_widgets)
    list(APPEND _t9_qt_components Widgets)
endif()
set(_t9_qt_need_text "Core、DBus、Gui")
if(_t9_need_widgets)
    string(APPEND _t9_qt_need_text "、Widgets")
endif()

set(T9_QT_MAJOR "AUTO" CACHE STRING "Qt 主版本：AUTO、5 或 6（必须与 DTK 主版本一致，禁止混用）")
set_property(CACHE T9_QT_MAJOR PROPERTY STRINGS AUTO 5 6)
set(T9_DTK_MAJOR "AUTO" CACHE STRING "DTK 主版本：AUTO、5 或 6（必须与 Qt 主版本一致，禁止混用）")
set_property(CACHE T9_DTK_MAJOR PROPERTY STRINGS AUTO 5 6)
set(T9_TEST_RUNNER "" CACHE STRING "可选：测试可执行文件启动前缀（例如沙箱中的 t9-run 包装器）")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/include/t9linux/version.h" _t9_version_line REGEX "^#define T9_LINUX_VERSION ")
if(_t9_version_line MATCHES "\"([^\"]+)\"")
    set(T9_LINUX_VERSION "${CMAKE_MATCH_1}")
else()
    set(T9_LINUX_VERSION "${PROJECT_VERSION}")
endif()

# ---------------------------------------------------------------------------
# Qt 主版本解析
# ---------------------------------------------------------------------------
if(NOT T9_QT_MAJOR MATCHES "^(AUTO|5|6)$")
    message(FATAL_ERROR "T9_QT_MAJOR 仅支持 AUTO、5、6，当前为：${T9_QT_MAJOR}")
endif()
if(NOT T9_DTK_MAJOR MATCHES "^(AUTO|5|6)$")
    message(FATAL_ERROR "T9_DTK_MAJOR 仅支持 AUTO、5、6，当前为：${T9_DTK_MAJOR}")
endif()

if(T9_QT_MAJOR STREQUAL "AUTO")
    # 自动检测：优先 Qt6/DTK6；找不到时再尝试 Qt5/DTK5。
    find_package(Qt6 QUIET COMPONENTS ${_t9_qt_components})
    set(_t9_qt6_ok FALSE)
    if(Qt6Core_FOUND AND Qt6DBus_FOUND AND Qt6Gui_FOUND AND (NOT _t9_need_widgets OR Qt6Widgets_FOUND))
        set(_t9_qt6_ok TRUE)
    endif()
    if(_t9_qt6_ok)
        set(_t9_qt_major 6)
    else()
        find_package(Qt5 QUIET COMPONENTS ${_t9_qt_components})
        if(Qt5Core_FOUND AND Qt5DBus_FOUND AND Qt5Gui_FOUND AND (NOT _t9_need_widgets OR Qt5Widgets_FOUND))
            set(_t9_qt_major 5)
        else()
            message(FATAL_ERROR
                "未找到可用的 Qt（需要 ${_t9_qt_need_text} 组件）。"
                "请确认已安装 Qt6（qt6-base-dev）或 Qt5（qtbase5-dev），"
                "或通过 -DT9_QT_MAJOR=5/6 显式指定。")
        endif()
    endif()
else()
    set(_t9_qt_major "${T9_QT_MAJOR}")
endif()

if(_t9_qt_major STREQUAL "6")
    find_package(Qt6 6.0 REQUIRED COMPONENTS ${_t9_qt_components})
else()
    find_package(Qt5 5.11 REQUIRED COMPONENTS ${_t9_qt_components})
endif()
set(_t9_qt_targets Qt${_t9_qt_major}::Core Qt${_t9_qt_major}::DBus Qt${_t9_qt_major}::Gui)
set(_t9_qt_widgets_target Qt${_t9_qt_major}::Widgets)
find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# DTK 主版本解析（官方兼容模板：DTK6 用 Dtk6::Core，DTK5 用 Dtk::Core）
# ---------------------------------------------------------------------------
if(T9_DTK_MAJOR STREQUAL "AUTO")
    set(_t9_dtk_major "${_t9_qt_major}")
else()
    set(_t9_dtk_major "${T9_DTK_MAJOR}")
endif()
if(NOT _t9_dtk_major STREQUAL _t9_qt_major)
    message(FATAL_ERROR
        "Qt${_t9_qt_major} 与 DTK${_t9_dtk_major} 主版本不一致：禁止混用两套库。"
        "请同时指定 -DT9_QT_MAJOR 与 -DT9_DTK_MAJOR 为相同主版本。")
endif()

set(_t9_dtk_components Core)
if(_t9_need_widgets)
    list(APPEND _t9_dtk_components Widget)
endif()
set(_t9_dtk_widget_target "")

if(_t9_dtk_major STREQUAL "6")
    find_package(Dtk6 REQUIRED COMPONENTS ${_t9_dtk_components})
    if(TARGET Dtk6::Core)
        set(_t9_dtk_target Dtk6::Core)
    elseif(TARGET Dtk::Core)
        set(_t9_dtk_target Dtk::Core)
    else()
        message(FATAL_ERROR "已找到 Dtk6，但缺少 Dtk6::Core 目标。请检查 dtk6core 开发包。")
    endif()
    if(_t9_need_widgets)
        if(TARGET Dtk6::Widget)
            set(_t9_dtk_widget_target Dtk6::Widget)
        elseif(TARGET Dtk::Widget)
            set(_t9_dtk_widget_target Dtk::Widget)
        else()
            message(FATAL_ERROR "已找到 Dtk6，但缺少 Dtk6::Widget 目标。请检查 dtk6widget 开发包。")
        endif()
    endif()
    if(DEFINED Dtk6Core_VERSION AND NOT Dtk6Core_VERSION STREQUAL "")
        set(_t9_dtk_version "${Dtk6Core_VERSION}")
    elseif(DEFINED Dtk6_VERSION AND NOT Dtk6_VERSION STREQUAL "")
        set(_t9_dtk_version "${Dtk6_VERSION}")
    else()
        set(_t9_dtk_version "6")
    endif()
else()
    find_package(Dtk REQUIRED COMPONENTS ${_t9_dtk_components})
    if(TARGET Dtk::Core)
        set(_t9_dtk_target Dtk::Core)
    elseif(TARGET DtkCore)
        set(_t9_dtk_target DtkCore)
    else()
        message(FATAL_ERROR "已找到 DTK5，但缺少 Dtk::Core 目标。请检查 dtkcore 开发包。")
    endif()
    if(_t9_need_widgets)
        if(TARGET Dtk::Widget)
            set(_t9_dtk_widget_target Dtk::Widget)
        else()
            message(FATAL_ERROR "已找到 DTK5，但缺少 Dtk::Widget 目标。请检查 dtkwidget 开发包。")
        endif()
    endif()
    if(DEFINED DtkCore_VERSION AND NOT DtkCore_VERSION STREQUAL "")
        set(_t9_dtk_version "${DtkCore_VERSION}")
    elseif(DEFINED Dtk_VERSION AND NOT Dtk_VERSION STREQUAL "")
        set(_t9_dtk_version "${Dtk_VERSION}")
    else()
        set(_t9_dtk_version "5")
    endif()
endif()

message(STATUS "t9linux: Qt ${_t9_qt_major} / DTK ${_t9_dtk_major}（${_t9_dtk_version}），"
               "目标 ${_t9_dtk_target}，版本 ${T9_LINUX_VERSION}")
if(_t9_need_widgets)
    message(STATUS "t9linux: GUI 使用 Qt${_t9_qt_major}::Widgets 与 ${_t9_dtk_widget_target}")
endif()

find_package(Threads REQUIRED)

include(GNUInstallDirs)

# ---------------------------------------------------------------------------
# libt9linux
# ---------------------------------------------------------------------------
set(T9_LIB_SOURCES
    src/app_identity.cpp
    src/dependency_installer.cpp
    src/environment.cpp
    src/executables.cpp
    src/fcitx_controller.cpp
    src/framework.cpp
    src/i18n.cpp
    src/install_service.cpp
    src/onboard_adapter.cpp
    src/profile_merge.cpp
    src/rime_deployer.cpp
    src/rime_patch.cpp
    src/rime_runtime.cpp
    src/transaction.cpp
    src/version.cpp
    src/window_platform.cpp
    src/xdg_paths.cpp
)

add_library(t9linux SHARED ${T9_LIB_SOURCES})
add_library(t9linux::t9linux ALIAS t9linux)

target_include_directories(t9linux
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(t9linux PUBLIC ${_t9_qt_targets} ${_t9_dtk_target} Threads::Threads)
target_compile_definitions(t9linux
    PUBLIC
        T9_QT_MAJOR=${_t9_qt_major}
        T9_DTK_MAJOR=${_t9_dtk_major}
        T9_DTK_VERSION="${_t9_dtk_version}"
)
target_compile_definitions(t9linux PRIVATE
    T9_BUNDLED_RIME_RUNTIME_DIR="${CMAKE_INSTALL_FULL_LIBDIR}/t9linux/rime-lua"
    T9_BUNDLED_RIME_RUNTIME_RELATIVE="lib/t9linux/rime-lua"
)
target_compile_options(t9linux PRIVATE -Wall -Wextra)
set_target_properties(t9linux PROPERTIES
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}"
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
    # 构建树中的 GUI 可执行文件位于 <build>/{settings,installer}，其 $ORIGIN/../lib
    # 指向 <build>/lib；与安装后的 <prefix>/bin + <prefix>/lib 布局保持一致。
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib"
    # 随包共享库位于 /opt/apps/<appid>/files/lib：优先从自身目录解析同目录随包 Qt/DTK 库。
    INSTALL_RPATH "$ORIGIN"
    BUILD_WITH_INSTALL_RPATH TRUE
    LINK_FLAGS "-Wl,--disable-new-dtags"
)

# 构建树图标：未安装运行（ctest、开发目录直接启动）时 <appDir>/../share/icons 指向
# <build>/share/icons，复制图标资源使标题栏/窗口图标在构建目录同样可解析。
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/share/icons")
file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/hicolor"
    DESTINATION "${CMAKE_BINARY_DIR}/share/icons")

# ---------------------------------------------------------------------------
# Qt 翻译（.ts → .qm）
#   翻译源：translations/<catalog>_<languageTag>.ts
#   产物：  <build>/translations/<catalog>_<languageTag>.qm
#   运行时由 t9::i18n::installTranslator 从 <appDir>/../share/t9linux/i18n 加载。
#   lupdate 仅在显式执行 `t9-update-translations` 目标时使用，不参与默认构建。
# ---------------------------------------------------------------------------
set(T9_TRANSLATION_CATALOGS t9-installer t9-settings)
set(T9_TRANSLATION_LANGUAGES zh_CN en_US)
set(T9_TRANSLATION_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/translations")
set(T9_TRANSLATION_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/translations")
set(T9_TRANSLATION_QM_FILES "")

set(T9_INSTALLER_TRANSLATION_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app_identity.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/installer/src/installer_options.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/installer/src/installer_core.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/installer/src/installer_window.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/installer/src/main.cpp"
)
set(T9_SETTINGS_TRANSLATION_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/app_identity.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/main.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/mainwindow.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/status_page.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/diagnose_page.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/t9_settings_page.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/quick_phrase_page.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/quick_phrase_page.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/quick_phrase_store.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/skin_page.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/skin_store.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/tray_icon.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/settings_store.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/settings_service.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/settings/src/diagnostics.cpp"
)

if(T9_BUILD_TRANSLATIONS)
    if(NOT T9_LRELEASE_EXECUTABLE)
        # 注意：空字符串 CACHE 变量会让 find_program 认为变量已定义而直接跳过搜索，
        # 这里先移除空缓存项，再提示 Qt 工具目录（UOS/Deepin 的 /usr/bin/lrelease 是
        # qtchooser，默认指向不存在的 qt4，因此优先 /usr/lib/qt5/bin 与 /usr/lib/qt6/bin）。
        unset(T9_LRELEASE_EXECUTABLE CACHE)
        find_program(T9_LRELEASE_EXECUTABLE
            NAMES lrelease lrelease-qt6 lrelease-qt5 lrelease-qt
            HINTS "/usr/lib/qt${_t9_qt_major}/bin" "/usr/lib/qt6/bin" "/usr/lib/qt5/bin"
        )
    endif()
    if(NOT T9_LRELEASE_EXECUTABLE)
        message(FATAL_ERROR
            "T9_BUILD_TRANSLATIONS=ON 但未找到 lrelease。请安装 Qt 工具（qttools5-dev-tools/qt6-l10n-tools），"
            "或通过 -DT9_LRELEASE_EXECUTABLE=<路径> 指定；沙箱中可用 .tmp/toolchain/bin/t9-lrelease。")
    endif()
    file(MAKE_DIRECTORY "${T9_TRANSLATION_OUTPUT_DIR}")
    foreach(_t9_catalog IN LISTS T9_TRANSLATION_CATALOGS)
        foreach(_t9_language IN LISTS T9_TRANSLATION_LANGUAGES)
            set(_t9_ts "${T9_TRANSLATION_SOURCE_DIR}/${_t9_catalog}_${_t9_language}.ts")
            set(_t9_qm "${T9_TRANSLATION_OUTPUT_DIR}/${_t9_catalog}_${_t9_language}.qm")
            if(NOT EXISTS "${_t9_ts}")
                message(FATAL_ERROR "缺少翻译源文件：${_t9_ts}")
            endif()
            add_custom_command(
                OUTPUT "${_t9_qm}"
                COMMAND "${T9_LRELEASE_EXECUTABLE}" -silent "${_t9_ts}" -qm "${_t9_qm}"
                DEPENDS "${_t9_ts}"
                COMMENT "lrelease ${_t9_catalog}_${_t9_language}.ts"
                VERBATIM
            )
            list(APPEND T9_TRANSLATION_QM_FILES "${_t9_qm}")
        endforeach()
    endforeach()
    add_custom_target(t9-translations ALL DEPENDS ${T9_TRANSLATION_QM_FILES})
    message(STATUS "t9linux: 翻译使用 ${T9_LRELEASE_EXECUTABLE}（${T9_TRANSLATION_CATALOGS} × ${T9_TRANSLATION_LANGUAGES}）")
endif()

if(NOT T9_LUPDATE_EXECUTABLE)
    unset(T9_LUPDATE_EXECUTABLE CACHE)
    find_program(T9_LUPDATE_EXECUTABLE
        NAMES lupdate lupdate-qt6 lupdate-qt5 lupdate-qt
        HINTS "/usr/lib/qt${_t9_qt_major}/bin" "/usr/lib/qt6/bin" "/usr/lib/qt5/bin"
    )
endif()
if(T9_LUPDATE_EXECUTABLE)
    function(t9_add_update_translations_target catalog sources)
        set(_t9_ts_files "")
        foreach(_t9_language IN LISTS T9_TRANSLATION_LANGUAGES)
            list(APPEND _t9_ts_files "${T9_TRANSLATION_SOURCE_DIR}/${catalog}_${_t9_language}.ts")
        endforeach()
        add_custom_target(t9-update-translations-${catalog}
            COMMAND "${T9_LUPDATE_EXECUTABLE}" -no-obsolete -locations none ${sources} -ts ${_t9_ts_files}
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            COMMENT "lupdate 提取 ${catalog} 翻译源"
            VERBATIM
        )
    endfunction()
    t9_add_update_translations_target(t9-installer "${T9_INSTALLER_TRANSLATION_SOURCES}")
    t9_add_update_translations_target(t9-settings "${T9_SETTINGS_TRANSLATION_SOURCES}")
    add_custom_target(t9-update-translations
        DEPENDS t9-update-translations-t9-installer t9-update-translations-t9-settings
    )
endif()

# ---------------------------------------------------------------------------
# 安装与 CMake 包配置
# ---------------------------------------------------------------------------
if(T9_INSTALL)
    include(CMakePackageConfigHelpers)

    set(_t9_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/t9linux")
    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/t9linuxConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/t9linuxConfig.cmake"
        INSTALL_DESTINATION "${_t9_cmake_dir}"
    )
    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/t9linuxConfigVersion.cmake"
        VERSION "${PROJECT_VERSION}"
        COMPATIBILITY SameMajorVersion
    )
    install(TARGETS t9linux
        EXPORT t9linuxTargets
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
    install(DIRECTORY include/t9linux
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
    install(EXPORT t9linuxTargets
        FILE t9linuxTargets.cmake
        NAMESPACE t9linux::
        DESTINATION "${_t9_cmake_dir}"
    )
    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/t9linuxConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/t9linuxConfigVersion.cmake"
        DESTINATION "${_t9_cmake_dir}"
    )
    # 方案与 Onboard 资产随安装前缀一起落地，使安装树脱离源码树后仍可自洽运行：
    #   <prefix>/${CMAKE_INSTALL_DATADIR}/t9linux/scheme/    Rime 方案源（manifest.json + README.md + default.custom.yaml 模板 + 19 个方案负载）
    #   <prefix>/${CMAKE_INSTALL_DATADIR}/t9linux/onboard/   T9 Onboard 用户布局与 SVG 资源
    # 安装器按 <appDir>/../share/t9linux/{scheme,onboard} 作为首批候选查找（见 installer_core.cpp）。
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../scheme/"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/t9linux/scheme"
    )
    install(DIRECTORY resources/onboard/
        DESTINATION "${CMAKE_INSTALL_DATADIR}/t9linux/onboard"
    )
    if(T9_BUILD_TRANSLATIONS)
        install(FILES ${T9_TRANSLATION_QM_FILES}
            DESTINATION "${CMAKE_INSTALL_DATADIR}/t9linux/i18n"
        )
    else()
        message(WARNING "T9_BUILD_TRANSLATIONS=OFF：安装树将不包含 share/t9linux/i18n 翻译文件")
    endif()
    # 标准 XDG 资源位置：share/icons/hicolor/scalable/apps/*.svg 与 share/applications/*.desktop；
    # /opt/apps 打包布局由打包脚本按应用身份（cn.org.huansoft.xiaobai-t9-ime）组织。
    install(DIRECTORY resources/icons/hicolor
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons"
    )
    install(DIRECTORY resources/desktop/
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
    )
    # 软键盘启动包装器：与控制中心/安装器同目录安装，桌面入口通过 t9-onboard 启动，
    # 以便按用户配置叠加软键盘背景并在无需背景时回退到系统 onboard。
    # Rime Lua 运行库（fcitx4 + librime 1.4.0 兼容构建）：由 linux/vendor/rime-lua/build-rime-lua.sh
    # 按需生成到 .tmp/rime-lua（不入库），安装到 <prefix>/lib/t9linux/rime-lua；
    # t9-onboard 与安装器/控制中心在运行期按需部署到当前用户的 $XDG_CONFIG_HOME/fcitx/lib。
    if(_t9_rime_runtime_available)
        # 只安装运行期需要的文件，不把构建脚本、补丁与说明文档带进安装树。
        install(PROGRAMS
            "${_t9_rime_runtime_dir}/fcitx-rime.so"
            "${_t9_rime_runtime_dir}/librime.so.1.4.0"
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/t9linux/rime-lua"
        )
        install(FILES
            "${_t9_rime_runtime_dir}/librime.so.1"
            "${_t9_rime_runtime_dir}/manifest.json"
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/t9linux/rime-lua"
        )
        message(STATUS "t9linux: Rime Lua 运行库使用 ${_t9_rime_runtime_dir}")
    else()
        message(WARNING "未找到 Rime Lua 运行库：${_t9_rime_runtime_dir}/manifest.json；"
                        "安装树将不包含该运行库。可先运行 bash linux/vendor/rime-lua/build-rime-lua.sh "
                        "生成到 .tmp/rime-lua，或通过 -DT9_RIME_RUNTIME_DIR=<目录> 指定。")
    endif()
    install(PROGRAMS scripts/t9-onboard
        DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )
endif()

# ---------------------------------------------------------------------------
# 测试
# ---------------------------------------------------------------------------
if(T9_BUILD_TESTS)
    enable_testing()
    set(T9_TEST_TMP_DIR "${CMAKE_BINARY_DIR}/test-tmp" CACHE PATH "测试临时目录（仅写此目录）")
    file(MAKE_DIRECTORY "${T9_TEST_TMP_DIR}")

    function(t9_add_test name)
        add_executable(${name} ${ARGN})
        target_link_libraries(${name} PRIVATE t9linux::t9linux)
        target_compile_options(${name} PRIVATE -Wall -Wextra)
        if(T9_TEST_RUNNER)
            set(_t9_cmd ${T9_TEST_RUNNER} $<TARGET_FILE:${name}>)
        else()
            set(_t9_cmd $<TARGET_FILE:${name}>)
        endif()
        add_test(NAME ${name} COMMAND ${_t9_cmd})
        set_tests_properties(${name} PROPERTIES
            ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR}"
            TIMEOUT 180
        )
    endfunction()

    t9_add_test(tst_xdg_paths tests/tst_xdg_paths.cpp tests/test_support.cpp)
    t9_add_test(tst_executables_process tests/tst_executables_process.cpp tests/test_support.cpp)
    t9_add_test(tst_fcitx_profile tests/tst_fcitx_profile.cpp tests/test_support.cpp)
    t9_add_test(tst_rime_patch tests/tst_rime_patch.cpp tests/test_support.cpp)
    t9_add_test(tst_transaction tests/tst_transaction.cpp tests/test_support.cpp)
    t9_add_test(tst_environment tests/tst_environment.cpp tests/test_support.cpp)
    t9_add_test(tst_fcitx_controller tests/tst_fcitx_controller.cpp tests/test_support.cpp)
    t9_add_test(tst_onboard_adapter tests/tst_onboard_adapter.cpp tests/test_support.cpp)
    t9_add_test(tst_onboard_layout tests/tst_onboard_layout.cpp tests/test_support.cpp)
    target_compile_definitions(tst_onboard_layout PRIVATE T9_ONBOARD_RESOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resources/onboard")
    t9_add_test(tst_rime_deployer tests/tst_rime_deployer.cpp tests/test_support.cpp)
    t9_add_test(tst_rime_runtime tests/tst_rime_runtime.cpp tests/test_support.cpp)
    t9_add_test(tst_dependency_installer tests/tst_dependency_installer.cpp tests/test_support.cpp)
    t9_add_test(tst_install_service tests/tst_install_service.cpp tests/test_support.cpp)
    t9_add_test(tst_i18n tests/tst_i18n.cpp tests/test_support.cpp)
    t9_add_test(tst_window_platform tests/tst_window_platform.cpp tests/test_support.cpp)
    target_compile_definitions(tst_window_platform PRIVATE
        T9_TEST_BUILD_BIN_DIR="${CMAKE_BINARY_DIR}/settings"
        T9_TEST_BUILD_ICON_ROOT="${CMAKE_BINARY_DIR}/share/icons")
    set_tests_properties(tst_window_platform PROPERTIES
        ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR};QT_QPA_PLATFORM=offscreen"
    )
    if(T9_BUILD_TRANSLATIONS)
        target_compile_definitions(tst_i18n PRIVATE
            T9_TEST_TRANSLATIONS_DIR="${T9_TRANSLATION_OUTPUT_DIR}")
        add_dependencies(tst_i18n t9-translations)
    endif()
    # Debian 打包与 /opt/apps 布局测试：核对 debian/ 元数据并运行 entries 整理脚本。
    t9_add_test(tst_package_layout tests/tst_package_layout.cpp tests/test_support.cpp)
    target_compile_definitions(tst_package_layout PRIVATE
        T9_PACKAGE_REPO_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/.."
        T9_PACKAGE_STAGE_SCRIPT="${CMAKE_CURRENT_SOURCE_DIR}/scripts/stage-apps-layout.sh")
    # 软键盘包装器测试：纯 Python 标准库 + 夹具，不依赖界面/显示，写入仅限 T9_TEST_TMP。
    find_program(T9_PYTHON3_EXECUTABLE NAMES python3)
    if(T9_PYTHON3_EXECUTABLE)
        if(T9_TEST_RUNNER)
            set(_t9_wrapper_cmd ${T9_TEST_RUNNER} "${T9_PYTHON3_EXECUTABLE}")
        else()
            set(_t9_wrapper_cmd "${T9_PYTHON3_EXECUTABLE}")
        endif()
        add_test(NAME tst_onboard_wrapper
            COMMAND ${_t9_wrapper_cmd}
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/tst_onboard_wrapper.py"
                "${CMAKE_CURRENT_SOURCE_DIR}/scripts/t9-onboard")
        set_tests_properties(tst_onboard_wrapper PROPERTIES
            ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR};PYTHONDONTWRITEBYTECODE=1"
            TIMEOUT 180
        )
    else()
        message(WARNING "未找到 python3，跳过 tst_onboard_wrapper 测试")
    endif()
endif()

# ---------------------------------------------------------------------------
# GUI 应用（控制中心 / 一键部署安装工具）
# ---------------------------------------------------------------------------
if(T9_BUILD_SETTINGS)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/settings/CMakeLists.txt")
        add_subdirectory(settings)
    else()
        message(WARNING "T9_BUILD_SETTINGS=ON 但 settings/CMakeLists.txt 不存在，已跳过控制中心")
    endif()
endif()

if(T9_BUILD_INSTALLER)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/installer/CMakeLists.txt")
        add_subdirectory(installer)
    else()
        message(STATUS "installer/CMakeLists.txt 尚未就绪，暂时跳过一键部署安装工具（落地后自动纳入）")
    endif()
endif()

# 安装树测试在启用翻译构建时核验 share/t9linux/i18n 中的 .qm 文件；
# 运行库目录存在时额外核验随包 Rime Lua 运行库的安装与部署。
if(T9_BUILD_TESTS AND T9_BUILD_TRANSLATIONS AND TARGET tst_install_tree)
    target_compile_definitions(tst_install_tree PRIVATE T9_TEST_TRANSLATIONS_EXPECTED)
endif()
if(T9_BUILD_TESTS AND _t9_rime_runtime_available AND TARGET tst_install_tree)
    target_compile_definitions(tst_install_tree PRIVATE T9_TEST_RIME_RUNTIME_EXPECTED)
endif()
