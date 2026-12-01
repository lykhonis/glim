glim_add_example(infotainment TITLE "Glim Infotainment" SOFTWARE)
target_link_libraries(glim-infotainment PRIVATE glim::image)

if(GLIM_HOST_TESTS)
    add_executable(glim-infotainment-golden tests/infotainment_test.cpp src/main.cpp)
    target_include_directories(glim-infotainment-golden PRIVATE src ../common)
    target_link_libraries(glim-infotainment-golden PRIVATE glim::toolkit-host glim::image)
    glim_test_defaults(glim-infotainment-golden)
    target_compile_definitions(glim-infotainment-golden PRIVATE GLIM_GOLDEN=1)
    add_test(NAME glim-infotainment-golden
             COMMAND glim-infotainment-golden)
    add_test(NAME glim-infotainment-png-golden
             COMMAND glim-infotainment-golden --golden "${CMAKE_CURRENT_SOURCE_DIR}/golden/infotainment.png")
    glim_add_gpu_golden(infotainment
        GOLDEN "${CMAKE_CURRENT_SOURCE_DIR}/golden/infotainment.png"
        SOURCES tests/gpu_golden.cpp src/main.cpp
        LIBS glim::toolkit-host glim::image)
    if(TARGET glim-infotainment-${GLIM_GPU}-golden)
        target_include_directories(glim-infotainment-${GLIM_GPU}-golden PRIVATE ../common)
    endif()
endif()
