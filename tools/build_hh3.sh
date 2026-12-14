#!/bin/sh
# Build pixelstudio.hh3 inside the official toolchain container.
#
# Works in a GitHub Codespace (Docker is available there) and on any machine
# with Docker; no compiler or SDK installation needed.
#
#   sh tools/build_hh3.sh
#
set -e

IMAGE=ghcr.io/classpaddev/hollyhock-3:v2.2.2
cd "$(dirname "$0")/.."

echo "== pulling $IMAGE"
docker pull "$IMAGE"

echo "== building"
docker run --rm \
    --user "$(id -u):$(id -g)" \
    -v "$(pwd)":/work -w /work \
    "$IMAGE" make hh3

ls -l build/hh3/pixelstudio.hh3
echo
echo "done: build/hh3/pixelstudio.hh3"
echo "copy it to the root folder of the calculator, then"
echo "Menu -> System -> Hollyhock Launcher"
