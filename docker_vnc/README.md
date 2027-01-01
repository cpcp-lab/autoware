# Autoware Docker Images Extended with VNC Environment

These scripts add an XFCE desktop served by TigerVNC on top of the Autoware images,
so that GUI tools such as RViz can be used through a VNC client (e.g. on macOS)
or a web browser (noVNC).
The Autoware images are built from `src/` with the upstream Dockerfiles in `docker/`,
together with the scenario simulator and the cpcp-lab forks.

Run all commands from the repository root.

## Images

| Image (`ghcr.io/cpcp-lab/autoware:`)  | Base target (`docker/docker-bake.hcl`) | Notes                                 |
| ------------------------------------- | -------------------------------------- | ------------------------------------- |
| `universe-vnc-jazzy-2.1.1`            | `universe`                             | Runtime, no CUDA                      |
| `universe-cuda-vnc-jazzy-2.1.1`       | `universe-cuda`                        | Runtime, CUDA                         |
| `universe-devel-vnc-jazzy-2.1.1`      | `universe-devel`                       | Devel (build tools included), no CUDA |
| `universe-devel-cuda-vnc-jazzy-2.1.1` | `universe-devel-cuda`                  | Devel (build tools included), CUDA    |
| `universe-tt02-vnc-jazzy-2.1.1`       | `universe`                             | Runtime, no CUDA, TT-02 car           |
| `universe-devel-tt02-vnc-jazzy-2.1.1` | `universe-devel`                       | Devel, no CUDA, TT-02 car             |

The version (`2.1.1`) is set by `AUTOWARE_VERSION` in `docker_vnc/docker-bake.hcl` and in `docker_vnc/run.sh`.

## Build

`build.sh` runs `docker buildx bake` with `docker/docker-bake.hcl` and `docker_vnc/docker-bake.hcl`.
By default, the base images are built from `src/` (this takes hours the first time; later builds reuse the build cache).
Import the repositories first:

```bash
vcs import src < repositories/autoware.repos
vcs import src < repositories/simulator.repos
```

```bash
# Runtime image with CUDA (default)
./docker_vnc/build.sh

# Runtime image without CUDA (e.g. on macOS)
./docker_vnc/build.sh --no-cuda

# Devel image without CUDA
./docker_vnc/build.sh --devel --no-cuda
```

| Option                | Description                                                                                         |
| --------------------- | --------------------------------------------------------------------------------------------------- |
| `--no-cuda`           | Build the image without CUDA (default: with CUDA)                                                   |
| `--devel`             | Build the devel image instead of the runtime image                                                  |
| `--use-upstream-base` | Use the pre-built upstream images (`ghcr.io/autowarefoundation/autoware:<target>-jazzy-2.1.1`) as the base instead of building it from `src/` |
| `--tt02`              | Add the packages of the TT-02 car (always without CUDA)                                             |
| `--base IMAGE`        | Use an existing image as the base, e.g. a VNC image built before, instead of building Autoware from `src/` |
| `--platform`          | `linux/amd64` or `linux/arm64` (default: current platform)                                          |
| `--ros-distro`        | ROS distribution (default: `jazzy`)                                                                 |

With `--use-upstream-base`, the build takes only a few minutes,
but the images include neither the scenario simulator nor the cpcp-lab forks.

The bake targets can also be used directly:

```bash
docker buildx bake -f docker/docker-bake.hcl -f docker_vnc/docker-bake.hcl --load universe-vnc
```

## Run

```bash
# Start the runtime image (CUDA is disabled automatically on macOS)
./docker_vnc/run.sh

# Start the devel image
./docker_vnc/run.sh --devel
```

Then connect a VNC client to `localhost:5901` (password: `ubuntu`),
or open <http://localhost:6080/vnc.html?autoconnect=1&resize=remote> in a web browser (noVNC).
With `resize=remote`, the desktop follows the size of the browser window.

The connections are not encrypted. To use the desktop from another machine,
forward the port over SSH (e.g. `ssh -L 6080:localhost:6080 HOST`) rather than exposing it.
A terminal opened on the desktop has the ROS 2 and Autoware environment set up.

### Mounted directories

| Host                                                    | Container                     |
| ------------------------------------------------------- | ----------------------------- |
| Current directory (or `--workspace DIR`)                | `/workspace`                  |
| `autoware_data/` in the workspace (or `--data-path DIR`) | `/home/aw/autoware_data`      |
| `--map-path DIR` (read-only)                            | `/home/aw/autoware_data/maps` |

