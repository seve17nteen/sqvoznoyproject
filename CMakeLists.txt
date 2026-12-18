cmake_minimum_required(VERSION 3.21)
project(SleepTracker VERSION 1.0.1 LANGUAGES CXX)

include(CTest)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Sql Network Svg)
qt_standard_project_setup()
qt_add_resources(sleeptracker_resources resources/resources.qrc)

qt_add_executable(SleepTracker
    src/core/main.cpp
    tests/release_smoke.cpp tests/release_smoke.h
    src/windows/mainwindow.cpp src/windows/mainwindow.h
    src/widgets/adaptivefield.cpp src/widgets/adaptivefield.h
    src/widgets/digitfilter.cpp src/widgets/digitfilter.h
    src/core/platformservices.cpp src/core/platformservices.h
    src/core/logger.cpp src/core/logger.h
    src/widgets/sleepchart.cpp src/widgets/sleepchart.h
    src/storage/sleepcsv.cpp src/storage/sleepcsv.h
    src/storage/sleepdatabase.cpp src/storage/sleepdatabase.h
    src/widgets/sleepdelegate.cpp src/widgets/sleepdelegate.h
    src/storage/sleepimport.cpp src/storage/sleepimport.h
    src/models/sleepmodel.cpp src/models/sleepmodel.h src/models/sleeptableproxy.h
    src/network/sleepshare.cpp src/network/sleepshare.h
    src/storage/sleepstorage.cpp src/storage/sleepstorage.h
    src/storage/sleepxml.cpp src/storage/sleepxml.h
    src/api/weatherclient.cpp src/api/weatherclient.h
    src/api/weatherdata.cpp src/api/weatherdata.h
    src/widgets/widgets.h
    ${sleeptracker_resources}
)

target_include_directories(SleepTracker PRIVATE tests src/core src/models src/widgets src/windows src/storage src/network src/api)
target_compile_features(SleepTracker PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(SleepTracker PRIVATE /utf-8 /W3 /WX)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(SleepTracker PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
target_compile_definitions(SleepTracker PRIVATE QT_MESSAGELOGCONTEXT)
target_link_libraries(SleepTracker PRIVATE Qt6::Widgets Qt6::Sql Qt6::Network Qt6::Svg)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 6.5 REQUIRED COMPONENTS DBus)
    target_compile_definitions(SleepTracker PRIVATE USE_DBUS_NOTIFICATIONS)
    target_link_libraries(SleepTracker PRIVATE Qt6::DBus)
endif()
set_target_properties(SleepTracker PROPERTIES WIN32_EXECUTABLE TRUE)
install(TARGETS SleepTracker RUNTIME DESTINATION bin)
qt_generate_deploy_app_script(TARGET SleepTracker OUTPUT_SCRIPT deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT "${deploy_script}")

# Keep a headless Qt platform available for package smoke tests on Linux.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND TARGET Qt6::QOffscreenIntegrationPlugin)
    install(FILES "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>" DESTINATION plugins/platforms)
endif()
install(DIRECTORY docs/licenses/ DESTINATION licenses)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
