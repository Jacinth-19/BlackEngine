# BlackEngine web feasibility-probe image.
# Build:  tools/build.sh docker-web
#Manual: docker build -f docker/web.Dockerfile -t blackengine-web .
#        docker run --rm blackengine-web
#
# Runs the Emscripten probes (vendored Lua + src/core/math.h compile and run
# under wasm/node). This is the spike from docs/web_build_spike.md - NOT a
# full web port (that needs the Dawn/WebGPU renderer backend). Pin the emsdk
# version once a probe-clean version is chosen.
FROM emscripten/emsdk:latest

WORKDIR /src
COPY . .

CMD ["bash", "tools/build.sh", "web"]
