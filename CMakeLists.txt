cmake_minimum_required(VERSION 3.20)
project(SkyMacro VERSION 0.9.0 LANGUAGES C CXX)

include(CTest)

add_library(sky_core INTERFACE)
target_include_directories(sky_core INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(sky_core INTERFACE cxx_std_20)

add_executable(sky_core_tests tests/macro_tests.cpp)
target_link_libraries(sky_core_tests PRIVATE sky_core)
if(MSVC)
    target_compile_options(sky_core_tests PRIVATE /W4 /WX /permissive- /sdl)
else()
    target_compile_options(sky_core_tests PRIVATE -Wall -Wextra -Werror -pedantic)
endif()
if(BUILD_TESTING)
    add_test(NAME sky_decision_engine COMMAND sky_core_tests)
endif()

if(WIN32)
    enable_language(RC)

    # Official Lua v5.5.1 upstream source, vendored under third_party.
    set(LUA_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua-5.5.1")
    set(LUA_SOURCES
        lapi.c lauxlib.c lbaselib.c lcode.c lcorolib.c lctype.c ldblib.c
        ldebug.c ldo.c ldump.c lfunc.c lgc.c linit.c liolib.c llex.c
        lmathlib.c lmem.c loadlib.c lobject.c lopcodes.c loslib.c lparser.c
        lstate.c lstring.c lstrlib.c ltable.c ltablib.c ltm.c lundump.c
        lutf8lib.c lvm.c lzio.c)
    set(LUA_ABSOLUTE_SOURCES)
    foreach(file IN LISTS LUA_SOURCES)
        if(NOT EXISTS "${LUA_ROOT}/${file}")
            message(FATAL_ERROR "Missing Lua source: ${LUA_ROOT}/${file}")
        endif()
        list(APPEND LUA_ABSOLUTE_SOURCES "${LUA_ROOT}/${file}")
    endforeach()
    add_library(sky_lua STATIC ${LUA_ABSOLUTE_SOURCES})
    target_include_directories(sky_lua PUBLIC "${LUA_ROOT}")
    if(MSVC)
        target_compile_definitions(sky_lua PRIVATE _CRT_SECURE_NO_WARNINGS)
        set_property(TARGET sky_lua PROPERTY MSVC_RUNTIME_LIBRARY
                     "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(sky_lua PRIVATE /W3)
    endif()

    add_executable(SkyMacro WIN32
        src/main_win.cpp src/engine.cpp src/raw_input_capture.cpp src/profiles.cpp src/app.rc)
    target_link_libraries(SkyMacro PRIVATE sky_core sky_lua user32 shell32
                          ole32 comdlg32 msimg32 winmm dwmapi advapi32)
    target_compile_features(SkyMacro PRIVATE cxx_std_20)
    target_include_directories(SkyMacro PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/assets")
    target_compile_definitions(SkyMacro PRIVATE UNICODE _UNICODE)
    if(MSVC)
        set_property(TARGET SkyMacro PROPERTY MSVC_RUNTIME_LIBRARY
                     "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(SkyMacro PRIVATE /W4 /WX /permissive- /sdl /guard:cf /utf-8)
        target_link_options(SkyMacro PRIVATE /DYNAMICBASE /NXCOMPAT /GUARD:CF
            "/MANIFESTINPUT:${CMAKE_CURRENT_SOURCE_DIR}/src/app.manifest")
    else()
        target_compile_options(SkyMacro PRIVATE -Wall -Wextra -Werror -pedantic)
    endif()

    add_executable(sky_mouse_output_tests tests/mouse_output_tests.cpp)
    target_link_libraries(sky_mouse_output_tests PRIVATE sky_core)
    if(MSVC)
        target_compile_options(sky_mouse_output_tests PRIVATE /W4 /WX /permissive- /sdl)
    endif()
    if(BUILD_TESTING)
        add_test(NAME sky_win32_mouse_output COMMAND sky_mouse_output_tests)
    endif()

    add_executable(sky_mouse_button_merge_tests tests/mouse_button_merge_tests.cpp)
    target_link_libraries(sky_mouse_button_merge_tests PRIVATE sky_core)
    if(MSVC)
        target_compile_options(sky_mouse_button_merge_tests PRIVATE /W4 /WX /permissive- /sdl)
    endif()
    if(BUILD_TESTING)
        add_test(NAME sky_dual_input_button_merge COMMAND sky_mouse_button_merge_tests)
    endif()

    add_executable(sky_priority_tests tests/priority_tests.cpp)
    target_link_libraries(sky_priority_tests PRIVATE sky_core)
    if(MSVC)
        target_compile_options(sky_priority_tests PRIVATE /W4 /WX /permissive- /sdl)
    endif()
    if(BUILD_TESTING)
        add_test(NAME sky_realtime_priority COMMAND sky_priority_tests)
    endif()

    add_executable(sky_runtime_tests tests/runtime_tests.cpp src/engine.cpp src/profiles.cpp)
    target_link_libraries(sky_runtime_tests PRIVATE sky_core sky_lua user32 shell32 ole32)
    if(MSVC)
        set_property(TARGET sky_runtime_tests PROPERTY MSVC_RUNTIME_LIBRARY
                     "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(sky_runtime_tests PRIVATE /W4 /WX /permissive- /sdl)
    endif()
    if(BUILD_TESTING)
        add_test(NAME sky_lua_profile_runtime COMMAND sky_runtime_tests)
    endif()

    add_executable(sky_raw_input_tests
        tests/raw_input_tests.cpp src/engine.cpp src/raw_input_capture.cpp)
    target_link_libraries(sky_raw_input_tests PRIVATE sky_core sky_lua user32)
    if(MSVC)
        set_property(TARGET sky_raw_input_tests PROPERTY MSVC_RUNTIME_LIBRARY
                     "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        target_compile_options(sky_raw_input_tests PRIVATE /W4 /WX /permissive- /sdl)
    endif()
    if(BUILD_TESTING)
        add_test(NAME sky_raw_input_state COMMAND sky_raw_input_tests)
    endif()

endif()
