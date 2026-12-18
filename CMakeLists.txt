cmake_minimum_required(VERSION 3.16)
project(ddp2colorlight LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(DDP2CL_USE_PCAP "Use libpcap instead of Linux AF_PACKET" OFF)
option(DDP2CL_TUI "Build the FTXUI terminal UI (downloads FTXUI)" ON)

# ---------------------------------------------------------------- core library
add_library(ddp2cl_core STATIC
    src/core/raw_ethernet.cpp
    src/core/colorlight_output.cpp
    src/core/ddp_receiver.cpp
    src/core/test_patterns.cpp
    src/core/engine.cpp
    src/core/settings.cpp)
target_include_directories(ddp2cl_core PUBLIC src/core)

find_package(Threads REQUIRED)
target_link_libraries(ddp2cl_core PUBLIC Threads::Threads)

if(MSVC)
    target_compile_options(ddp2cl_core PRIVATE /W4)
else()
    target_compile_options(ddp2cl_core PRIVATE -Wall -Wextra)
endif()

if(WIN32)
    # Npcap's wpcap.dll is loaded at runtime - no SDK needed to build.
    target_compile_definitions(ddp2cl_core PUBLIC _WIN32_WINNT=0x0601 NOMINMAX)
    target_link_libraries(ddp2cl_core PUBLIC ws2_32 iphlpapi)
    if(MINGW)
        target_compile_definitions(ddp2cl_core PUBLIC __USE_MINGW_ANSI_STDIO=1)
    endif()
elseif(DDP2CL_USE_PCAP OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_compile_definitions(ddp2cl_core PRIVATE DDP2CL_USE_PCAP)
    target_link_libraries(ddp2cl_core PUBLIC pcap)
endif()

# ---------------------------------------------------------------- command line
add_executable(ddp2colorlight src/cli/main.cpp)
target_link_libraries(ddp2colorlight PRIVATE ddp2cl_core)
if(MINGW)
    target_link_options(ddp2colorlight PRIVATE -static)
endif()
install(TARGETS ddp2colorlight RUNTIME DESTINATION bin)

# ---------------------------------------------------------------- GUI (Dear ImGui + GLFW)
option(DDP2CL_GUI "Build ddp2colorlight-gui (downloads Dear ImGui and GLFW)" ON)
if(DDP2CL_GUI)
    include(FetchContent)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)   # X11 only (works under XWayland)
    FetchContent_Declare(glfw
        GIT_REPOSITORY https://github.com/glfw/glfw
        GIT_TAG 3.4
        GIT_SHALLOW TRUE)
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui
        GIT_TAG v1.91.9b
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(glfw imgui)

    find_package(OpenGL REQUIRED)

    add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl2.cpp)
    target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_link_libraries(imgui PUBLIC glfw OpenGL::GL)

    # WIN32: no console window on Windows
    add_executable(ddp2colorlight-gui WIN32 src/gui/gui_main.cpp)
    target_link_libraries(ddp2colorlight-gui PRIVATE ddp2cl_core imgui)
    if(MSVC)
        target_link_options(ddp2colorlight-gui PRIVATE /ENTRY:mainCRTStartup)
    elseif(MINGW)
        target_link_options(ddp2colorlight-gui PRIVATE -static)
    endif()
    install(TARGETS ddp2colorlight-gui RUNTIME DESTINATION bin)
endif()
