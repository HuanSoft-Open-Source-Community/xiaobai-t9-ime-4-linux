# SPDX-License-Identifier: GPL-3.0-or-later
# 小白 T9 控制中心（t9-settings）：DTK/Qt Widgets 控制中心 GUI。
#
# 依赖由顶层 linux/CMakeLists.txt 统一探测：
#   t9linux::t9linux、Qt${major}::Widgets、DTK Widget（Dtk6::Widget / Dtk::Widget）。
# 不使用 Qt 的 moc/uic/rcc，所有信号连接均为 C++ lambda。

set(T9_SETTINGS_CORE_SOURCES
    src/settings_store.cpp
    src/diagnostics.cpp
    src/settings_service.cpp
    src/status_page.cpp
    src/diagnose_page.cpp
    src/t9_settings_page.cpp
    src/quick_phrase_store.cpp
    src/quick_phrase_page.cpp
    src/skin_theme.cpp
    src/skin_ini.cpp
    src/skin_image.cpp
    src/skin_fcitx4.cpp
    src/skin_store.cpp
    src/onboard_background.cpp
    src/skin_page.cpp
    src/tray_icon.cpp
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
    # 依赖库打包模式：优先加载 /opt/apps/<appid>/files/lib 下的随包 Qt/DTK 库。
    # 直接在构建期写入 RUNPATH，避免无构建期 RPATH 时安装阶段 RPATH_CHANGE 失败。
    INSTALL_RPATH "$ORIGIN/../lib"
    BUILD_WITH_INSTALL_RPATH TRUE
    # 使用 DT_RPATH（旧 dtags）使随包库的传递依赖同样从 files/lib 解析。
    LINK_FLAGS "-Wl,--disable-new-dtags"
)

if(T9_INSTALL)
    install(TARGETS t9-settings RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

if(T9_BUILD_TESTS)
    t9_add_test(tst_settings_core tests/tst_settings_core.cpp ../tests/test_support.cpp)
    t9_add_test(tst_settings_ui tests/tst_settings_ui.cpp ../tests/test_support.cpp)
    t9_add_test(tst_t9_settings_page tests/tst_t9_settings_page.cpp ../tests/test_support.cpp)
    t9_add_test(tst_quick_phrase_page tests/tst_quick_phrase_page.cpp ../tests/test_support.cpp)
    t9_add_test(tst_window_chrome tests/tst_window_chrome.cpp ../tests/test_support.cpp)
    t9_add_test(tst_skin_store tests/tst_skin_store.cpp ../tests/test_support.cpp)
    t9_add_test(tst_skin_page tests/tst_skin_page.cpp ../tests/test_support.cpp)
    t9_add_test(tst_onboard_background tests/tst_onboard_background.cpp ../tests/test_support.cpp)
    t9_add_test(tst_tray tests/tst_tray.cpp ../tests/test_support.cpp)
    # 控制中心 CLI 行为契约端到端测试：直接启动 t9-settings，使用可回放夹具
    # （tests/fixtures/control-center-xdg）与隔离 XDG，验证 --page/--screenshot/--lang 与零写入。
    t9_add_test(tst_control_center_e2e tests/tst_control_center_e2e.cpp ../tests/test_support.cpp)
    target_link_libraries(tst_settings_core PRIVATE t9settings_core)
    target_link_libraries(tst_settings_ui PRIVATE t9settings_core)
    target_link_libraries(tst_t9_settings_page PRIVATE t9settings_core)
    target_link_libraries(tst_quick_phrase_page PRIVATE t9settings_core)
    target_link_libraries(tst_window_chrome PRIVATE t9settings_core)
    target_link_libraries(tst_skin_store PRIVATE t9settings_core)
    target_link_libraries(tst_skin_page PRIVATE t9settings_core)
    target_link_libraries(tst_onboard_background PRIVATE t9settings_core)
    target_link_libraries(tst_tray PRIVATE t9settings_core)
    target_compile_definitions(tst_control_center_e2e PRIVATE
        T9_SETTINGS_BINARY="$<TARGET_FILE:t9-settings>"
        T9_CONTROL_CENTER_FIXTURE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/control-center-xdg")
    add_dependencies(tst_control_center_e2e t9-settings)
    if(T9_BUILD_TRANSLATIONS)
        target_compile_definitions(tst_control_center_e2e PRIVATE
            T9_TEST_TRANSLATIONS_DIR="${T9_TRANSLATION_OUTPUT_DIR}")
        add_dependencies(tst_control_center_e2e t9-translations)
    endif()
    # 控件级测试在离屏平台运行；全部测试只写 T9_TEST_TMP。
    set_tests_properties(tst_settings_ui tst_t9_settings_page tst_quick_phrase_page tst_window_chrome tst_skin_page tst_onboard_background PROPERTIES
        ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR};QT_QPA_PLATFORM=offscreen"
    )
    set_tests_properties(tst_skin_store tst_tray PROPERTIES
        ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR}"
    )
    set_tests_properties(tst_control_center_e2e PROPERTIES
        ENVIRONMENT "T9_TEST_TMP=${T9_TEST_TMP_DIR};QT_QPA_PLATFORM=offscreen"
        TIMEOUT 300
    )
endif()
