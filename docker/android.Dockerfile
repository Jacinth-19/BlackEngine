# BlackEngine Android build image (blackdroid: no Android Studio needed).
# Build:  tools/build.sh docker-android
#Manual: docker build -f docker/android.Dockerfile -t blackengine-android .
#        docker run --rm blackengine-android
#
# blackdroid.py fetches only the NDK pieces it needs (HTTP range requests)
# and needs `cryptography` for APK signing. Network access is required on
# first run; the .cache volume below keeps the fetch between runs:
#   docker run --rm -v blackengine-ndk:/src/.cache blackengine-android
FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
      build-essential cmake ninja-build python3 python3-pip \
    && pip3 install --break-system-packages cryptography \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /src
COPY . .

CMD ["bash", "-lc", "python3 tools/blackdroid.py all projects/glasshouse"]
