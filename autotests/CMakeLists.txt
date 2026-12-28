include(ECMAddTests)

ecm_add_test(coretest.cpp LINK_LIBRARIES spatialsquid_core Qt6::Test)
# Uses its own settings and never starts the sound service. Set
# SPATIALSQUID_SCREENSHOT_DIR to save a picture of every page.
ecm_add_test(guitest.cpp ${CMAKE_SOURCE_DIR}/src/spatialsquid.qrc TEST_NAME guitest LINK_LIBRARIES spatialsquid_ui Qt6::Test)
target_compile_definitions(guitest PRIVATE BUILD_LOCALE_DIR="${CMAKE_BINARY_DIR}/locale")
set_tests_properties(coretest guitest PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8;QT_QPA_PLATFORM=offscreen" ENVIRONMENT_MODIFICATION "LANGUAGE=unset:")

# Runs the real filter in a PipeWire of its own, apart from the user's sound.
add_executable(writeconfig writeconfig.cpp)
target_link_libraries(writeconfig spatialsquid_core)
foreach(layout stereo 5.1 7.1 7.1.4)
    add_test(NAME pipewiretest-${layout} COMMAND ${CMAKE_SOURCE_DIR}/itests/pipewire.sh $<TARGET_FILE:writeconfig> ${layout})
    set_tests_properties(pipewiretest-${layout} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endforeach()

add_test(NAME translationstest COMMAND ${CMAKE_SOURCE_DIR}/scripts/translations.sh --check)
set_tests_properties(translationstest PROPERTIES SKIP_RETURN_CODE 77)

add_executable(enginetest enginetest.cpp)
target_link_libraries(enginetest spatialsquid_ui)
add_test(NAME enginetest COMMAND ${CMAKE_SOURCE_DIR}/itests/engine.sh $<TARGET_FILE:enginetest>)
set_tests_properties(enginetest PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 90)
