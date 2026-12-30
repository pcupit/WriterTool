cmake_minimum_required(VERSION 3.20)
project(writeros VERSION 15.1.2 LANGUAGES C)
set_source_files_properties(src/main.c src/ui_dialog.c PROPERTIES
    COMPILE_DEFINITIONS "WRITEROS_VERSION=\"${PROJECT_VERSION}\"")

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(WRITEROS_BUILD_TARGET "Build the DRM/libinput/LVGL appliance executable" OFF)
option(WRITEROS_BUILD_TESTS "Build host model and persistence tests" ON)
option(WRITEROS_WARNINGS_AS_ERRORS "Treat WriterOS warnings as errors" ON)
option(WRITEROS_SANITIZERS "Enable address and undefined-behaviour sanitizers" OFF)
option(WRITEROS_UI_SYNTAX "Compile UI objects against an unpacked LVGL tree" OFF)
set(WRITEROS_CJSON_SOURCE_DIR "" CACHE PATH "Optional local cJSON source directory for host builds")
set(WRITEROS_PCRE2_SOURCE_DIR "" CACHE PATH "Pinned PCRE2 source directory for host builds")
set(WRITEROS_LVGL_INCLUDE_DIR "" CACHE PATH "Optional LVGL public include directory for syntax checks")
set(WRITEROS_LVGL_SOURCE_DIR "" CACHE PATH "Pinned LVGL source for the host framebuffer smoke test")

if(MSVC)
    set(WRITEROS_WARNING_FLAGS /W4)
    if(WRITEROS_WARNINGS_AS_ERRORS)
        list(APPEND WRITEROS_WARNING_FLAGS /WX)
    endif()
else()
    set(WRITEROS_WARNING_FLAGS -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wformat=2)
    if(WRITEROS_WARNINGS_AS_ERRORS)
        list(APPEND WRITEROS_WARNING_FLAGS -Werror)
    endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_compile_definitions(_POSIX_C_SOURCE=200809L)
endif()

