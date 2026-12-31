cmake_minimum_required(VERSION 3.20)
project(quarterly_adjustment LANGUAGES CXX)

find_package(kalos CONFIG REQUIRED)
foreach(example trend adjust)
  add_executable(${example} ${example}.cpp)
  target_compile_features(${example} PRIVATE cxx_std_17)
  target_link_libraries(${example} PRIVATE kalos::kalos)
endforeach()

enable_testing()
add_test(NAME quarterly_trend COMMAND trend)
add_test(NAME quarterly_adjustment COMMAND adjust
  "${CMAKE_CURRENT_SOURCE_DIR}/../../outputs/gas.txt" gas-check.txt)
