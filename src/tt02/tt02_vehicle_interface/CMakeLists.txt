cmake_minimum_required(VERSION 3.14)
project(tt02_vehicle_interface)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ament_cmake_auto REQUIRED)
ament_auto_find_build_dependencies()

ament_auto_add_executable(tt02_vehicle_interface_node
  src/tt02_vehicle_interface_node.cpp
)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_command_logic test/test_command_logic.cpp)
  target_include_directories(test_command_logic PRIVATE include)
  ament_target_dependencies(test_command_logic autoware_vehicle_msgs)
endif()

ament_auto_package(INSTALL_TO_SHARE
  config
  launch
)
