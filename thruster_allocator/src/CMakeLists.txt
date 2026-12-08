add_library(${CMAKE_PROJECT_NAME}Lib
    ThrusterAllocator.cpp)

target_include_directories(${CMAKE_PROJECT_NAME}Lib PUBLIC
        ${CMAKE_SOURCE_DIR}/include)

target_link_libraries(${CMAKE_PROJECT_NAME}Lib PUBLIC
        OsqpEigen::OsqpEigen
        Eigen3::Eigen
)