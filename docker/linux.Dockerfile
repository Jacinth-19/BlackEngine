# BlackEngine Linux build + CI image.
# Build:  tools/build.sh docker-linux
#Manual: docker build -f docker/linux.Dockerfile -t blackengine-linux .
#        docker run --rm blackengine-linux   # builds player, runs full CI
#
# NOTE: authored for the standard deps (system Vulkan + mesa lavapipe for
# headless CI). Written Dec 2026; not yet exercised in the agent sandbox
# (no docker daemon there) - first real build is the verification.
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive \
    BLACK_AUDIO_NULL=1

RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build pkg-config python3 git \
      libvulkan-dev vulkan-tools spirv-tools glslang-tools \
      mesa-vulkan-drivers libgl1-mesa-dev \
      libx11-dev libxcursor-dev libxi-dev libxrandr-dev \
      xvfb imagemagick \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .

# tools/ci.sh self-starts Xvfb and uses llvmpipe (lavapipe) goldens; on a real
# GPU the same steps apply (regenerate goldens with UPDATE_GOLDENS=1).
CMD ["bash", "-lc", "./tools/build.sh linux && ./tools/ci.sh --skip-build"]
