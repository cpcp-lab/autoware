#!/usr/bin/env bash
# Build the Autoware images for the TT-02 car with docker buildx bake.
# See docker_tt02/docker-bake.hcl for the targets.

set -e

WORKSPACE_ROOT=$(cd "$(dirname "$0")/.." && pwd)

target="universe-tt02"
platform="linux/arm64" # Jetson

print_help() {
    cat <<'EOF'
Usage: build.sh [OPTIONS]
  --help/-h              Display this help message
  --devel                Build the devel image, with compilers, instead of the runtime image
  --platform PLATFORM    linux/arm64 (default) or linux/amd64
  --devel-base IMAGE     Use an existing devel image instead of building universe-devel from src/
  --runtime-base IMAGE   Use an existing runtime image instead of building universe from src/

The two bases must come from the same build of Autoware.
EOF
}

require_value() {
    if [ -z "$2" ] || [ "${2#--}" != "$2" ]; then
        echo "Option $1 requires a value." >&2
        exit 1
    fi
}

while [ $# -gt 0 ]; do
    case "$1" in
    --help | -h)
        print_help
        exit 0
        ;;
    --devel)
        target="universe-devel-tt02"
        ;;
    --platform)
        require_value "$1" "$2"
        platform="$2"
        shift
        ;;
    --devel-base)
        require_value "$1" "$2"
        export TT02_DEVEL_BASE="docker-image://$2"
        shift
        ;;
    --runtime-base)
        require_value "$1" "$2"
        export TT02_RUNTIME_BASE="docker-image://$2"
        shift
        ;;
    *)
        echo "Unknown option: $1" >&2
        print_help
        exit 1
        ;;
    esac
    shift
done

cd "$WORKSPACE_ROOT"
if { [ -z "$TT02_DEVEL_BASE" ] || [ -z "$TT02_RUNTIME_BASE" ]; } && [ ! -d src/universe ]; then
    echo "No Autoware sources in src/. Run first: vcs import src < repositories/autoware.repos" >&2
    exit 1
fi

# https://github.com/docker/buildx/issues/484
export BUILDKIT_STEP_LOG_MAX_SIZE=10000000
set -x
docker buildx bake --load --progress=plain \
    -f docker/docker-bake.hcl \
    -f docker_tt02/docker-bake.hcl \
    --set "*.platform=$platform" \
    "$target"
