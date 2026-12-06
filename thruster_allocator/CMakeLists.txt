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

FetchContent_Declare(
        Eigen
        GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git
        GIT_TAG 3.4.0
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE)
set(EIGEN_BUILD_CMAKE_PACKAGE ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(Eigen)

FetchContent_Declare(
        osqp
        GIT_REPOSITORY https://github.com/osqp/osqp.git
        GIT_TAG v1.0.0
        GIT_SHALLOW TRUE
        OVERRIDE_FIND_PACKAGE)
set(OSQP_BUILD_SHARED_LIB OFF CACHE BOOL "" FORCE)
set(OSQP_BUILD_DEMO_EXE OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(osqp)
add_library(osqp::osqp ALIAS osqpstatic)

set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(OSQP_IS_V1 TRUE)
set(OSQP_IS_V1_FINAL TRUE)
FetchContent_Declare(
        OsqpEigen
        GIT_REPOSITORY https://github.com/robotology/osqp-eigen.git
        GIT_TAG v0.10.0
        GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(OsqpEigen)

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
