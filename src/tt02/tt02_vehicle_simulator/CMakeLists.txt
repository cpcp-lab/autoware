cmake_minimum_required(VERSION 3.14)
project(tt02_vehicle_simulator)

find_package(ament_cmake_auto REQUIRED)
ament_auto_find_build_dependencies()

install(PROGRAMS scripts/tt02_vehicle_simulator_node.py
  DESTINATION lib/${PROJECT_NAME}
)

ament_auto_package(INSTALL_TO_SHARE
  config
  launch
)
