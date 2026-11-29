cmake_minimum_required(VERSION 3.25)
project(CadenceAgent LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(CadenceAgent
    main.cpp
)

target_compile_definitions(CadenceAgent PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(CadenceAgent PRIVATE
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
    target_compile_options(CadenceAgent PRIVATE /W4 /EHsc /utf-8)
endif()
