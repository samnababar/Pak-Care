cmake_minimum_required(VERSION 3.16)
project(PakCareBackend LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SQLITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")

add_executable(pakcare_server
    src/main.cpp
    src/models.cpp
    src/database.cpp
    src/password.cpp
    src/sqlite3.c
)

target_include_directories(pakcare_server PRIVATE
    include
    src
)

target_compile_definitions(pakcare_server PRIVATE SQLITE_THREADSAFE=1)
target_link_libraries(pakcare_server PRIVATE ws2_32 wsock32)