Place maps under `autoware_data/maps/` and ML models under `autoware_data/ml_models/`,
following the layout of the upstream Autoware images. For example:

```bash
ros2 launch autoware_launch planning_simulator.launch.xml \
  vehicle_model:=sample_vehicle sensor_model:=sample_sensor_kit \
  map_path:=/home/aw/autoware_data/maps/sample-map-planning
```

### DDS configuration

The CycloneDDS configuration is chosen in this order:

1. The file given with `--dds-config FILE`
2. `docker_vnc/cyclonedds.xml` in the workspace, if it exists
3. The default configuration in the image (`/home/aw/cyclonedds.xml`, loopback only)

`cyclonedds-lb-docker.xml` is meant for talking to ROS nodes on the host (e.g. MATLAB) and contains
addresses specific to Docker Desktop.
To talk to ROS nodes on the host, use this configuration together with the host network and the same domain ID:

```bash
# Modify cyclonedds-lb-docker.xml according to your network environment
./docker_vnc/run.sh --net-host --domain-id 25 --dds-config docker_vnc/cyclonedds-lb-docker.xml
```

### TT-02 planning simulator with the interface to the VESC

The images built with `--tt02` (stage `tt02` of the [`Dockerfile`](Dockerfile)) simulate the TT-02 car through
the nodes that run on the real one, up to the commands to the VESC:

```text
Autoware -> tt02_vehicle_interface -> ackermann_mux -> ackermann_to_vesc -> simulated car
   ^------------------- pose, speed, steering angle -------------------------------'
```

The packages in [`repositories/tt02.repos`](../repositories/tt02.repos) are downloaded during the build.
`src/` must contain `autoware_launch`, for the vehicle model and the sensor kit.

```bash
# Build on an existing VNC image (without --base, Autoware is built from src/)
./docker_vnc/build.sh --devel --tt02 --base ghcr.io/cpcp-lab/autoware:universe-devel-vnc-jazzy-2.1.1

# Run. On macOS, add: --dds-config docker_vnc/cyclonedds-small-rcvbuf.xml
./docker_vnc/run.sh --image ghcr.io/cpcp-lab/autoware:universe-devel-tt02-vnc-jazzy-2.1.1 \
  --launch docker_vnc/launch/ps_tt02.launch.py -- use_vehicle_interface:=true
```

To drive, set the initial pose and the goal, enable "Autoware Control", and select "Auto".

By default, the steering parameters are not those of the car, whose provisional values do not allow it to
follow the curves of `ishii_room_wide`. To use the file of the car, add
`vesc_param_file:=/opt/tt02/tt02_vehicle_interface/share/tt02_vehicle_interface/config/vesc.param.yaml`.

After changing `src/tt02`, the vehicle model or the sensor kit, build the image again. Autoware is not rebuilt.

### Connecting to Autoware on another computer

The images contain [`zenoh-bridge-ros2dds`](https://github.com/eclipse-zenoh/zenoh-plugin-ros2dds), which
carries the ROS topics and services over one TCP connection. It also works on macOS, where DDS cannot
reach other computers from the container. In a terminal on the desktop:

```bash
zenoh-bridge-ros2dds -e tcp/<IP address>:7447
```

The same bridge must be listening on the other computer; see [`docker_tt02`](../docker_tt02/README.md).

### Running a launch file at startup

`--launch FILE` mounts the file into the container and runs it with `ros2 launch` after the desktop starts.
Arguments after `--` are passed to `ros2 launch`:

```bash
./docker_vnc/run.sh --launch my_launch.xml -- vehicle_model:=sample_vehicle
```

Without `--launch`, arguments after `--` are run as the command in the container (default: `bash`).

### Other options

| Option                | Description                                                 |
| --------------------- | ----------------------------------------------------------- |
| `--geometry WxH`      | VNC desktop resolution (default: `1920x1200`)                |
| `--display N`         | VNC display number; the port is `5900 + N` (default: `1`)   |
| `--password PASS`     | VNC password (default: `ubuntu`)                             |
| `--novnc-port PORT`   | Port of the noVNC web client (default: `6080`)              |
| `--x11`               | Use the host X server instead of VNC (Linux only)            |
| `--no-nvidia`         | Disable NVIDIA GPU support (default on macOS)                |
| `--image IMAGE`       | Use another Docker image                                    |
| `--pull-latest-image` | Pull the image before starting                              |

Run `./docker_vnc/run.sh --help` or `./docker_vnc/build.sh --help` for the full list of options.
