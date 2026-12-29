# SPDX-License-Identifier: GPL-3.0-or-later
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
    # 依赖库打包模式：优先加载 /opt/apps/<appid>/files/lib 下的随包 Qt/DTK 库。
    # 直接在构建期写入 RUNPATH，避免无构建期 RPATH 时安装阶段 RPATH_CHANGE 失败。
    INSTALL_RPATH "$ORIGIN/../lib"
    BUILD_WITH_INSTALL_RPATH TRUE
    # 使用 DT_RPATH（旧 dtags）使随包库的传递依赖同样从 files/lib 解析。
    LINK_FLAGS "-Wl,--disable-new-dtags"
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
    set(_t9_installer_offscreen_env
        "T9_TEST_TMP=${T9_TEST_TMP_DIR};QT_QPA_PLATFORM=offscreen;T9_INSTALLER_BIN=$<TARGET_FILE:t9-installer>;T9_INSTALLER_RUNNER=${T9_TEST_RUNNER}")
    if(T9_BUILD_TRANSLATIONS)
        # 英文界面测试需要指向构建目录里的 .qm（安装后则使用 share/t9linux/i18n）。
        target_compile_definitions(tst_installer_offscreen PRIVATE T9_TEST_TRANSLATIONS_EXPECTED)
        list(APPEND _t9_installer_offscreen_env "T9_TEST_TRANSLATIONS_DIR=${T9_TRANSLATION_OUTPUT_DIR}")
        add_dependencies(tst_installer_offscreen t9-translations)
    endif()
    set_tests_properties(tst_installer_offscreen PROPERTIES
        ENVIRONMENT "${_t9_installer_offscreen_env}"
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
