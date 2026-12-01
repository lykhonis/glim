# Headless GPU-vs-CPU golden harness for the build's GPU backend (Vulkan or Metal).
if(GLIM_HOST_TESTS AND GLIM_GPU MATCHES "^(vulkan|metal)$")
    add_library(glim-gpu-golden STATIC GpuGolden.cpp)
    target_include_directories(glim-gpu-golden PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(glim-gpu-golden PUBLIC glim::glim glim::image)
    glim_test_defaults(glim-gpu-golden)
endif()

# glim_add_gpu_golden(<example> GOLDEN <png> SOURCES <files...> [LIBS <libs...>] [ARGS <args...>])
# Adds test glim-<example>-<gpu>-golden; no-op without a headless-capable GPU.
# ARGS follow the golden path on the test's command line.
function(glim_add_gpu_golden example)
    cmake_parse_arguments(ARG "" "GOLDEN" "SOURCES;LIBS;ARGS" ${ARGN})
    if(NOT TARGET glim-gpu-golden)
        return()
    endif()
    set(_t glim-${example}-${GLIM_GPU}-golden)
    add_executable(${_t} ${ARG_SOURCES})
    target_include_directories(${_t} PRIVATE src)
    target_link_libraries(${_t} PRIVATE glim-gpu-golden ${ARG_LIBS})
    glim_test_defaults(${_t})
    target_compile_definitions(${_t} PRIVATE GLIM_GOLDEN=1)
    add_test(NAME ${_t} COMMAND ${_t} "${ARG_GOLDEN}" ${ARG_ARGS})
endfunction()

# Paint's golden scenes (packages/glim-paint/tests/golden_scenes.h): the
# harness above is defined after glim-paint, so they register here.
set(_glim_paint_tests "${CMAKE_SOURCE_DIR}/packages/glim-paint/tests")
foreach(_scene shapes gradients)
    foreach(_ratio 1 2)
        glim_add_gpu_golden(paint-rotated-${_scene}-${_ratio}x
            GOLDEN "${_glim_paint_tests}/golden/rotated-${_scene}-${_ratio}x.png"
            SOURCES "${_glim_paint_tests}/scene_gpu_golden.cpp"
            ARGS rotated-${_scene} ${_ratio})
    endforeach()
endforeach()
foreach(_scene angles isolated clipped)
    foreach(_ratio 1 2)
        glim_add_gpu_golden(paint-gradient-${_scene}-${_ratio}x
            GOLDEN "${_glim_paint_tests}/golden/gradient-${_scene}-${_ratio}x.png"
            SOURCES "${_glim_paint_tests}/scene_gpu_golden.cpp"
            ARGS gradient-${_scene} ${_ratio})
    endforeach()
endforeach()
foreach(_scene nested empty rounded)
    foreach(_ratio 1 2)
        glim_add_gpu_golden(paint-clip-${_scene}-${_ratio}x
            GOLDEN "${_glim_paint_tests}/golden/clip-${_scene}-${_ratio}x.png"
            SOURCES "${_glim_paint_tests}/scene_gpu_golden.cpp"
            ARGS clip-${_scene} ${_ratio})
    endforeach()
endforeach()
foreach(_scene frost content)
    foreach(_ratio 1 2)
        glim_add_gpu_golden(paint-blur-${_scene}-${_ratio}x
            GOLDEN "${_glim_paint_tests}/golden/blur-${_scene}-${_ratio}x.png"
            SOURCES "${_glim_paint_tests}/scene_gpu_golden.cpp"
            ARGS blur-${_scene} ${_ratio})
    endforeach()
endforeach()

# The toolkit tags' goldens (packages/glim-toolkit-host/tests/tag_scenes.h).
set(_glim_tags "${CMAKE_SOURCE_DIR}/packages/glim-toolkit-host/tests")
foreach(_scene clip blur backdrop)
    foreach(_ratio 1 2)
        glim_add_gpu_golden(toolkit-${_scene}-${_ratio}x
            GOLDEN "${_glim_tags}/golden/${_scene}-${_ratio}x.png"
            SOURCES "${_glim_tags}/tag_gpu_golden.cpp"
            LIBS glim::toolkit-host
            ARGS ${_scene} ${_ratio})
    endforeach()
endforeach()
