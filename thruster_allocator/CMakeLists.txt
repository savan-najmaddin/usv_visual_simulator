cmake_minimum_required(VERSION 3.19)
project(thruster_allocator)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

include(FetchContent)

set(SIMPLE_SOCKET_BUILD_TESTS OFF)
set(SIMPLE_SOCKET_WITH_TLS OFF)
set(SIMPLE_SOCKET_WITH_MQTT OFF)
set(SIMPLE_SOCKET_WITH_MODBUS OFF)
set(SIMPLE_SOCKET_WITH_MEMORY OFF)
set(SIMPLE_SOCKET_WITH_WEBSOCKETS OFF)
FetchContent_Declare(
        SimpleSocket
        GIT_REPOSITORY https://github.com/markaren/SimpleSocket.git
)
FetchContent_MakeAvailable(SimpleSocket)

find_package(OsqpEigen CONFIG REQUIRED)
find_package(Eigen3 CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(SDL3 CONFIG REQUIRED)

add_subdirectory(src)

add_executable(${CMAKE_PROJECT_NAME} src/main.cpp)
target_link_libraries(${CMAKE_PROJECT_NAME} PUBLIC
        ${CMAKE_PROJECT_NAME}Lib
        nlohmann_json::nlohmann_json
        simple_socket)
target_compile_definitions(${CMAKE_PROJECT_NAME} PUBLIC PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")