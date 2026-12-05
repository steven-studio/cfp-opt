# The headers compile on their own, with warnings as errors, and also as a consumer
# built with -fno-rtti -fno-exceptions (as LLVM/MLIR code is) compiles them.
set(CFP_TEST_WARNINGS -Wall -Wextra -Wpedantic -Werror)

add_executable(cfp-core-compile-test CompileTest.cpp)
target_link_libraries(cfp-core-compile-test PRIVATE cfp::core)
target_compile_options(cfp-core-compile-test PRIVATE ${CFP_TEST_WARNINGS})
add_test(NAME cfp-core-compile COMMAND cfp-core-compile-test)

add_executable(cfp-core-compile-test-nortti CompileTest.cpp)
target_link_libraries(cfp-core-compile-test-nortti PRIVATE cfp::core)
target_compile_options(cfp-core-compile-test-nortti PRIVATE ${CFP_TEST_WARNINGS}
  -fno-rtti -fno-exceptions)
add_test(NAME cfp-core-compile-nortti COMMAND cfp-core-compile-test-nortti)

add_executable(cfp-core-partition-test PartitionTest.cpp)
target_link_libraries(cfp-core-partition-test PRIVATE cfp::core)
target_compile_options(cfp-core-partition-test PRIVATE ${CFP_TEST_WARNINGS})
add_test(NAME cfp-core-partition COMMAND cfp-core-partition-test)
