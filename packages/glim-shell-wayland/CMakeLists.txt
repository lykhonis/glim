find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED wayland-client)
pkg_check_modules(WAYLAND_PROTOCOLS REQUIRED wayland-protocols)
pkg_check_modules(XKBCOMMON REQUIRED xkbcommon)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
if(NOT WAYLAND_PROTOCOLS_DIR)
    message(FATAL_ERROR "wayland-protocols pkgdatadir not found")
endif()

set(_glim_wl_gen "${CMAKE_CURRENT_BINARY_DIR}/protocol")
file(MAKE_DIRECTORY "${_glim_wl_gen}")

function(glim_wayland_protocol xml)
    get_filename_component(_name "${xml}" NAME_WE)
    set(_h "${_glim_wl_gen}/${_name}-client-protocol.h")
    set(_c "${_glim_wl_gen}/${_name}-protocol.c")
    add_custom_command(
        OUTPUT "${_h}" "${_c}"
        COMMAND "${WAYLAND_SCANNER}" client-header "${xml}" "${_h}"
        COMMAND "${WAYLAND_SCANNER}" private-code "${xml}" "${_c}"
        DEPENDS "${xml}"
        VERBATIM)
    set(GLIM_WL_PROTOCOL_HEADERS ${GLIM_WL_PROTOCOL_HEADERS} "${_h}" PARENT_SCOPE)
    set(GLIM_WL_PROTOCOL_SOURCES ${GLIM_WL_PROTOCOL_SOURCES} "${_c}" PARENT_SCOPE)
endfunction()

glim_wayland_protocol("${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml")
glim_wayland_protocol("${WAYLAND_PROTOCOLS_DIR}/stable/viewporter/viewporter.xml")

set(_fractional "${WAYLAND_PROTOCOLS_DIR}/staging/fractional-scale/fractional-scale-v1.xml")
if(EXISTS "${_fractional}")
    glim_wayland_protocol("${_fractional}")
    set(GLIM_HAS_FRACTIONAL_SCALE ON)
endif()

# text-input-v3: the IME client (N8.9). Without it fields take keys only.
set(_text_input "${WAYLAND_PROTOCOLS_DIR}/unstable/text-input/text-input-unstable-v3.xml")
if(EXISTS "${_text_input}")
    glim_wayland_protocol("${_text_input}")
    set(GLIM_HAS_TEXT_INPUT_V3 ON)
endif()

# Primary selection: middle-click paste (N8.9).
set(_primary "${WAYLAND_PROTOCOLS_DIR}/unstable/primary-selection/primary-selection-unstable-v1.xml")
if(EXISTS "${_primary}")
    glim_wayland_protocol("${_primary}")
    set(GLIM_HAS_PRIMARY_SELECTION ON)
endif()

add_library(glim-shell STATIC
    src/Application.cpp
    src/Window.cpp
    src/Surface.cpp
    src/Clipboard.cpp
    src/PrimarySelection.cpp
    src/Transfer.cpp
    src/RunLoop.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../glim-shell/src/WindowRegistry.cpp
    src/Display.cpp
    src/Keyboard.cpp
    src/TextInput.cpp
    ${GLIM_WL_PROTOCOL_SOURCES}
    ${GLIM_WL_PROTOCOL_HEADERS})
add_library(glim::shell ALIAS glim-shell)
target_include_directories(glim-shell PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../glim-shell/src)
target_include_directories(glim-shell PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_include_directories(glim-shell PRIVATE ${_glim_wl_gen} ${WAYLAND_CLIENT_INCLUDE_DIRS} ${XKBCOMMON_INCLUDE_DIRS})
target_link_libraries(glim-shell PUBLIC glim::core glim::gpu glim::shell-api)
target_link_libraries(glim-shell PUBLIC ${WAYLAND_CLIENT_LIBRARIES} ${XKBCOMMON_LIBRARIES})
if(GLIM_HAS_FRACTIONAL_SCALE)
    target_compile_definitions(glim-shell PRIVATE GLIM_HAS_FRACTIONAL_SCALE=1)
endif()
if(GLIM_HAS_TEXT_INPUT_V3)
    target_compile_definitions(glim-shell PRIVATE GLIM_HAS_TEXT_INPUT_V3=1)
endif()
if(GLIM_HAS_PRIMARY_SELECTION)
    target_compile_definitions(glim-shell PRIVATE GLIM_HAS_PRIMARY_SELECTION=1)
endif()
set_source_files_properties(src/Window.cpp PROPERTIES COMPILE_DEFINITIONS GLIM_SOFTWARE=1)
set_source_files_properties(${GLIM_WL_PROTOCOL_SOURCES} PROPERTIES COMPILE_FLAGS "-w")
glim_target_defaults(glim-shell)
glim_shell_contract()

if(GLIM_HOST_TESTS)
    add_executable(glim-wayland-text-keys-test tests/text_keys_test.cpp)
    target_include_directories(glim-wayland-text-keys-test PRIVATE src ${XKBCOMMON_INCLUDE_DIRS})
    target_link_libraries(glim-wayland-text-keys-test PRIVATE glim::core glim::shell-api ${XKBCOMMON_LIBRARIES})
    glim_test_defaults(glim-wayland-text-keys-test)
    add_test(NAME glim-wayland-text-keys-test COMMAND glim-wayland-text-keys-test)
endif()

# The pointer, keyboard and input method tools/wayland-text-e2e.sh drives under sway (N8.9).
if(GLIM_HOST_TESTS AND GLIM_HAS_TEXT_INPUT_V3)
    set(GLIM_WL_PROTOCOL_SOURCES)
    set(GLIM_WL_PROTOCOL_HEADERS)
    glim_wayland_protocol("${PROJECT_SOURCE_DIR}/vendor/wlr-protocols/input-method-unstable-v2.xml")
    glim_wayland_protocol("${PROJECT_SOURCE_DIR}/vendor/wlr-protocols/wlr-virtual-pointer-unstable-v1.xml")
    glim_wayland_protocol("${PROJECT_SOURCE_DIR}/vendor/wlr-protocols/virtual-keyboard-unstable-v1.xml")
    add_executable(glim-wayland-input-probe tests/input_probe.cpp
        ${GLIM_WL_PROTOCOL_SOURCES} ${GLIM_WL_PROTOCOL_HEADERS})
    target_include_directories(glim-wayland-input-probe PRIVATE ${_glim_wl_gen} ${WAYLAND_CLIENT_INCLUDE_DIRS} ${XKBCOMMON_INCLUDE_DIRS})
    target_link_libraries(glim-wayland-input-probe PRIVATE ${WAYLAND_CLIENT_LIBRARIES} ${XKBCOMMON_LIBRARIES})
    set_source_files_properties(${GLIM_WL_PROTOCOL_SOURCES} PROPERTIES COMPILE_FLAGS "-w")
    glim_test_defaults(glim-wayland-input-probe)
endif()
