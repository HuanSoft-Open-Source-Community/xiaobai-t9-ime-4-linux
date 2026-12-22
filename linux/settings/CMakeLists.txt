# SPDX-License-Identifier: MIT
# 小白 T9 控制中心（t9-settings）：DTK/Qt Widgets 控制中心 GUI。
#
# 依赖由顶层 linux/CMakeLists.txt 统一探测：
#   t9linux::t9linux、Qt${major}::Widgets、DTK Widget（Dtk6::Widget / Dtk::Widget）。
# 不使用 Qt 的 moc/uic/rcc，所有信号连接均为 C++ lambda。

set(T9_SETTINGS_CORE_SOURCES
    src/settings_store.cpp
    src/diagnostics.cpp
    src/settings_service.cpp
    src/pages.cpp
    src/mainwindow.cpp
)

add_library(t9settings_core STATIC ${T9_SETTINGS_CORE_SOURCES})
target_include_directories(t9settings_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(t9settings_core
    PUBLIC
        t9linux::t9linux
        ${_t9_qt_widgets_target}
        ${_t9_dtk_widget_target}
)
target_compile_options(t9settings_core PRIVATE -Wall -Wextra)
set_target_properties(t9settings_core PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)

add_executable(t9-settings src/main.cpp)
target_link_libraries(t9-settings PRIVATE t9settings_core)
target_compile_options(t9-settings PRIVATE -Wall -Wextra)
set_target_properties(t9-settings PROPERTIES
    AUTOMOC OFF
    AUTOUIC OFF
    AUTORCC OFF
)

if(T9_INSTALL)
    install(TARGETS t9-settings RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

if(T9_BUILD_TESTS)
    t9_add_test(tst_settings_core tests/tst_settings_core.cpp ../tests/test_support.cpp)
    t9_add_test(tst_settings_ui tests/tst_settings_ui.cpp ../tests/test_support.cpp)
    target_link_libraries(tst_settings_core PRIVATE t9settings_core)
    target_link_libraries(tst_settings_ui PRIVATE t9settings_core)
    set_tests_properties(tst_settings_ui PROPERTIES
        ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR};QT_QPA_PLATFORM=offscreen"
    )
endif()
