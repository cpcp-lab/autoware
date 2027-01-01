#!/usr/bin/env bash
# Run the Autoware container on the TT-02 car (images built by docker_tt02/build.sh).
# This script works alone: the repository is needed on the car only with --workspace.

set -e

# Keep in sync with docker_tt02/docker-bake.hcl
AUTOWARE_VERSION="2.1.1"
ROS_DISTRO_TAG="jazzy"

image=""
prefix="universe-tt02"
workspace=""
map_path=""
domain_id=""
bridge=1
vesc="/dev/ttyACM0"

print_help() {
    cat <<'EOF'
Usage: run.sh [OPTIONS] [-- COMMAND...]
  --help/-h          Display this help message
  --devel            Use the devel image
  --image IMAGE      Use another image
  --workspace DIR    Mount the repository into /workspace
  --map-path DIR     Mount the maps into /home/aw/autoware_data/maps (read-only)
  --domain-id ID     Set ROS_DOMAIN_ID
  --vesc DEVICE      Serial port of the VESC, checked before starting (default: /dev/ttyACM0)
  --no-bridge        Do not start the Zenoh bridge

COMMAND is run in the container (default: bash).
EOF
}

require_value() {
    if [ -z "$2" ] || [ "${2#--}" != "$2" ]; then
        echo "Option $1 requires a value." >&2
        exit 1
    fi
}

abs_dir() {
    if [ ! -d "$1" ]; then
        echo "Not a directory: $1" >&2
        return 1
    fi
    (cd "$1" && pwd)
}

while [ $# -gt 0 ]; do
    case "$1" in
    --help | -h)
        print_help
        exit 0
        ;;
    --devel)
        prefix="universe-devel-tt02"
        ;;
    --image)
        require_value "$1" "$2"
        image="$2"
        shift
        ;;
    --workspace)
        require_value "$1" "$2"
        workspace=$(abs_dir "$2")
        shift
        ;;
    --map-path)
        require_value "$1" "$2"
        map_path=$(abs_dir "$2")
        shift
        ;;
    --domain-id)
        require_value "$1" "$2"
        domain_id="$2"
        shift
        ;;
    --vesc)
        require_value "$1" "$2"
        vesc="$2"
        shift
        ;;
    --no-bridge)
        bridge=0
        ;;
    --)
        shift
        break
        ;;
    *)
        echo "Unknown option: $1" >&2
        print_help
        exit 1
        ;;
    esac
    shift
done

if [ -z "$image" ]; then
    image="ghcr.io/cpcp-lab/autoware:${prefix}-${ROS_DISTRO_TAG}-${AUTOWARE_VERSION}"
fi
if [ ! -e "$vesc" ]; then
    echo "WARN: $vesc not found. Connect the VESC before starting: devices added later are not visible." >&2
fi

# --privileged gives access to the devices, and lets the entrypoint tune the network for DDS.
# With --net=host, this changes the kernel settings (net.core.rmem_max etc.) of the host.
args=(--rm --privileged --net=host --name tt02
    -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)"
    -e TT02_BRIDGE="$bridge")
if [ -t 0 ]; then args+=(-it); fi
if [ -n "$domain_id" ]; then args+=(-e ROS_DOMAIN_ID="$domain_id"); fi
if [ -n "$workspace" ]; then args+=(-v "${workspace}:/workspace" -w /workspace); fi
if [ -n "$map_path" ]; then args+=(-v "${map_path}:/home/aw/autoware_data/maps:ro"); fi

set -x
docker run "${args[@]}" "$image" /usr/local/bin/start-tt02.sh "$@"
