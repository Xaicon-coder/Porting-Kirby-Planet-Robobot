# PlanetPort - Android and Windows builds of the Azahar 3DS emulator.
# Copyright 2026 PlanetPort contributors. Licensed under GPLv2 or any later version.

add_executable(planetport_tests EXCLUDE_FROM_ALL
    test_planetport.cpp
    ../benchmark.cpp
    ../graphics.cpp
    ../updater.cpp
    ../updater.h
)
target_link_libraries(planetport_tests PRIVATE citra_common Boost::boost Qt6::Core Qt6::Network Qt6::Test)
