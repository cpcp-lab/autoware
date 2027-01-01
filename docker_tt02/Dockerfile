# syntax=docker/dockerfile:1
# check=skip=InvalidDefaultArgInFrom,UndefinedVar
# Adds what the real TT-02 car needs on top of the Autoware images:
#   /opt/tt02_external  livox_ros_driver2, vesc, ackermann_mux
#   /opt/tt02           packages in src/tt02
#   /usr/local          Livox-SDK2, zenoh-bridge-ros2dds
# Build with docker_tt02/docker-bake.hcl, which sets the base images.
ARG DEVEL_IMAGE
ARG RUNTIME_IMAGE

# --- Development image, which also builds the files for the runtime image ---
FROM ${DEVEL_IMAGE} AS devel
SHELL ["/bin/bash", "-o", "pipefail", "-c"]
ARG ROS_DISTRO
ARG TARGETARCH
# Otherwise the builds below, run by root, leave a cache that the aw user cannot write.
ARG CCACHE_DISABLE=1

USER root

# Zenoh bridge. Checksums from the GitHub release. Keep in sync with docker_vnc/Dockerfile.
ARG ZENOH_BRIDGE_VERSION=1.10.2
ARG ZENOH_BRIDGE_SHA256_ARM64=af4ee9ee4b442a88dcff9051c56ff853025efbaf6ffb8405f7bc24a761b7b9da
ARG ZENOH_BRIDGE_SHA256_AMD64=d6c3ff1c6886b9a284dd2b192a0acbdd5240aea266ad07e8febfcc0b6bce06bc
RUN case "${TARGETARCH}" in \
      arm64) arch=aarch64; sha256="${ZENOH_BRIDGE_SHA256_ARM64}" ;; \
      amd64) arch=x86_64; sha256="${ZENOH_BRIDGE_SHA256_AMD64}" ;; \
      *) echo "Unsupported architecture: ${TARGETARCH}" >&2; exit 1 ;; \
    esac && \
    curl -fsSL --retry 3 -o /tmp/zenoh.zip "https://github.com/eclipse-zenoh/zenoh-plugin-ros2dds/releases/download/${ZENOH_BRIDGE_VERSION}/zenoh-plugin-ros2dds-${ZENOH_BRIDGE_VERSION}-${arch}-unknown-linux-gnu-standalone.zip" && \
    echo "${sha256}  /tmp/zenoh.zip" | sha256sum -c - && \
    python3 -m zipfile -e /tmp/zenoh.zip /tmp/zenoh && \
    install -m 755 /tmp/zenoh/zenoh-bridge-ros2dds /usr/local/bin/ && \
    rm -rf /tmp/zenoh /tmp/zenoh.zip

# Livox-SDK2 v1.3.1. Also staged in /opt/livox_sdk to be copied to the runtime image.
# Its headers lack <cstdint>, which GCC 13 requires.
ARG LIVOX_SDK2_COMMIT=f5d9375f84efe2b15bc0a052d3e18482ed13adf4
RUN git init -q /tmp/livox_sdk && cd /tmp/livox_sdk && \
    git fetch -q --depth 1 https://github.com/Livox-SDK/Livox-SDK2.git "${LIVOX_SDK2_COMMIT}" && \
    git checkout -q FETCH_HEAD && \
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS="-include cstdint" && \
    cmake --build build -j "$(nproc)" && \
    cmake --install build && \
    DESTDIR=/opt/livox_sdk cmake --install build && \
    ldconfig && \
    rm -rf /tmp/livox_sdk

# Sources of the external packages. livox_ros_driver2 1.2.6 gets its package.xml and launch files
# here instead of by its build.sh, which deletes the build and install directories of the workspace.
ARG LIVOX_DRIVER_COMMIT=13eb05e4e6dd7a765b934d0c5fd6236676a57b49
COPY repositories/tt02.repos /opt/tt02_external_src/
RUN cd /opt/tt02_external_src && \
    vcs import . < tt02.repos && \
    git init -q livox_ros_driver2 && cd livox_ros_driver2 && \
    git fetch -q --depth 1 https://github.com/Livox-SDK/livox_ros_driver2.git "${LIVOX_DRIVER_COMMIT}" && \
    git checkout -q FETCH_HEAD && \
    cp package_ROS2.xml package.xml && \
    cp -r launch_ROS2 launch

