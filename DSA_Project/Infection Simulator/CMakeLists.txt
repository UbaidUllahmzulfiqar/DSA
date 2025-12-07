cmake_minimum_required(VERSION 3.10)
project(GraphSim)

set(CMAKE_CXX_STANDARD 17)

# SFML 3.x
set(SFML_DIR "C:/SFML-3.0.2/lib/cmake/SFML")
find_package(SFML 3 REQUIRED COMPONENTS Graphics Window System)

# Gather all CPP files
file(GLOB_RECURSE SRC_FILES
    src/*.cpp
)

# Includes
include_directories(
    src
    src/core
    src/utils
    src/models
    src/simulation
    src/ui
)

add_executable(GraphSim
    src/main.cpp
    src/models/ERNetwork.cpp
    src/models/BANetwork.cpp
    src/models/WSNetwork.cpp
    src/simulation/SIR.cpp
    src/simulation/SEIRS.cpp
    src/ui/SimulationApp.cpp
    src/utils/Epidemiology.cpp
    src/utils/Random.hpp
    src/core/Graph3d.hpp
)

target_link_libraries(GraphSim
    SFML::Graphics
    SFML::Window
    SFML::System
)
