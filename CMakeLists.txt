cmake_minimum_required(VERSION 3.28)
project(YoureIT2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Ensure transitive third-party sub-dependencies configure cleanly under CMake 4.x
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

# On Windows MinGW CMake builds compiled with GnuTLS without default trust anchors,
# point CMAKE_TLS_CAINFO to Git for Windows' standard CA bundle when available.
if(WIN32 AND NOT DEFINED CMAKE_TLS_CAINFO)
    foreach(_ca_candidate
        "C:/Program Files/Git/mingw64/etc/ssl/certs/ca-bundle.crt"
        "C:/Program Files/Git/usr/ssl/certs/ca-bundle.crt"
    )
        if(EXISTS "${_ca_candidate}")
            set(CMAKE_TLS_CAINFO "${_ca_candidate}" CACHE FILEPATH "CA certificate bundle for FetchContent" FORCE)
            break()
        endif()
    endforeach()
endif()

# Prefer static builds so the final Windows executable is self-contained (zero DLL deployment issues)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

# 1. SFML 3.0.2 (Graphics, Window, System, Audio with built-in miniaudio)
set(SFML_BUILD_NETWORK OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_TEST_SUITE OFF CACHE BOOL "" FORCE)
set(SFML_BUILD_DOC OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    SFML
    URL https://github.com/SFML/SFML/archive/refs/tags/3.0.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# 2. GLM 1.0.3 (header-only vector, interpolation & geometry math)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    glm
    URL https://github.com/g-truc/glm/archive/refs/tags/1.0.3.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# 3. nlohmann/json v3.12.0 (official lightweight release tarball for FetchContent)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# 4. magic_enum v0.9.8 (header-only compile-time enum reflection)
set(MAGIC_ENUM_OPT_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(MAGIC_ENUM_OPT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    magic_enum
    URL https://github.com/Neargye/magic_enum/archive/refs/tags/v0.9.8.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# 5. {fmt} 12.2.1 (type-safe string formatting replacing Raylib TextFormat)
set(FMT_TEST OFF CACHE BOOL "" FORCE)
set(FMT_DOC OFF CACHE BOOL "" FORCE)
set(FMT_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    fmt
    URL https://github.com/fmtlib/fmt/archive/refs/tags/12.2.1.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

FetchContent_MakeAvailable(SFML glm nlohmann_json magic_enum fmt)

# MinGW windres.exe fails when include paths contain apostrophes + spaces (e.g., "You're IT 2.0");
# static .a archives do not use Windows DLL .rc version resources.
if(MINGW AND NOT BUILD_SHARED_LIBS)
    foreach(_rc_target freetype FLAC)
        if(TARGET ${_rc_target})
            get_target_property(_t_srcs ${_rc_target} SOURCES)
            if(_t_srcs)
                list(FILTER _t_srcs EXCLUDE REGEX "\\.rc$")
                set_target_properties(${_rc_target} PROPERTIES SOURCES "${_t_srcs}")
            endif()
        endif()
    endforeach()
endif()

set(YOURE_IT_SOURCES
    "src/main.cpp"
    "src/core/input.cpp"
    "src/core/assets.cpp"
    "src/core/audio.cpp"
    "src/core/save_system.cpp"
    "src/world/world_builder.cpp"
    "src/world/traffic.cpp"
    "src/world/physics.cpp"
    "src/sim/server_sim.cpp"
    "src/sim/life_sim.cpp"
    "src/sim/progression.cpp"
    "src/sim/campaign.cpp"
    "src/render/camera_pipeline.cpp"
    "src/render/world_renderer.cpp"
    "src/ui/ui_kit.cpp"
    "src/ui/title_and_onboarding.cpp"
    "src/ui/intro_story.cpp"
    "src/ui/hud_and_modals.cpp"
    "src/ui/campaign_ui.cpp"
    "src/ui/minigames.cpp"
    "src/ui/server_schematic_ui.cpp"
)

# Embed multi-resolution Windows executable icon & version metadata (MSVC and MinGW safe)
if(WIN32)
    if(MINGW)
        set(YOURE_IT_ICON_OBJ "${CMAKE_CURRENT_BINARY_DIR}/app_icon.res.o")
        add_custom_command(
            OUTPUT "${YOURE_IT_ICON_OBJ}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/src/resources/app_icon.rc"
                "${CMAKE_CURRENT_BINARY_DIR}/app_icon.rc"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/src/resources/app_icon.ico"
                "${CMAKE_CURRENT_BINARY_DIR}/app_icon.ico"
            COMMAND "${CMAKE_RC_COMPILER}" -O coff -i app_icon.rc -o app_icon.res.o
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/src/resources/app_icon.rc"
                "${CMAKE_CURRENT_SOURCE_DIR}/src/resources/app_icon.ico"
            COMMENT "Compiling Windows executable icon resource (app_icon.rc)..."
        )
        list(APPEND YOURE_IT_SOURCES "${YOURE_IT_ICON_OBJ}")
    else()
        list(APPEND YOURE_IT_SOURCES "src/resources/app_icon.rc")
    endif()
endif()

add_executable(youre_it_2 ${YOURE_IT_SOURCES})

target_include_directories(youre_it_2 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(youre_it_2 PRIVATE
    SFML::Graphics
    SFML::Window
    SFML::System
    SFML::Audio
    glm::glm
    nlohmann_json::nlohmann_json
    magic_enum::magic_enum
    fmt::fmt
)

if(WIN32)
    set_target_properties(youre_it_2 PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(youre_it_2 PRIVATE SFML::Main)
    if(MSVC)
        target_link_options(youre_it_2 PRIVATE /SUBSYSTEM:WINDOWS)
    else()
        target_link_options(youre_it_2 PRIVATE -mwindows)
    endif()
endif()

if(MSVC)
    target_compile_options(youre_it_2 PRIVATE /W4 /WX-)
else()
    target_compile_options(youre_it_2 PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Always copy assets next to compiled executable so relative paths resolve reliably
add_custom_command(TARGET youre_it_2 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:youre_it_2>/assets"
    COMMENT "Copying assets/ next to youre_it_2 executable..."
)
