set(_classic_sources src/Appearance.cpp src/Classic.cpp src/Desktop.cpp src/Dock.cpp src/Menus.cpp src/Desk.cpp src/Notes.cpp src/widgets/Art.cpp)
glim_add_example(classic TITLE "Classic" SOFTWARE SOURCES src/main.cpp ${_classic_sources})

if(GLIM_HOST_TESTS)
    add_executable(glim-classic-test tests/classic_test.cpp ${_classic_sources})
    target_include_directories(glim-classic-test PRIVATE src tests)
    target_link_libraries(glim-classic-test PRIVATE glim::toolkit-host glim::image)
    glim_test_defaults(glim-classic-test)
    add_test(NAME glim-classic-test COMMAND glim-classic-test)
    add_test(NAME glim-classic-png-golden
             COMMAND glim-classic-test --golden "${CMAKE_CURRENT_SOURCE_DIR}/golden/classic.png")
    add_test(NAME glim-classic-mirror-png-golden
             COMMAND glim-classic-test --golden-mirror "${CMAKE_CURRENT_SOURCE_DIR}/golden/classic-mirror.png")
    add_test(NAME glim-classic-menu-png-golden
             COMMAND glim-classic-test --golden-menu "${CMAKE_CURRENT_SOURCE_DIR}/golden/classic-menu.png")
    glim_add_gpu_golden(classic-menu
        GOLDEN "${CMAKE_CURRENT_SOURCE_DIR}/golden/classic-menu.png"
        SOURCES tests/gpu_golden.cpp ${_classic_sources}
        LIBS glim::toolkit-host
        ARGS menu)
    glim_add_gpu_golden(classic
        GOLDEN "${CMAKE_CURRENT_SOURCE_DIR}/golden/classic.png"
        SOURCES tests/gpu_golden.cpp ${_classic_sources}
        LIBS glim::toolkit-host)
    glim_add_gpu_golden(classic-mirror
        GOLDEN "${CMAKE_CURRENT_SOURCE_DIR}/golden/classic-mirror.png"
        SOURCES tests/gpu_golden.cpp ${_classic_sources}
        LIBS glim::toolkit-host
        ARGS mirror)
    foreach(_t classic classic-mirror classic-menu)
        if(TARGET glim-${_t}-${GLIM_GPU}-golden)
            target_include_directories(glim-${_t}-${GLIM_GPU}-golden PRIVATE tests)
        endif()
    endforeach()
    # The app's own headless flags drive these, one ctest each:
    # <name> <e2e steps, "|"-separated>. Taps land on screen points:
    # the probe's tap:i: reads untransformed focus boxes, and every
    # control here sits under a translate. At 1024x640: Title field
    # 512,143; Save 680,330; Web icon 326,580; Settings icon 698,580.
    # Focus order: 0 Title,
    # 1 Body, 2 Password, 3 the title bar's grab pad, 4 Save, 5 the
    # Dock's pad, then icons 6..14.
    add_dependencies(glim-classic-test glim-classic)
    set(_scenarios
        launch    "~Notes|~New note|~Files|~Trash|~Mon 9:41"
        dock-open "tap:326:580|step:0.1|~Web * value=running"
        dock-keys "tap:512:143|key:Tab|key:Tab|key:Tab|key:Tab|key:Tab|key:Tab|key:Tab|key:Activate|~Web * value=running"
        save      "tap:680:330|~Saved, 0 words"
        settings  "tap:698:580|step:0.1|~Shadow size|~Menu translucency|a11y-contract:")
    list(LENGTH _scenarios _n)
    math(EXPR _last "${_n} - 1")
    foreach(_i RANGE 0 ${_last} 2)
        math(EXPR _j "${_i} + 1")
        list(GET _scenarios ${_i} _name)
        list(GET _scenarios ${_j} _steps)
        string(REPLACE "|" ";" _steps "${_steps}")
        add_test(NAME glim-classic-e2e-${_name} COMMAND glim-classic --e2e "${_steps}")
    endforeach()
endif()
