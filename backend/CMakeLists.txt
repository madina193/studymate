cmake_minimum_required(VERSION 3.16)
project(studymate_backend LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(studymate-backend
  src/main.cpp
  src/api.cpp
  src/ai.cpp
  src/config.cpp
  src/http_client.cpp
  src/stats.cpp
  src/store.cpp
)

target_include_directories(studymate-backend PRIVATE third_party src)

find_package(Threads REQUIRED)
target_link_libraries(studymate-backend PRIVATE Threads::Threads)

if(WIN32)
  target_compile_definitions(studymate-backend PRIVATE _WIN32_WINNT=0x0A00 WINVER=0x0A00)
  target_link_libraries(studymate-backend PRIVATE ws2_32 winhttp)
endif()

if(MSVC)
  target_compile_options(studymate-backend PRIVATE /utf-8)
endif()