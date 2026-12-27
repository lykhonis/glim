set(_glim_ndk "${CMAKE_ANDROID_NDK}")
if(NOT _glim_ndk)
    set(_glim_ndk "$ENV{ANDROID_NDK_HOME}")
endif()
set(_glim_glue "${_glim_ndk}/sources/android/native_app_glue")
if(NOT EXISTS "${_glim_glue}/android_native_app_glue.c")
    message(FATAL_ERROR "android_native_app_glue not found in ${_glim_glue}")
endif()

add_library(glim-android-glue STATIC "${_glim_glue}/android_native_app_glue.c")
target_include_directories(glim-android-glue PUBLIC "${_glim_glue}")
target_link_libraries(glim-android-glue PUBLIC android log)
set_source_files_properties("${_glim_glue}/android_native_app_glue.c" PROPERTIES COMPILE_FLAGS "-w")

add_library(glim-shell STATIC
    src/Application.cpp
    src/Window.cpp
    src/Surface.cpp
    src/Clipboard.cpp
    src/RunLoop.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../glim-shell/src/WindowRegistry.cpp
    src/App.cpp
    src/Launch.cpp
    src/TextInput.cpp
    src/A11y.cpp)
add_library(glim::shell ALIAS glim-shell)
target_include_directories(glim-shell PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../glim-shell/src)
target_include_directories(glim-shell PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_include_directories(glim-shell PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(glim-shell PUBLIC glim::core glim::gpu glim::shell-api glim-android-glue)
target_link_options(glim-shell PUBLIC
    "LINKER:-u,ANativeActivity_onCreate"
    "LINKER:-u,android_main"
    "LINKER:-u,glim_app_main")
glim_target_defaults(glim-shell)
glim_shell_contract()

add_library(glim-android-text-keys-test OBJECT tests/text_keys_test.cpp)
target_include_directories(glim-android-text-keys-test PRIVATE src)
target_link_libraries(glim-android-text-keys-test PRIVATE glim::core glim::shell-api)
glim_test_defaults(glim-android-text-keys-test)
add_dependencies(glim-shell glim-android-text-keys-test)
