# Automated tests: cmake -DBUILD_TESTING=ON, then ctest. They need a display
# (a virtual one is enough: xvfb-run ctest --output-on-failure).
find_package(Qt6 COMPONENTS Test REQUIRED)

include_directories(${CMAKE_SOURCE_DIR}/src
                    ${CMAKE_SOURCE_DIR}/src/util
                    ${CMAKE_SOURCE_DIR}/src/map
                    ${CMAKE_SOURCE_DIR}/src/GUI)

function(xygrib_test name)
    qt_wrap_cpp(${name}_moc ${name}.h)
    add_executable(${name} ${name}.cpp ${name}.h ${${name}_moc}
                   $<TARGET_OBJECTS:xygribcore>)
    target_compile_definitions(${name} PRIVATE
        XYGRIB_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    target_link_libraries(${name} ${XYGRIB_TEST_LIBS} Qt6::Test)
endfunction()

get_target_property(XYGRIB_TEST_LIBS xygribcore LINK_LIBRARIES)

xygrib_test(tst_mapdata)
xygrib_test(tst_rendering)
xygrib_test(tst_forecastdata)
xygrib_test(tst_gribondemand)
xygrib_test(tst_ensemble)
xygrib_test(tst_dispersion)
xygrib_test(tst_ensemblepanel)
xygrib_test(tst_downloaddialog)
xygrib_test(tst_modelruns)
xygrib_test(tst_sailroute)
xygrib_test(tst_routepanel)
xygrib_test(tst_logbook)

add_test(NAME mapdata COMMAND tst_mapdata)
set_tests_properties(mapdata PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_test(NAME gribondemand COMMAND tst_gribondemand)
set_tests_properties(gribondemand PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_test(NAME ensemble COMMAND tst_ensemble)
set_tests_properties(ensemble PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_test(NAME dispersion COMMAND tst_dispersion)
set_tests_properties(dispersion PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_test(NAME modelruns COMMAND tst_modelruns)
set_tests_properties(modelruns PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_test(NAME sailroute COMMAND tst_sailroute)
set_tests_properties(sailroute PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_test(NAME routepanel COMMAND tst_routepanel)
add_test(NAME logbook COMMAND tst_logbook)
add_test(NAME ensemblepanel COMMAND tst_ensemblepanel)
add_test(NAME forecastdata COMMAND tst_forecastdata)
add_test(NAME downloaddialog COMMAND tst_downloaddialog)

# The same drawing tests at 100 % and on a high density screen.
add_test(NAME rendering COMMAND tst_rendering)
add_test(NAME rendering_hidpi COMMAND tst_rendering)
set_tests_properties(rendering_hidpi PROPERTIES
    ENVIRONMENT "QT_SCALE_FACTOR=2")
