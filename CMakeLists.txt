cmake_minimum_required(VERSION 3.16)
project(NetworkRoutingSim VERSION 2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Quick QuickControls2)

add_library(core STATIC src/core/network.cpp src/core/sim.cpp)
target_include_directories(core PUBLIC src/core)

add_executable(NetworkRoutingSim
    src/app/main.cpp src/app/controller.cpp src/app/netview.cpp
    src/app/controller.h src/app/netview.h src/app/chart.h
    app.qrc)
target_link_libraries(NetworkRoutingSim PRIVATE core Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Quick Qt6::QuickControls2)

enable_testing()
add_executable(test_core tests/test_core.cpp)
target_link_libraries(test_core PRIVATE core)
add_test(NAME core COMMAND test_core)
