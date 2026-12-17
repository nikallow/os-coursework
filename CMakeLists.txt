cmake_minimum_required(VERSION 3.20)
project(os-coursework LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_compile_definitions(_GNU_SOURCE)
add_compile_options(-Wall -Wextra -Wpedantic)

add_library(ipc STATIC
    src/common/signals.cpp
    src/ipc/synchronization.cpp
    src/ipc/shared_memory.cpp
    src/ipc/channel.cpp
)
target_include_directories(ipc PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ipc PUBLIC Threads::Threads rt)

add_executable(server
    src/server/main.cpp
    src/server/users.cpp
    src/server/messages.cpp
    src/server/server.cpp
    src/server/requests.cpp
)
target_link_libraries(server PRIVATE ipc)

add_executable(client
    src/client/main.cpp
    src/client/cli.cpp
    src/client/client.cpp
    src/client/presentation.cpp
)
target_link_libraries(client PRIVATE ipc)
