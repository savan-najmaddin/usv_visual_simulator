cmake_minimum_required(VERSION 3.24)
project(thruster_allocator)

set(CMAKE_CXX_STANDARD 20)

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

if(NOT TARGET Eigen3::Eigen)
    find_package(Eigen3 CONFIG REQUIRED)
endif()
find_package(OsqpEigen CONFIG REQUIRED)

FetchContent_Declare(
        json
        URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz)
FetchContent_MakeAvailable(json)

add_executable(thruster_alloc src/main.cpp)
target_compile_definitions(thruster_alloc PRIVATE PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(thruster_alloc PRIVATE
        OsqpEigen::OsqpEigen
        Eigen3::Eigen
        simple_socket
        nlohmann_json::nlohmann_json
)
