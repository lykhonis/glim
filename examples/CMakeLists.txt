add_subdirectory(common)
add_subdirectory(smarthome)
add_subdirectory(infotainment)
add_subdirectory(glass)
add_subdirectory(video)
add_subdirectory(webview)
add_subdirectory(text)
add_subdirectory(classic)
if(GLIM_SHELL STREQUAL "web" OR GLIM_GPU STREQUAL "webgpu")
    add_subdirectory(web)
endif()

# The a11y contract (probe `a11y-contract`): every node that advertises a
# screen reader's increment and decrement moves the app's state on them.
# <example> [kinds allowed to ignore them, comma-separated]. The allowlist
# only shrinks: an allowed kind that moves, or is gone, fails.
# smarthome: Gauge and TickRuler ignore Adjust; frozen (K90) until it lifts.
if(GLIM_HOST_TESTS AND NOT GLIM_SOFTWARE)
    foreach(_contract "smarthome Gauge,TickRuler" infotainment glass classic webview video)
        separate_arguments(_args UNIX_COMMAND "${_contract}")
        list(GET _args 0 _app)
        set(_allowed "")
        list(LENGTH _args _n)
        if(_n GREATER 1)
            list(GET _args 1 _allowed)
        endif()
        if(TARGET glim-${_app})
            add_test(NAME glim-${_app}-a11y-contract
                     COMMAND glim-${_app} --e2e "a11y-contract:${_allowed}")
        endif()
    endforeach()
endif()
