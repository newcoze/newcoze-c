cmake_minimum_required(VERSION 3.29)
project(newcoze_api C)

set(CMAKE_C_STANDARD 99)

# 查找 CURL 包
find_package(CURL REQUIRED)

# add newcoze_api
add_library(${PROJECT_NAME} STATIC
        include/newcoze.h
        src/newcoze.c
)

# Add cJSON
set(CJSON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../external/cJSON)
target_include_directories(${PROJECT_NAME} PRIVATE ${CJSON_DIR})
add_library(cjson
        STATIC
        ${CJSON_DIR}/cJSON.c
)

target_include_directories(${PROJECT_NAME}
        PUBLIC include
)

# 链接 CURL 和 cJSON
target_link_libraries(${PROJECT_NAME}
        PRIVATE CURL::libcurl
)

add_subdirectory(examples)