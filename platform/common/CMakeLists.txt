# Argentroom native portable CPU library. No Android/JNI/Vulkan dependency.
cmake_minimum_required(VERSION 3.22)
project(ArgentroomPortable LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CORE "${CMAKE_CURRENT_SOURCE_DIR}/../../engine/spektra-core/src/main/cpp")
file(GLOB CORE_FILES CONFIGURE_DEPENDS
    "${CORE}/gpu/*.cpp" "${CORE}/kernels/*.cpp" "${CORE}/io/*.cpp"
    "${CORE}/model/*.cpp" "${CORE}/profiles/*.cpp" "${CORE}/runtime/*.cpp"
    "${CORE}/runtime/stages/*.cpp")
add_library(argentroom_portable STATIC ARBridge.cpp "${CORE}/spektra.cpp" ${CORE_FILES})
set_target_properties(argentroom_portable PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(argentroom_portable PUBLIC include PRIVATE "${CORE}")
target_compile_options(argentroom_portable PRIVATE -O3 -ffast-math -fno-finite-math-only)
set_source_files_properties("${CORE}/kernels/unpack_srgb.cpp" PROPERTIES COMPILE_OPTIONS "-fno-fast-math;-ffp-contract=off")
find_package(Threads REQUIRED)
target_link_libraries(argentroom_portable PUBLIC Threads::Threads)
option(AR_BUILD_TESTS "Build portable CPU smoke tests" OFF)
if(AR_BUILD_TESTS)
    enable_testing()
    add_executable(ar_bridge_test tests/bridge_test.cpp)
    target_link_libraries(ar_bridge_test PRIVATE argentroom_portable)
    add_test(NAME portable_real_render COMMAND ar_bridge_test "${CMAKE_CURRENT_SOURCE_DIR}/../../engine/spektra-core/src/main/assets/spektra")
endif()
