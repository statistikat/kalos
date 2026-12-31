cmake_minimum_required(VERSION 3.20)
project(quarterly_trend LANGUAGES CXX)

find_package(kalos CONFIG REQUIRED)
add_executable(trend trend.cpp)
target_compile_features(trend PRIVATE cxx_std_17)
target_link_libraries(trend PRIVATE kalos::kalos)

enable_testing()
add_test(NAME quarterly_trend COMMAND trend)
