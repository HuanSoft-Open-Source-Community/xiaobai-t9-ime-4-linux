# SPDX-License-Identifier: MIT
# 小白 T9 一键部署安装工具（t9-installer）：DTK/Qt Widgets 原生 GUI。
#
# 依赖由顶层 linux/CMakeLists.txt 统一探测：
#   t9linux::t9linux、Qt${major}::Widgets、DTK Widget（Dtk6::Widget / Dtk::Widget）。
# 不使用 Qt 的 moc/uic/rcc，所有信号连接均为 C++ lambda / 成员函数指针。
#
# 结构：
#   t9installer_core  非 GUI 核心（参数解析、诊断、安装/卸载/依赖调用），仅依赖 QtCore 与 libt9linux；
#   t9-installer      原生 GUI 主程序（同时提供 --check/--install/--self-test/--screenshot 等离屏入口）。

set(T9_INSTALLER_CORE_SOURCES
    src/installer_options.cpp
    src/installer_core.cpp
)

add_library(t9installer_core STATIC ${T9_INSTALLER_CORE_SOURCES})
target_include_directories(t9installer_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(t9installer_core
    PUBLIC
        t9linux::t9linux
)
target_compile_options(t9installer_core PRIVATE -Wall -Wextra)
set_target_properties(t9installer_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)

# 开发/构建树内的方案与 Onboard 资源自动发现：仅当目录存在时注入编译期候选路径
# （安装后的程序优先通过 <appDir>/../share/t9linux/{scheme,onboard} 查找，源码路径仅作末位兜底）。
get_filename_component(_t9_installer_scheme_source "${CMAKE_CURRENT_SOURCE_DIR}/../../scheme" ABSOLUTE)
if(EXISTS "${_t9_installer_scheme_source}/manifest.json")
    target_compile_definitions(t9installer_core PRIVATE
        T9_INSTALLER_SOURCE_SCHEME_DIR="${_t9_installer_scheme_source}")
endif()
get_filename_component(_t9_installer_onboard_source "${CMAKE_CURRENT_SOURCE_DIR}/../resources/onboard" ABSOLUTE)
if(EXISTS "${_t9_installer_onboard_source}/xiaobai-t9.onboard")
    target_compile_definitions(t9installer_core PRIVATE
        T9_INSTALLER_SOURCE_RESOURCES_DIR="${_t9_installer_onboard_source}")
endif()

add_executable(t9-installer
    src/installer_window.cpp
    src/main.cpp
)
target_link_libraries(t9-installer
    PRIVATE
        t9installer_core
        ${_t9_qt_widgets_target}
        ${_t9_dtk_widget_target}
)
target_compile_options(t9-installer PRIVATE -Wall -Wextra)
set_target_properties(t9-installer PROPERTIES
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)

if(T9_INSTALL)
    install(TARGETS t9-installer RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

if(T9_BUILD_TESTS)
    t9_add_test(tst_installer_core tests/tst_installer_core.cpp ../tests/test_support.cpp)
    target_link_libraries(tst_installer_core PRIVATE t9installer_core)
    target_include_directories(tst_installer_core PRIVATE src ../tests)

    add_executable(tst_installer_offscreen tests/tst_installer_offscreen.cpp ../tests/test_support.cpp)
    target_link_libraries(tst_installer_offscreen PRIVATE t9linux::t9linux)
    target_include_directories(tst_installer_offscreen PRIVATE tests ../tests)
    target_compile_options(tst_installer_offscreen PRIVATE -Wall -Wextra)
    if(T9_TEST_RUNNER)
        set(_t9_installer_cmd ${T9_TEST_RUNNER} $<TARGET_FILE:tst_installer_offscreen>)
    else()
        set(_t9_installer_cmd $<TARGET_FILE:tst_installer_offscreen>)
    endif()
    add_test(NAME tst_installer_offscreen COMMAND ${_t9_installer_cmd})
    set_tests_properties(tst_installer_offscreen PROPERTIES
        ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR};QT_QPA_PLATFORM=offscreen;T9_INSTALLER_BIN=$<TARGET_FILE:t9-installer>;T9_INSTALLER_RUNNER=${T9_TEST_RUNNER}"
        TIMEOUT 180
    )

    # 安装树隔离测试：安装到临时独立前缀后，在源码树外运行安装后的 t9-installer / t9-settings。
    t9_add_test(tst_install_tree tests/tst_install_tree.cpp ../tests/test_support.cpp)
    target_include_directories(tst_install_tree PRIVATE tests ../tests)
    set_tests_properties(tst_install_tree PROPERTIES
        ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR};T9_INSTALLER_CMAKE=${CMAKE_COMMAND};T9_INSTALLER_BUILD_DIR=${CMAKE_BINARY_DIR};T9_INSTALLER_RUNNER=${T9_TEST_RUNNER}"
        TIMEOUT 240
    )
endif()
