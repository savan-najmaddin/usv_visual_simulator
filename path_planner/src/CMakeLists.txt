add_library(${PROJECT_NAME}Lib
        Object.cpp
        SceneManager.cpp)

target_include_directories(${PROJECT_NAME}Lib PUBLIC
${PROJECT_SOURCE_DIR}/include)


target_link_libraries(${PROJECT_NAME}Lib PUBLIC
        threepp::threepp
        Eigen3::Eigen
        imgui::imgui
        assimp::assimp
        ${OpenCV_LIBS}
        simple_socket
)