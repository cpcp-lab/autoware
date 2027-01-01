# TT-02 packages

ROS packages and settings to run the real TT-02 car. Unlike the rest of `src/`, this directory is
managed in this repository.

- [`tt02_vehicle_interface`](tt02_vehicle_interface): interface between Autoware and the VESC
- [`tt02_vehicle_simulator`](tt02_vehicle_simulator): simulated car driven by the commands to the VESC.
  Used by the [VNC images for the TT-02](../../docker_vnc/README.md)

| What | Where |
| --- | --- |
| Packages and settings for the real car | here |
| VESC driver and command multiplexer | [`repositories/tt02.repos`](../../repositories/tt02.repos) |
| Vehicle model and sensor kit | branch `tt02` of `cpcp-lab/autoware_launch`, in [`repositories/autoware.repos`](../../repositories/autoware.repos) |
| Planning simulator | [`docker_vnc/launch/ps_tt02.launch.py`](../../docker_vnc/launch/ps_tt02.launch.py) |

## Setup

At the root of the repository:

```bash
vcs import src < repositories/autoware.repos
vcs import src < repositories/tt02.repos
```

Install the dependencies in the container before building:

```bash
sudo apt-get update
sudo apt-get install ros-jazzy-ackermann-msgs ros-jazzy-serial-driver ros-jazzy-asio-cmake-module
```

`rosdep` does not install `ros-jazzy-asio-cmake-module`, without which `vesc_driver` fails to build.

```bash
colcon build --symlink-install --packages-up-to tt02_vehicle_interface
```

## Livox Mid-360 driver

`livox_ros_driver2` is not in `tt02.repos`, because it has no `package.xml` until its `build.sh` is
run, and makes `colcon build` fail. It is built with Livox-SDK2 in the image for the car; see
[`docker_tt02/README.md`](../../docker_tt02/README.md).

Do not run its `build.sh` in this workspace: it deletes `../../build` and `../../install`, seen from
the directory of the driver.
