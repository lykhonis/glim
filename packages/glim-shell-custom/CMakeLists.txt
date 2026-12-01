add_library(glim-shell STATIC
    src/Application.cpp
    src/Window.cpp
    src/Surface.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../glim-shell/src/ClipboardUnsupported.cpp
    src/RunLoop.cpp)
add_library(glim::shell ALIAS glim-shell)
target_include_directories(glim-shell PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_link_libraries(glim-shell PUBLIC glim::core glim::gpu glim::shell-api)
glim_target_defaults(glim-shell)
glim_shell_contract()

set_source_files_properties(src/Window.cpp PROPERTIES COMPILE_DEFINITIONS GLIM_SOFTWARE=1)

if(GLIM_HOST_TESTS)
    add_executable(glim-custom-smoke tests/custom_smoke.cpp)
    target_link_libraries(glim-custom-smoke PRIVATE glim::shell)
    glim_test_defaults(glim-custom-smoke)
    target_compile_definitions(glim-custom-smoke PRIVATE GLIM_SOFTWARE=1)
    add_test(NAME glim-custom-smoke COMMAND glim-custom-smoke)
endif()
