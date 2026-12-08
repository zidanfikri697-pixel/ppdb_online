cmake_minimum_required(VERSION 3.20)
project(ppdb_web LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Crow CONFIG REQUIRED)
find_package(SQLite3 REQUIRED)

add_executable(ppdb_server src/main.cpp)
target_link_libraries(ppdb_server PRIVATE Crow::Crow SQLite::SQLite3)
target_compile_definitions(ppdb_server PRIVATE PPDB_PUBLIC_DIR="${CMAKE_CURRENT_SOURCE_DIR}/public")
