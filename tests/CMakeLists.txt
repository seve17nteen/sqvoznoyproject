add_test(NAME packaged_functional_smoke
    COMMAND SleepTracker --release-smoke "${CMAKE_CURRENT_BINARY_DIR}/sleeptracker-smoke.png")
set_tests_properties(packaged_functional_smoke PROPERTIES TIMEOUT 30)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_tests_properties(packaged_functional_smoke PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# Dedicated fragmented-frame regression. Uses two local dialogs, no public network.
qt_add_executable(tcp_dialog_test
    tcp_dialog_test.cpp
    ../src/network/sleepshare.cpp ../src/network/sleepshare.h
    ../src/models/sleepmodel.cpp ../src/models/sleepmodel.h
    ../src/storage/sleepdatabase.cpp ../src/storage/sleepdatabase.h
    ../src/storage/sleepstorage.cpp ../src/storage/sleepstorage.h)
target_include_directories(tcp_dialog_test PRIVATE ../src/network ../src/models ../src/storage)
target_compile_features(tcp_dialog_test PRIVATE cxx_std_17)
target_link_libraries(tcp_dialog_test PRIVATE Qt6::Widgets Qt6::Sql Qt6::Network)
if(MSVC)
    target_compile_options(tcp_dialog_test PRIVATE /utf-8 /W3 /WX)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(tcp_dialog_test PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME tcp_dialog_protocol COMMAND tcp_dialog_test)
set_tests_properties(tcp_dialog_protocol PROPERTIES TIMEOUT 30)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-home")
    set_tests_properties(packaged_functional_smoke tcp_dialog_protocol PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_CURRENT_BINARY_DIR}/test-home")
endif()
