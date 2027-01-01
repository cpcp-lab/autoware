# syntax=docker/dockerfile:1
# check=skip=InvalidDefaultArgInFrom,UndefinedVar
# Adds an XFCE desktop served by TigerVNC (and noVNC for web browsers) on top
# of an Autoware image (stage vnc), and the packages of the TT-02 car (stage tt02).
# Build with docker_vnc/docker-bake.hcl, which sets BASE_IMAGE and the stage.
ARG BASE_IMAGE

FROM ${BASE_IMAGE} AS vnc
SHELL ["/bin/bash", "-o", "pipefail", "-c"]
ARG ROS_DISTRO

USER root
RUN --mount=type=cache,id=apt-cache-${ROS_DISTRO},target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=apt-lists-${ROS_DISTRO},target=/var/lib/apt/lists,sharing=locked \
    apt-get update && \
    DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    xfce4 \
    xfce4-terminal \
    thunar \
    gnome-themes-extra \
    dbus-x11 \
    tigervnc-standalone-server \
    tigervnc-common \
    tigervnc-tools \
    novnc \
    python3-websockify && \
    ln -sf vnc.html /usr/share/novnc/index.html

# Desktop settings for the aw user. The entrypoint's usermod also updates
# the ownership of these files when it remaps the UID.
COPY --chown=${USERNAME}:${USERNAME} --chmod=755 docker_vnc/files/vnc/xstartup /home/${USERNAME}/.vnc/xstartup
COPY --chown=${USERNAME}:${USERNAME} docker_vnc/files/vnc/xsettings.xml \
    /home/${USERNAME}/.config/xfce4/xfconf/xfce-perchannel-xml/xsettings.xml
COPY --chown=${USERNAME}:${USERNAME} --chmod=755 docker_vnc/files/vnc/Terminal.desktop /home/${USERNAME}/Desktop/Terminal.desktop

# Terminals opened on the desktop get the ROS and Autoware environment.
# (The upstream entrypoint sources /opt/autoware only in runtime images.)
# Lines that exist already, because the base is itself a VNC image, are not added again.
RUN bashrc="/home/${USERNAME}/.bashrc"; \
    for line in \
      'source "/opt/ros/${ROS_DISTRO}/setup.bash"' \
      '[ -f /opt/autoware/setup.bash ] && source /opt/autoware/setup.bash'; do \
      grep -qxF "$line" "$bashrc" || printf '\n%s\n' "$line" >>"$bashrc"; \
    done

# Zenoh bridge, to connect RViz to Autoware on another computer (see docker_tt02/README.md).
# Checksums from the GitHub release. Keep in sync with docker_tt02/Dockerfile.
ARG TARGETARCH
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

COPY --chmod=755 docker_vnc/files/start-vnc.sh /usr/local/bin/start-vnc.sh

# Keep the upstream entrypoint: it runs as root, remaps the aw user to
# HOST_UID/HOST_GID, tunes the network for DDS, and drops to aw.
USER root
EXPOSE 5901 6080
CMD ["/usr/local/bin/start-vnc.sh"]

# --- TT-02 car, on top of the VNC image ---
# The nodes of the car up to the commands to the VESC, and a simulated car:
#   Autoware -> tt02_vehicle_interface -> ackermann_mux -> ackermann_to_vesc -> simulated car
# Adds /opt/tt02_external (vesc_msgs, vesc_ackermann, ackermann_mux) and /opt/tt02 (packages in
# src/tt02, vehicle model and sensor kit). The driver of the VESC is not included.
FROM vnc AS tt02
SHELL ["/bin/bash", "-o", "pipefail", "-c"]
ARG ROS_DISTRO
# Otherwise the builds below, run by root, leave a cache that the aw user cannot write.
ARG CCACHE_DISABLE=1

COPY repositories/tt02.repos /opt/tt02_external_src/
RUN cd /opt/tt02_external_src && vcs import . < tt02.repos

RUN --mount=type=cache,id=apt-cache-${ROS_DISTRO},target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=apt-lists-${ROS_DISTRO},target=/var/lib/apt/lists,sharing=locked \
    apt-get update && \
    . "/opt/ros/${ROS_DISTRO}/setup.sh" && \
    . /opt/autoware/setup.sh && \
    rosdep install -y --from-paths /opt/tt02_external_src --ignore-src --rosdistro "${ROS_DISTRO}" \
      --skip-keys serial_driver && \
    cd /tmp && \
    colcon build \
      --base-paths /opt/tt02_external_src \
      --install-base /opt/tt02_external \
      --packages-select vesc_msgs vesc_ackermann ackermann_mux \
      --cmake-args -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF && \
    rm -rf build log

# The vehicle model and the sensor kit are built here too, so that changing them does not rebuild
# the whole Autoware.
COPY src/tt02 /opt/tt02_src/tt02
COPY src/launcher/autoware_launch/vehicle/tt02_vehicle_launch /opt/tt02_src/tt02_vehicle_launch
COPY src/launcher/autoware_launch/sensor_kit/simple_sensor_kit_launch /opt/tt02_src/simple_sensor_kit_launch
RUN --mount=type=cache,id=apt-cache-${ROS_DISTRO},target=/var/cache/apt,sharing=locked \
    --mount=type=cache,id=apt-lists-${ROS_DISTRO},target=/var/lib/apt/lists,sharing=locked \
    apt-get update && \
    . "/opt/ros/${ROS_DISTRO}/setup.sh" && \
    . /opt/autoware/setup.sh && \
    . /opt/tt02_external/setup.sh && \
    rosdep install -y --from-paths /opt/tt02_src --ignore-src --rosdistro "${ROS_DISTRO}" \
      --skip-keys vesc_driver && \
    cd /tmp && \
    colcon build \
      --base-paths /opt/tt02_src \
      --install-base /opt/tt02 \
      --cmake-args -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF && \
    rm -rf build log

# /opt/tt02/setup.bash also loads ROS, Autoware and /opt/tt02_external
COPY docker_vnc/launch/ps_tt02.launch.py /opt/tt02/launch/
RUN line='source /opt/tt02/setup.bash'; bashrc="/home/${USERNAME}/.bashrc"; \
    grep -qxF "$line" "$bashrc" || echo "$line" >>"$bashrc"
