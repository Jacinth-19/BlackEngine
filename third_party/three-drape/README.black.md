Shader and reference-solver sources of https://github.com/serdarozturk/three-drape (Apache-2.0, see LICENSE and NOTICE), unmodified.
`shaders/cloth/generate.ts` compiles them to SPIR-V for Vulkan; `src/runtime/cloth_neural.cpp` is a C++ port of `src/gpu/solver.ts`.
`public/nedo-48.bin` is three-drape's own 48-wide network, trained with NeDO's code (https://github.com/zhojyu/nedo).
While compiling, `generate.ts` also changes `bodyQuery`: collider triangles that belong to another cloth are two-sided, and each point remembers the side it is on.
