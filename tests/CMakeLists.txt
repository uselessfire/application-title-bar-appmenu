# SPDX-FileCopyrightText: 2026 uselessfire <uselessfire@gmail.com>
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS Test)

# The tests own D-Bus names that change the behaviour of the whole session
# (org.kde.kappmenuview), so each one runs on its own private session bus.
find_program(DBUS_RUN_SESSION_EXECUTABLE dbus-run-session REQUIRED)

set(atb_test_environment
    "QT_QPA_PLATFORM=offscreen"
    "QT_QUICK_BACKEND=software"
    "QML_IMPORT_PATH=${CMAKE_BINARY_DIR}/bin"
    "ATB_APPMENU_TEST_PRIVATE_BUS=1"
    # The configuration, data and cache of the user's session stay out of the tests.
    "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg/config"
    "XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg/data"
    "XDG_CACHE_HOME=${CMAKE_CURRENT_BINARY_DIR}/xdg/cache"
)

# The tests compare geometry in pixels: the scaling, the font DPI, the platform theme and
# the styles of the session must not reach them.
set(atb_test_environment_modification
    "QT_SCALE_FACTOR=unset:"
    "QT_SCREEN_SCALE_FACTORS=unset:"
    "QT_FONT_DPI=unset:"
    "QT_QPA_PLATFORMTHEME=unset:"
    "QT_STYLE_OVERRIDE=unset:"
    "QT_QUICK_CONTROLS_STYLE=unset:"
)

# White box: the backend sources are compiled into the test.
add_executable(appmenutest
    appmenutest.cpp
    fakemenuexporter.cpp
    fakemenuexporter.h
    ${ATB_APPMENU_SOURCES}
)
target_include_directories(appmenutest PRIVATE ${PROJECT_SOURCE_DIR}/plugin ${PROJECT_BINARY_DIR}/plugin)
target_link_libraries(appmenutest PRIVATE
    Qt::Test
    Qt::DBus
    Qt::Widgets
    Qt::Qml
    Qt::Quick
    KF6::I18n
    atb_dbusmenuqt
)
add_test(NAME appmenutest COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:appmenutest>)
set_tests_properties(appmenutest PROPERTIES
    ENVIRONMENT "${atb_test_environment}"
    ENVIRONMENT_MODIFICATION "${atb_test_environment_modification}"
)

# Black box: the built QML module is imported like the plasmoid does it.
add_executable(pluginloadtest pluginloadtest.cpp)
target_link_libraries(pluginloadtest PRIVATE Qt::Test Qt::Qml Qt::Widgets)
add_dependencies(pluginloadtest atbappmenuplugin)
add_test(NAME pluginloadtest COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:pluginloadtest>)
set_tests_properties(pluginloadtest PROPERTIES
    ENVIRONMENT "${atb_test_environment}"
    ENVIRONMENT_MODIFICATION "${atb_test_environment_modification}"
)

# Black box: the menu button of the widget, loaded from the package directory.
add_executable(menubuttontest menubuttontest.cpp)
target_compile_definitions(menubuttontest PRIVATE ATB_MENU_BUTTON_SCENE="${CMAKE_CURRENT_SOURCE_DIR}/menubuttonscene.qml")
target_link_libraries(menubuttontest PRIVATE Qt::Test Qt::Qml Qt::Quick KF6::I18n KF6::I18nQml)
add_test(NAME menubuttontest COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:menubuttontest>)
set_tests_properties(menubuttontest PROPERTIES
    ENVIRONMENT "${atb_test_environment}"
    ENVIRONMENT_MODIFICATION "${atb_test_environment_modification}"
)

# Black box: the menu bar element of the widget, with a stand-in for the widget.
add_executable(menubartest menubartest.cpp)
target_compile_definitions(menubartest PRIVATE ATB_MENU_BAR_SCENE="${CMAKE_CURRENT_SOURCE_DIR}/menubarscene.qml")
target_link_libraries(menubartest PRIVATE Qt::Test Qt::Gui Qt::Qml Qt::Quick KF6::I18n KF6::I18nQml)
add_test(NAME menubartest COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:menubartest>)
set_tests_properties(menubartest PROPERTIES
    ENVIRONMENT "${atb_test_environment}"
    ENVIRONMENT_MODIFICATION "${atb_test_environment_modification}"
)

# Black box: the backend of the menu with the built module, with stand-ins for the widget
# and for the Plasmoid object of libplasma.
add_executable(backendtest backendtest.cpp)
target_compile_definitions(backendtest PRIVATE
    ATB_BACKEND_SCENE="${CMAKE_CURRENT_SOURCE_DIR}/backendscene.qml"
    ATB_PLASMOID_STUB="${CMAKE_CURRENT_SOURCE_DIR}/plasmoidstub"
)
target_link_libraries(backendtest PRIVATE Qt::Test Qt::Qml Qt::Quick Qt::Widgets)
add_dependencies(backendtest atbappmenuplugin)
add_test(NAME backendtest COMMAND ${DBUS_RUN_SESSION_EXECUTABLE} -- $<TARGET_FILE:backendtest>)
set_tests_properties(backendtest PROPERTIES
    ENVIRONMENT "${atb_test_environment}"
    ENVIRONMENT_MODIFICATION "${atb_test_environment_modification}"
)
