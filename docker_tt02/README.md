# Docker images for the TT-02 car

Images to run Autoware on the car (Jetson Orin NX). They contain no desktop: RViz runs on another
computer, which connects through a [Zenoh bridge](https://github.com/eclipse-zenoh/zenoh-plugin-ros2dds).

```text
Car (Jetson)                                   Operator PC
 Autoware, sensor and VESC drivers              RViz
   | CycloneDDS, on the loopback only             | CycloneDDS
 zenoh-bridge-ros2dds :7447  <--- TCP, Wi-Fi ---  zenoh-bridge-ros2dds
```

| Image | Use |
| --- | --- |
| `universe-tt02` | Run on the car |
| `universe-devel-tt02` | Build `src/tt02` on the car |

On top of the Autoware image, they add:

- `/opt/tt02_external`: `livox_ros_driver2`, `vesc` and `ackermann_mux`
- `/opt/tt02`: the packages in [`src/tt02`](../src/tt02)
- Livox-SDK2 and `zenoh-bridge-ros2dds`, in `/usr/local`

`vesc` and `ackermann_mux` are downloaded during the build, as specified in
[`repositories/tt02.repos`](../repositories/tt02.repos). Local changes in `src/vehicle/external` are
not used.

## Build

On an arm64 computer, e.g. a Mac:

```bash
vcs import src < repositories/autoware.repos
docker_tt02/build.sh           # runtime image
docker_tt02/build.sh --devel   # devel image
```

This also builds the whole Autoware if it is not in the build cache. To build on existing images:

```bash
docker_tt02/build.sh --devel-base <universe-devel image> --runtime-base <universe image>
```

Copy the image to the car through a registry, or directly:

```bash
docker save ghcr.io/cpcp-lab/autoware:universe-tt02-jazzy-2.1.1 | gzip | ssh <car> 'gunzip | docker load'
```

## Run

On the car. Only `run.sh` and the maps are needed there, not the repository.

```bash
./run.sh --map-path <directory of the maps>
```

- The container is named `tt02`. Open another shell with `docker exec -it -u aw tt02 bash`.
- It runs with `--privileged --net=host`, and raises kernel settings of the car such as
  `net.core.rmem_max`, until the next reboot.
- Connect the VESC before starting the container.

### Operator PC

Start a [`docker_vnc`](../docker_vnc) container, and run the bridge in a terminal on its desktop. It must
run in the same container as RViz, but needs neither `--net-host` nor a published port.

```bash
zenoh-bridge-ros2dds -e tcp/<IP address of the car>:7447
```

Then start RViz in another terminal. Do not run the planning simulator in this container.

```bash
rviz2 -d $(ros2 pkg prefix --share autoware_launch)/rviz/autoware.rviz
```

[`zenoh-bridge.json5`](zenoh-bridge.json5) selects the topics: raw point clouds and images are not sent to
the PC, and control commands, localization, sensor data and TF are not accepted from it.

## Safety

- The bridge has no authentication. Anyone on the network can operate the car.
- The car keeps driving when the connection to the PC is lost. Stop buttons in RViz do not replace an
  emergency stop on the car.

## Not done yet

- Launch file for the real car, and network settings of the Mid-360
- Camera driver, and GPU support (CUDA)
- Test on a Jetson
