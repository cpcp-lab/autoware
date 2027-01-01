// Autoware images for the real TT-02 car.
//
// This file extends docker/docker-bake.hcl and must be loaded together with it,
// from the repository root:
//
//   docker buildx bake -f docker/docker-bake.hcl -f docker_tt02/docker-bake.hcl --load universe-tt02
//
// By default the base images are built from src/ with the upstream targets. To use existing images:
//
//   TT02_DEVEL_BASE=docker-image://<devel image> TT02_RUNTIME_BASE=docker-image://<runtime image> \
//     docker buildx bake ...

variable "TT02_DEVEL_BASE" {
  default = "target:universe-devel"
}

variable "TT02_RUNTIME_BASE" {
  default = "target:universe"
}

variable "TT02_REGISTRY" {
  default = "ghcr.io/cpcp-lab/autoware"
}

// Keep in sync with AUTOWARE_VERSION in docker_tt02/run.sh.
variable "AUTOWARE_VERSION" {
  default = "2.1.1"
}

function "tt02_tags" {
  params = [name]
  result = ["${TT02_REGISTRY}:${name}-${ROS_DISTRO}-${AUTOWARE_VERSION}"]
}

target "_tt02" {
  dockerfile = "docker_tt02/Dockerfile"
  contexts = {
    autoware-tt02-devel   = TT02_DEVEL_BASE
    autoware-tt02-runtime = TT02_RUNTIME_BASE
  }
  args = {
    DEVEL_IMAGE   = "autoware-tt02-devel"
    RUNTIME_IMAGE = "autoware-tt02-runtime"
    ROS_DISTRO    = ROS_DISTRO
  }
}

// To run on the car
target "universe-tt02" {
  inherits = ["_tt02"]
  target   = "runtime"
  tags     = tt02_tags("universe-tt02")
}

// To build src/tt02 on the car
target "universe-devel-tt02" {
  inherits = ["_tt02"]
  target   = "devel"
  tags     = tt02_tags("universe-devel-tt02")
}