if(WRITEROS_CJSON_SOURCE_DIR)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(ENABLE_CJSON_TEST OFF CACHE BOOL "" FORCE)
    set(ENABLE_CJSON_UTILS OFF CACHE BOOL "" FORCE)
    set(ENABLE_TARGET_EXPORT OFF CACHE BOOL "" FORCE)
    set(ENABLE_CUSTOM_COMPILER_FLAGS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${WRITEROS_CJSON_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/cjson" EXCLUDE_FROM_ALL)
    set(WRITEROS_CJSON_TARGET cjson)
    set(WRITEROS_CJSON_INCLUDE_DIR "${WRITEROS_CJSON_SOURCE_DIR}")
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(CJSON REQUIRED IMPORTED_TARGET libcjson)
    set(WRITEROS_CJSON_TARGET PkgConfig::CJSON)
endif()

find_package(Threads REQUIRED)
if(WRITEROS_PCRE2_SOURCE_DIR)
    set(PCRE2_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(PCRE2_BUILD_PCRE2GREP OFF CACHE BOOL "" FORCE)
    set(PCRE2_SUPPORT_JIT OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    add_subdirectory("${WRITEROS_PCRE2_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/pcre2" EXCLUDE_FROM_ALL)
    set(WRITEROS_PCRE2_TARGET pcre2-8-static)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PCRE2 REQUIRED IMPORTED_TARGET libpcre2-8)
    set(WRITEROS_PCRE2_TARGET PkgConfig::PCRE2)
endif()

add_library(writeros_core STATIC
    src/model.c
    src/projects.c
    src/settings.c
    src/clipboard.c
    src/export.c
    src/replace.c
    src/session.c
    src/validation.c
    src/persistence.c
    src/document.c
    src/page_writer.c
    src/commands.c
)
target_include_directories(writeros_core PUBLIC include)
if(WRITEROS_CJSON_INCLUDE_DIR)
    target_include_directories(writeros_core PRIVATE "${WRITEROS_CJSON_INCLUDE_DIR}")
endif()
target_link_libraries(writeros_core PUBLIC ${WRITEROS_CJSON_TARGET} Threads::Threads PRIVATE ${WRITEROS_PCRE2_TARGET})
if(WIN32)
    target_link_libraries(writeros_core PRIVATE bcrypt)
    target_compile_definitions(writeros_core PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
target_compile_options(writeros_core PRIVATE ${WRITEROS_WARNING_FLAGS})
target_compile_definitions(writeros_core PRIVATE _FILE_OFFSET_BITS=64)

if(WRITEROS_SANITIZERS AND NOT MSVC)
    target_compile_options(writeros_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(writeros_core PUBLIC -fsanitize=address,undefined)
endif()

if(WRITEROS_BUILD_TESTS)
    enable_testing()
    add_executable(writeros_tests
        tests/test_main.c
        tests/test_model.c
        tests/test_validation.c
        tests/test_persistence.c
    )
    target_include_directories(writeros_tests PRIVATE tests)
    target_include_directories(writeros_tests PRIVATE src)
    target_link_libraries(writeros_tests PRIVATE writeros_core)
    target_compile_options(writeros_tests PRIVATE ${WRITEROS_WARNING_FLAGS})
    if(WIN32)
        target_compile_definitions(writeros_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    target_compile_definitions(writeros_tests PRIVATE
        WRITEROS_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    add_test(NAME writeros-core COMMAND writeros_tests)
endif()

set(WRITEROS_UI_SOURCES
    src/ui_shell.c src/ui_menu.c src/ui_organizer.c src/ui_detail.c src/ui_dialog.c src/ui_projects.c src/power.c src/theme.c
    src/ui_search.c src/ui_scrollbar.c src/ui_pomodoro.c src/ui_toolbar.c src/ui_font.c src/ui_console.c src/ui_network.c
    src/ui_colours.c src/splash.c
    fonts/writeros_symbols_14.c fonts/writeros_symbols_16.c
    fonts/writeros_symbols_18.c fonts/writeros_symbols_24.c
    fonts/writeros_editor_18.c
)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_sources(writeros_core PRIVATE src/usb_export.c)
    if(WRITEROS_BUILD_TESTS AND NOT WRITEROS_BUILD_TARGET)
        target_compile_definitions(writeros_core PRIVATE
            WRITEROS_ARCHIVE_HELPER="${CMAKE_CURRENT_SOURCE_DIR}/scripts/export-book.py")
    endif()
    list(APPEND WRITEROS_UI_SOURCES src/ui_usb_export.c)
endif()
set(WRITEROS_LV_CONF_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../buildroot-external/package/lvgl-writeros")

if(WRITEROS_BUILD_TARGET)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LVGL REQUIRED IMPORTED_TARGET lvgl)
    pkg_check_modules(LIBDRM REQUIRED IMPORTED_TARGET libdrm)
    pkg_check_modules(LIBINPUT REQUIRED IMPORTED_TARGET libinput)
    pkg_check_modules(LIBUDEV REQUIRED IMPORTED_TARGET libudev)

    add_executable(writeros
        src/main.c
        src/platform_drm.c
        src/input_libinput.c
        src/console_client.c
        ${WRITEROS_UI_SOURCES}
    )
    target_include_directories(writeros PRIVATE include src)
    target_compile_definitions(writeros PRIVATE WRITEROS_APPLIANCE)
    target_link_libraries(writeros PRIVATE writeros_core PkgConfig::LVGL PkgConfig::LIBDRM PkgConfig::LIBINPUT PkgConfig::LIBUDEV m)
    target_compile_options(writeros PRIVATE ${WRITEROS_WARNING_FLAGS})
    install(TARGETS writeros RUNTIME DESTINATION bin)
    add_executable(writeros-console src/console_broker.c)
    target_compile_options(writeros-console PRIVATE ${WRITEROS_WARNING_FLAGS})
    install(TARGETS writeros-console RUNTIME DESTINATION libexec)
    install(FILES scripts/export-book.py DESTINATION libexec RENAME writeros-export-book)
    install(FILES scripts/login.py DESTINATION libexec RENAME writeros-login)
    install(FILES scripts/network.py DESTINATION libexec RENAME writeros-network)
endif()

if(WRITEROS_UI_SYNTAX)
    if(NOT WRITEROS_LVGL_INCLUDE_DIR)
        message(FATAL_ERROR "WRITEROS_UI_SYNTAX requires WRITEROS_LVGL_INCLUDE_DIR")
    endif()
    add_library(writeros_ui_syntax OBJECT ${WRITEROS_UI_SOURCES})
    target_include_directories(writeros_ui_syntax PRIVATE
        include src "${WRITEROS_LVGL_INCLUDE_DIR}"
        "${WRITEROS_LV_CONF_DIR}"
    )
    target_compile_definitions(writeros_ui_syntax PRIVATE LV_CONF_INCLUDE_SIMPLE)
    target_compile_options(writeros_ui_syntax PRIVATE ${WRITEROS_WARNING_FLAGS})
endif()

if(WRITEROS_BUILD_TESTS AND WRITEROS_LVGL_SOURCE_DIR)
    set(LV_BUILD_CONF_DIR "${WRITEROS_LV_CONF_DIR}" CACHE PATH "WriterOS LVGL configuration" FORCE)
    foreach(option_name IN ITEMS LV_BUILD_INSTALL CONFIG_LV_BUILD_EXAMPLES CONFIG_LV_BUILD_DEMOS
                                 CONFIG_LV_USE_THORVG CONFIG_LV_USE_THORVG_INTERNAL LV_FETCH_DEPENDENCIES)
        set(${option_name} OFF CACHE BOOL "Disabled for the WriterOS host framebuffer test" FORCE)
    endforeach()
    add_subdirectory("${WRITEROS_LVGL_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/lvgl" EXCLUDE_FROM_ALL)
    target_compile_definitions(lvgl PUBLIC WRITEROS_HOST_UI LV_CONF_INCLUDE_SIMPLE)
    add_executable(writeros_ui_smoke tests/test_ui_smoke.c ${WRITEROS_UI_SOURCES})
    target_include_directories(writeros_ui_smoke PRIVATE src "${WRITEROS_LV_CONF_DIR}")
    target_link_libraries(writeros_ui_smoke PRIVATE writeros_core lvgl $<$<NOT:$<PLATFORM_ID:Windows>>:m>)
    target_compile_definitions(writeros_ui_smoke PRIVATE WRITEROS_FONT_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fonts")
    target_compile_options(writeros_ui_smoke PRIVATE ${WRITEROS_WARNING_FLAGS})
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/ui-test-data")
    add_test(NAME writeros-ui-smoke COMMAND writeros_ui_smoke
        "${CMAKE_CURRENT_SOURCE_DIR}/../sample/book.json" "${CMAKE_BINARY_DIR}/ui-test-data")
endif()

