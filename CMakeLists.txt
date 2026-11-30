cmake_minimum_required(VERSION 3.20)

project(auto_cadence VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MINGW)
    # Keep the produced executables self-contained (no MinGW runtime DLLs).
    add_link_options(-static-libgcc -static-libstdc++)
endif()

option(AC_BUILD_TESTS "Build the portable test suite" ON)
option(AC_BUILD_AGENT "Build the Windows Win32/UIA helper (ac-agent)" ON)

file(GLOB AC_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/contracts/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/workflow/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/capability/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/drivers/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/apps/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/engine/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/application/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/tui/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/args.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/capability_commands.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/commands.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/completion.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/completion_commands.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/output.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/shell.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/state.cpp"
)

add_library(ac_core STATIC ${AC_CORE_SOURCES})
target_include_directories(ac_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_definitions(ac_core PUBLIC AC_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(ac_core PRIVATE /W4 /permissive- /utf-8 /EHsc)
    target_compile_definitions(ac_core PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(MINGW)
    target_compile_options(ac_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_definitions(ac_core PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(ac_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ac "${CMAKE_CURRENT_SOURCE_DIR}/src/cli/main.cpp")
target_link_libraries(ac PRIVATE ac_core)
if(MINGW)
    # main.cpp defines wmain; MinGW needs -municode to select wmainCRTStartup.
    target_link_options(ac PRIVATE -municode)
endif()

if(AC_BUILD_TESTS)
    enable_testing()
    add_executable(ac_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_main.cpp")
    target_link_libraries(ac_tests PRIVATE ac_core)
    target_compile_definitions(ac_tests PRIVATE AC_TEST_HOME="${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ac_tests COMMAND ac_tests)
    add_test(NAME ac_smoke_help COMMAND ac --help)
    add_test(NAME ac_capability_commands COMMAND ac capability commands)
    set_tests_properties(ac_capability_commands PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ac_capability_lint COMMAND ac capability lint)
    set_tests_properties(ac_capability_lint PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ac_router_help COMMAND ac router autoroute --help)
    set_tests_properties(ac_router_help PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME ac_file_view COMMAND ac file view --json)
    set_tests_properties(ac_file_view PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

if(WIN32 AND AC_BUILD_AGENT)
    add_executable(ac-agent "${CMAKE_CURRENT_SOURCE_DIR}/agents/agent_main.cpp")
    target_compile_definitions(ac-agent PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(ac-agent PRIVATE
        user32
        gdi32
        gdiplus
        ole32
        oleaut32
        uiautomationcore
        shlwapi
        psapi
    )
    if(MSVC)
        target_compile_options(ac-agent PRIVATE /W4 /EHsc /utf-8)
    elseif(MINGW)
        target_compile_options(ac-agent PRIVATE -Wall -Wextra)
        target_link_options(ac-agent PRIVATE -municode)
    endif()
endif()

# Put runnable binaries in one predictable directory, including multi-config
# generators (Visual Studio), which otherwise append bin/<Config>/.
set(AC_OUTPUT_DIR "${CMAKE_BINARY_DIR}/bin")
function(ac_set_output target)
    set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${AC_OUTPUT_DIR}")
    foreach(config Debug Release RelWithDebInfo MinSizeRel)
        string(TOUPPER "${config}" config_upper)
        set_target_properties(${target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${AC_OUTPUT_DIR}")
    endforeach()
endfunction()

ac_set_output(ac)
if(TARGET ac_tests)
    ac_set_output(ac_tests)
endif()
if(TARGET ac-agent)
    ac_set_output(ac-agent)
endif()
