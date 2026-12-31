add_executable(test_solver test_solver.cpp)
target_link_libraries(test_solver PRIVATE inkflow_core)
target_compile_features(test_solver PRIVATE cxx_std_20)
add_test(NAME test_solver COMMAND test_solver)