# asio_cmake_module is needed by serial_driver, but rosdep does not install it.
RUN --mount=type=cache,id=apt-cache-${ROS_DISTRO},target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=apt-lists-${ROS_DISTRO},target=/var/lib/apt/lists,sharing=locked \
    apt-get update && \
    apt-get install -y --no-install-recommends "ros-${ROS_DISTRO}-asio-cmake-module" && \
    . "/opt/ros/${ROS_DISTRO}/setup.sh" && \
    . /opt/autoware/setup.sh && \
    rosdep install -y --from-paths /opt/tt02_external_src --ignore-src --rosdistro "${ROS_DISTRO}"

RUN . "/opt/ros/${ROS_DISTRO}/setup.sh" && \
    . /opt/autoware/setup.sh && \
    cd /tmp && \
    colcon build \
      --base-paths /opt/tt02_external_src \
      --install-base /opt/tt02_external \
      --cmake-args -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
        -DROS_EDITION=ROS2 "-DDISTRO_ROS=${ROS_DISTRO}" && \
    rm -rf build log

# Packages of this repository. src/tt02 may contain no package.
COPY src/tt02 /opt/tt02_src
RUN --mount=type=cache,id=apt-cache-${ROS_DISTRO},target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=apt-lists-${ROS_DISTRO},target=/var/lib/apt/lists,sharing=locked \
    apt-get update && \
    . "/opt/ros/${ROS_DISTRO}/setup.sh" && \
    . /opt/autoware/setup.sh && \
    . /opt/tt02_external/setup.sh && \
    rosdep install -y --from-paths /opt/tt02_src --ignore-src --rosdistro "${ROS_DISTRO}" && \
    mkdir -p /opt/tt02 && \
    cd /tmp && \
    colcon build \
      --base-paths /opt/tt02_src \
      --install-base /opt/tt02 \
      --cmake-args -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF && \
    rm -rf build log

COPY docker_tt02/cyclonedds.xml docker_tt02/zenoh-bridge.json5 /etc/tt02/
COPY --chmod=755 docker_tt02/files/start-tt02.sh /usr/local/bin/
COPY docker_tt02/files/setup.bash /etc/tt02/
ENV CYCLONEDDS_URI=file:///etc/tt02/cyclonedds.xml
# dialout: serial port of the VESC; video: cameras
RUN usermod -aG dialout,video "${USERNAME}" && \
    echo 'source /etc/tt02/setup.bash' >>"/home/${USERNAME}/.bashrc"
ENTRYPOINT ["/docker-entrypoint.sh"]
CMD ["/usr/local/bin/start-tt02.sh"]

# --- Runtime image for the car ---
FROM ${RUNTIME_IMAGE} AS runtime
SHELL ["/bin/bash", "-o", "pipefail", "-c"]
ARG ROS_DISTRO

USER root
COPY --parents --from=devel /opt/./tt02_external_src/**/package.xml /opt/./tt02_src /tmp/packages/
RUN --mount=type=cache,id=apt-cache-${ROS_DISTRO},target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=apt-lists-${ROS_DISTRO},target=/var/lib/apt/lists,sharing=locked \
    apt-get update && \
    . "/opt/ros/${ROS_DISTRO}/setup.sh" && \
    . /opt/autoware/setup.sh && \
    rosdep install -y --from-paths /tmp/packages --ignore-src --rosdistro "${ROS_DISTRO}" \
      --dependency-types=exec && \
    rm -rf /tmp/packages

COPY --from=devel /usr/local/bin/zenoh-bridge-ros2dds /usr/local/bin/
COPY --from=devel /opt/livox_sdk/ /
COPY --from=devel /opt/tt02_external /opt/tt02_external
COPY --from=devel /opt/tt02 /opt/tt02
RUN ldconfig

COPY docker_tt02/cyclonedds.xml docker_tt02/zenoh-bridge.json5 /etc/tt02/
COPY --chmod=755 docker_tt02/files/start-tt02.sh /usr/local/bin/
COPY docker_tt02/files/setup.bash /etc/tt02/
ENV CYCLONEDDS_URI=file:///etc/tt02/cyclonedds.xml
RUN usermod -aG dialout,video "${USERNAME}" && \
    echo 'source /etc/tt02/setup.bash' >>"/home/${USERNAME}/.bashrc"
ENTRYPOINT ["/docker-entrypoint.sh"]
CMD ["/usr/local/bin/start-tt02.sh"]
