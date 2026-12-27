# Ordinary full-resolution CR3 integration proof. No network or fixtures in the target.
add_executable(sfraw_crx_normal_arithmetic_test
               test_crx_normal_arithmetic.cpp
               "${CMAKE_CURRENT_LIST_DIR}/../../main/cpp/raw_decoder.cpp")
target_include_directories(sfraw_crx_normal_arithmetic_test PRIVATE
                           "${CMAKE_CURRENT_LIST_DIR}/../../main/cpp")
target_compile_definitions(sfraw_crx_normal_arithmetic_test PRIVATE USE_ZLIB=1 USE_JPEG=1)
target_compile_options(sfraw_crx_normal_arithmetic_test PRIVATE -fno-fast-math -ffp-contract=off)
target_link_libraries(sfraw_crx_normal_arithmetic_test PRIVATE sfraw_public_api_test_support)
