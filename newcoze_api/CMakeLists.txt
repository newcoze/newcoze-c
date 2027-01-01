cmake_minimum_required(VERSION 3.29)
project(newcoze_api C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# 查找 CURL 包
find_package(CURL REQUIRED)

# add newcoze_api
add_library(${PROJECT_NAME} STATIC
        include/newcoze.h
        src/newcoze.c
)
set_target_properties(${PROJECT_NAME} PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Add cJSON (guard target name so external consumers embedding via add_subdirectory do not collide)
set(CJSON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../external/cJSON)
set(_NEWCOZE_OWN_CJSON FALSE)
if(NOT TARGET cjson)
    set(_NEWCOZE_OWN_CJSON TRUE)
    add_library(cjson STATIC
            ${CJSON_DIR}/cJSON.c
    )
    target_include_directories(cjson PUBLIC
            $<BUILD_INTERFACE:${CJSON_DIR}>
            $<INSTALL_INTERFACE:include>
    )
    set_target_properties(cjson PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

target_include_directories(${PROJECT_NAME}
        PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

# 链接 CURL 和 cJSON：使用 PUBLIC 传递依赖，外部工程只链 newcoze_api 即可自动带上 cjson 与 libcurl
target_link_libraries(${PROJECT_NAME}
        PUBLIC cjson CURL::libcurl
)

if(_NEWCOZE_OWN_CJSON)
    install(TARGETS ${PROJECT_NAME} cjson
            EXPORT newcoze_apiTargets
            ARCHIVE DESTINATION lib
            LIBRARY DESTINATION lib
            RUNTIME DESTINATION bin
    )
    install(FILES ${CJSON_DIR}/cJSON.h DESTINATION include)
else()
    install(TARGETS ${PROJECT_NAME}
            EXPORT newcoze_apiTargets
            ARCHIVE DESTINATION lib
            LIBRARY DESTINATION lib
            RUNTIME DESTINATION bin
    )
endif()

include(CMakePackageConfigHelpers)

configure_package_config_file(
        ${CMAKE_CURRENT_SOURCE_DIR}/cmake/newcoze_apiConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/newcoze_apiConfig.cmake
        INSTALL_DESTINATION lib/cmake/newcoze_api
)

install(DIRECTORY include/ DESTINATION include)
install(EXPORT newcoze_apiTargets
        FILE newcoze_apiTargets.cmake
        NAMESPACE newcoze::
        DESTINATION lib/cmake/newcoze_api
)
install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/newcoze_apiConfig.cmake
        DESTINATION lib/cmake/newcoze_api
)

option(NEWCOZE_BUILD_EXAMPLES "Build examples" ON)
if(NEWCOZE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
