add_library(glim-shell STATIC
    src/Application.cpp
    src/Window.cpp
    src/Surface.cpp
    src/Clipboard.cpp
    src/RunLoop.cpp
    src/Input.cpp
    src/TextInput.cpp
    src/A11y.cpp)
add_library(glim::shell ALIAS glim-shell)
target_include_directories(glim-shell PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(glim-shell PUBLIC glim::core glim::gpu glim::shell-api)
glim_target_defaults(glim-shell)
glim_shell_contract()

set_source_files_properties(src/Window.cpp PROPERTIES COMPILE_DEFINITIONS GLIM_SOFTWARE=1)

# The browser halves of the text bridge and the accessibility tree.
if(EMSCRIPTEN)
    foreach(_lib text_input a11y)
        set(_glim_js_lib "${CMAKE_CURRENT_SOURCE_DIR}/src/${_lib}.lib.js")
        target_link_options(glim-shell PUBLIC
            "$<BUILD_INTERFACE:--js-library=${_glim_js_lib}>"
            "$<INSTALL_INTERFACE:--js-library=$<INSTALL_PREFIX>/share/glim/${_lib}.lib.js>")
        install(FILES "${_glim_js_lib}" DESTINATION share/glim COMPONENT glim)
        set_property(TARGET glim-shell APPEND PROPERTY INTERFACE_LINK_DEPENDS
            "$<BUILD_INTERFACE:${_glim_js_lib}>")
    endforeach()
    # A toolkit tree walks deeper than Emscripten's default 64 KB allows.
    target_link_options(glim-shell PUBLIC -sSTACK_SIZE=1MB)
endif()
