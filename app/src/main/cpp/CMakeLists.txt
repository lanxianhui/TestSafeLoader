cmake_minimum_required(VERSION 3.22.1)
project("safeloader_demo" C)

# 1. 编译主加载器 libsafeloader.so
add_library(safeloader SHARED safe_loader.c)
target_link_libraries(safeloader log dl)

# 2. 编译正常测试库 libcrash_ok.so (TEST_MODE=0)
add_library(crash_ok SHARED crash_test.c)
target_compile_definitions(crash_ok PRIVATE TEST_MODE=0)
target_link_libraries(crash_ok log)

# 3. 编译 dlopen 崩溃测试库 libcrash_dlopen.so (TEST_MODE=1)
add_library(crash_dlopen SHARED crash_test.c)
target_compile_definitions(crash_dlopen PRIVATE TEST_MODE=1)
target_link_libraries(crash_dlopen log)

# 4. 编译 JNI_OnLoad 崩溃测试库 libcrash_onload.so (TEST_MODE=2)
add_library(crash_onload SHARED crash_test.c)
target_compile_definitions(crash_onload PRIVATE TEST_MODE=2)
target_link_libraries(crash_onload log)
