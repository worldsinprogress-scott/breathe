add_executable(core_tests tools/test.cpp)
target_link_libraries(core_tests PRIVATE breathe_core)
add_test(NAME core COMMAND core_tests)
add_test(NAME assets COMMAND ${python} "${PROJECT_SOURCE_DIR}/tools/media.py" verify "${res}")
foreach(mode IN ITEMS smoke verify)
  add_test(NAME ${mode} COMMAND Breathe --${mode})
  set_tests_properties(${mode} PROPERTIES ENVIRONMENT "BREATHE_TEST_ROOT=${CMAKE_BINARY_DIR}/qa/${mode}" RUN_SERIAL TRUE TIMEOUT 120)
endforeach()

add_test(NAME geometry COMMAND core_tests geometry)
add_test(NAME deadline COMMAND core_tests deadline)
if(BREATHE_QT OR NOT APPLE)
  set(host qt)
  # Use the timer-driven loop on virtual displays.
  set_property(TEST verify APPEND PROPERTY ENVIRONMENT "QSG_RENDER_LOOP=basic")
  if(WIN32)
    # Qt 6.8 grabWindow() skips Present. Avoid the next D3D11 frame waiting
    # up to 1 s on the swap chain, and log the actual backend used in CI.
    set_property(TEST verify APPEND PROPERTY ENVIRONMENT "QT_D3D_MAX_FRAME_LATENCY=0" "QSG_INFO=1")
  endif()
else()
  set(host mac)
endif()
add_test(NAME visual COMMAND ${python} "${PROJECT_SOURCE_DIR}/tools/visual.py" "${CMAKE_BINARY_DIR}/qa/verify/verification" ${host})
set_tests_properties(visual PROPERTIES DEPENDS verify)

set_tests_properties(verify PROPERTIES PASS_REGULAR_EXPRESSION "Checks failed: 0" FAIL_REGULAR_EXPRESSION "FAIL  ")
set_tests_properties(smoke PROPERTIES PASS_REGULAR_EXPRESSION "Qt relaunch focus 1|Second invocation exited 1, .*settings visible 1")
add_test(NAME public_source COMMAND ${python} "${PROJECT_SOURCE_DIR}/tools/public_source.py")

