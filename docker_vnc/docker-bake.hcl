// VNC-enabled Autoware images.
//
// This file extends docker/docker-bake.hcl and must be loaded together with it,
// from the repository root:
//
//   docker buildx bake -f docker/docker-bake.hcl -f docker_vnc/docker-bake.hcl --load vnc-devel
//
// Groups: vnc-devel (devel images), vnc-runtime (runtime images), vnc (all).
// The images of the TT-02 car (universe-devel-tt02-vnc, universe-tt02-vnc) are not in the groups.
//
// By default the base images are built from src/ with the upstream targets
// (run `vcs import src < repositories/autoware.repos` and
// `vcs import src < repositories/simulator.repos` first).
// Set VNC_BASE_SOURCE=registry to add the VNC layer on top of the pre-built
// upstream images on GHCR instead:
//
//   VNC_BASE_SOURCE=registry docker buildx bake -f docker/docker-bake.hcl -f docker_vnc/docker-bake.hcl --load universe-devel-cuda-vnc

// Where the base image comes from: "local" (build the upstream target from src/)
// or "registry" (pull from VNC_BASE_REGISTRY).
variable "VNC_BASE_SOURCE" {
  default = "local"
  validation {
    condition     = contains(["registry", "local"], VNC_BASE_SOURCE)
    error_message = "VNC_BASE_SOURCE must be \"registry\" or \"local\"."
  }
}

variable "VNC_BASE_REGISTRY" {
  default = "ghcr.io/autowarefoundation/autoware"
}

// Registry name used for the tags of the VNC images.
variable "VNC_REGISTRY" {
  default = "ghcr.io/cpcp-lab/autoware"
}

// Autoware version of this repository. Used for both the tags of the base
// images pulled from GHCR (VNC_BASE_SOURCE=registry) and the tags of the VNC images.
// Keep in sync with AUTOWARE_VERSION in docker_vnc/run.sh.
variable "AUTOWARE_VERSION" {
  default = "2.1.1"
}

// Existing image to use as the base, e.g. a VNC image built before. Overrides VNC_BASE_SOURCE.
variable "VNC_BASE_IMAGE" {
  default = ""
}

// Named context for the base image of a VNC target.
function "vnc_base" {
  params = [name]
  result = VNC_BASE_IMAGE != "" ? "docker-image://${VNC_BASE_IMAGE}" : VNC_BASE_SOURCE == "local" ? "target:${name}" : "docker-image://${VNC_BASE_REGISTRY}:${name}-${ROS_DISTRO}-${AUTOWARE_VERSION}"
}

function "vnc_tags" {
  params = [name]
  result = ["${VNC_REGISTRY}:${name}-${ROS_DISTRO}-${AUTOWARE_VERSION}"]
}

group "vnc" {
  targets = ["vnc-devel", "vnc-runtime"]
}

// Development images: compilers and build dependencies included
group "vnc-devel" {
  targets = ["universe-devel-vnc", "universe-devel-cuda-vnc"]
}

// Runtime images: only what is needed to run Autoware
group "vnc-runtime" {
  targets = ["universe-vnc", "universe-cuda-vnc"]
}

target "universe-devel-vnc" {
  dockerfile = "docker_vnc/Dockerfile"
  target     = "vnc"
  tags       = vnc_tags("universe-devel-vnc")
  contexts = {
    autoware-vnc-base = vnc_base("universe-devel")
  }
  args = {
    BASE_IMAGE = "autoware-vnc-base"
    ROS_DISTRO = ROS_DISTRO
  }
}

target "universe-devel-cuda-vnc" {
  inherits = ["universe-devel-vnc"]
  tags     = vnc_tags("universe-devel-cuda-vnc")
  contexts = {
    autoware-vnc-base = vnc_base("universe-devel-cuda")
  }
}

target "universe-vnc" {
  inherits = ["universe-devel-vnc"]
  tags     = vnc_tags("universe-vnc")
  contexts = {
    autoware-vnc-base = vnc_base("universe")
  }
}

target "universe-cuda-vnc" {
  inherits = ["universe-devel-vnc"]
  tags     = vnc_tags("universe-cuda-vnc")
  contexts = {
    autoware-vnc-base = vnc_base("universe-cuda")
  }
}

// VNC images with the packages of the TT-02 car, no CUDA
target "universe-devel-tt02-vnc" {
  inherits = ["universe-devel-vnc"]
  target   = "tt02"
  tags     = vnc_tags("universe-devel-tt02-vnc")
}

target "universe-tt02-vnc" {
  inherits = ["universe-vnc"]
  target   = "tt02"
  tags     = vnc_tags("universe-tt02-vnc")
}
