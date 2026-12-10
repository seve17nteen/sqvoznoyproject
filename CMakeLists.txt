cmake_minimum_required(VERSION 3.21)
project(SleepTracker VERSION 1.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Sql Network)
qt_standard_project_setup()

qt_add_executable(SleepTracker
    main.cpp
    mainwindow.cpp mainwindow.h
    adaptivefield.cpp adaptivefield.h
    digitfilter.cpp digitfilter.h
    logger.cpp logger.h
    sleepchart.cpp sleepchart.h
    sleepcsv.cpp sleepcsv.h
    sleepdatabase.cpp sleepdatabase.h
    sleepdelegate.cpp sleepdelegate.h
    sleepimport.cpp sleepimport.h
    sleepmodel.cpp sleepmodel.h
    sleepshare.cpp sleepshare.h
    sleepstorage.cpp sleepstorage.h
    weatherclient.cpp weatherclient.h
    weatherdata.cpp weatherdata.h
    widgets.h
)

target_compile_features(SleepTracker PRIVATE cxx_std_17)
target_compile_definitions(SleepTracker PRIVATE QT_MESSAGELOGCONTEXT)
target_link_libraries(SleepTracker PRIVATE Qt6::Widgets Qt6::Sql Qt6::Network)
set_target_properties(SleepTracker PROPERTIES WIN32_EXECUTABLE TRUE)
install(TARGETS SleepTracker RUNTIME DESTINATION bin)
qt_generate_deploy_app_script(TARGET SleepTracker OUTPUT_SCRIPT deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT "${deploy_script}")
