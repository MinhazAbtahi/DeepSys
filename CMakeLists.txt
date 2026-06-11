cmake_minimum_required(VERSION 3.20)
project(DeepSys C CXX)

set(DETOURS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/Detours-4.0.1")
set(MONGOOSE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mongoose")

if(NOT EXISTS "${DETOURS_ROOT}/src/detours.cpp")
  message(FATAL_ERROR
    "Microsoft Detours not found at ${DETOURS_ROOT}.\n"
    "Download Detours v4.0.1 from https://github.com/microsoft/Detours/releases "
    "and extract so that src/detours.cpp exists under third_party/Detours-4.0.1/")
endif()

if(NOT EXISTS "${MONGOOSE_DIR}/mongoose.c")
  message(FATAL_ERROR
    "Mongoose sources missing at ${MONGOOSE_DIR}.\n"
    "Place mongoose.c and mongoose.h from https://github.com/cesanta/mongoose under third_party/mongoose/")
endif()

message(STATUS "Dashboard (optional): cd frontend && npm install && npm run build  →  frontend/dist")

find_program(NPM_EXECUTABLE NAMES npm npm.cmd HINTS ENV PATH)
if(NPM_EXECUTABLE)
  add_custom_target(deepsys_dashboard
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/frontend"
    COMMAND "${NPM_EXECUTABLE}" install
    COMMAND "${NPM_EXECUTABLE}" run build
    COMMENT "Build React UI into frontend/dist for HTTP serving")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32)
  message(FATAL_ERROR "DeepSys targets Windows (Win32/NT APIs).")
endif()

add_library(detours STATIC
  "${DETOURS_ROOT}/src/detours.cpp"
  "${DETOURS_ROOT}/src/modules.cpp"
  "${DETOURS_ROOT}/src/disasm.cpp"
  "${DETOURS_ROOT}/src/image.cpp"
  "${DETOURS_ROOT}/src/creatwth.cpp"
  "${DETOURS_ROOT}/src/disolx86.cpp"
  "${DETOURS_ROOT}/src/disolx64.cpp"
  "${DETOURS_ROOT}/src/disolia64.cpp"
  "${DETOURS_ROOT}/src/disolarm.cpp"
  "${DETOURS_ROOT}/src/disolarm64.cpp"
)

target_include_directories(detours PUBLIC "${DETOURS_ROOT}/src")
target_compile_definitions(detours PRIVATE WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
if(MSVC)
  target_compile_options(detours PRIVATE /W0 /wd4996)
endif()

add_library(deepsys_mongoose STATIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mongoose/mongoose.c")
target_include_directories(deepsys_mongoose PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mongoose")
target_link_libraries(deepsys_mongoose PUBLIC ws2_32)
if(MSVC)
  target_compile_options(deepsys_mongoose PRIVATE /W0 /bigobj)
endif()

add_executable(deepsys
  main.c
  core/cpu.c
  core/memory.c
  core/process.c
  core/disk.c
  core/network.c
  core/display_dxgi.cpp
  hooks/file_hook.cpp
  api/serializer.c
  api/websocket.c
)

target_link_libraries(deepsys PRIVATE Psapi Iphlpapi deepsys_mongoose detours dxgi)
target_include_directories(deepsys PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
  "${DETOURS_ROOT}/src")

if(MSVC)
  target_compile_options(deepsys PRIVATE /W4 /permissive-)
else()
  target_compile_options(deepsys PRIVATE -Wall -Wextra -Wpedantic)
endif()

message(STATUS "DeepSys: after Release build, run .\\build\\Release\\deepsys.exe (Visual Studio generator)")
