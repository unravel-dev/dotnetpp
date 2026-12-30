SET(CMAKE_BUILD_RPATH_USE_ORIGIN TRUE)

# A single unified suite runs on both backends.
set(libsrc main.cpp dotnetpp_suite.cpp dotnetpp_suite.h)
set(backend_libs dotnetpp)

set(target_name monopp_test)

add_executable (${target_name} ${libsrc})

target_link_libraries(${target_name} PUBLIC ${backend_libs} suitepp)

set_target_properties(${target_name} PROPERTIES
    CXX_STANDARD 14
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO

)

# A native library that managed code imports, and an assembly, each in a folder only a domain's search paths name.
set(search_path_native_dir ${CMAKE_CURRENT_BINARY_DIR}/search_path/native)
set(search_path_library_dir ${CMAKE_CURRENT_BINARY_DIR}/search_path/library)
file(MAKE_DIRECTORY ${search_path_library_dir})
add_library(dotnetpp_tests_native MODULE search_path_native.cpp)
set_target_properties(dotnetpp_tests_native PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${search_path_native_dir}
    LIBRARY_OUTPUT_DIRECTORY_DEBUG ${search_path_native_dir}
    LIBRARY_OUTPUT_DIRECTORY_RELEASE ${search_path_native_dir}
    LIBRARY_OUTPUT_DIRECTORY_RELWITHDEBINFO ${search_path_native_dir}
)
add_dependencies(${target_name} dotnetpp_tests_native)

target_compile_definitions(${target_name} PUBLIC
    DATA_DIR="${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/"
    SEARCH_PATH_NATIVE_DIR="${search_path_native_dir}"
    SEARCH_PATH_LIBRARY_DIR="${search_path_library_dir}"
)


include(target_warning_support)
set_warning_level(${target_name} ultra)

include(target_code_style_support)
set_code_style(${target_name} lower_case check_headers "${extra_flags}")

enable_testing()
add_test(NAME ${target_name} COMMAND ${target_name})

# Performance harness (not a ctest - run manually and compare backends).
set(perf_target monopp_perf)
add_executable(${perf_target} dotnetpp_perf.cpp)
target_link_libraries(${perf_target} PUBLIC ${backend_libs})
set_target_properties(${perf_target} PROPERTIES
    CXX_STANDARD 14
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO
)
target_compile_definitions(${perf_target} PUBLIC DATA_DIR="${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/")
set_warning_level(${perf_target} ultra)
set_code_style(${perf_target} lower_case check_headers "${extra_flags}")

file(GLOB_RECURSE libsharp *.cs)

add_custom_target(copy_resources ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/managed ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/managed)
