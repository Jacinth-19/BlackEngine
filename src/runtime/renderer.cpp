#include "runtime/renderer.h"
#include "runtime/ktx2.h"
#include "core/core.h"
#include "json.hpp"
using json = nlohmann::json;
#include "core/zones.h"
#include "imgui.h"
#include "backends/imgui_impl_vulkan.h"
#ifndef __ANDROID__
#include "astcenc.h"
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include "stb_image.h" // declarations only; implementation is in video.cpp
#include <cstring>
#include <numeric>
namespace blk {
Renderer renderer;
constexpr uint32_t MAX_INST = 16384, MAX_JOINT = 4096, MAX_DYN = 60000, MAX_SPRV = 60000, ENV = 64, ENV_MIPS = 5;
struct FrameU { mat4 vp, lvp[3]; vec4 cam, sunDir, sunColor, params; struct { vec4 a, b, c; } lights[16]; int32_t counts[4]; vec4 cascade, giMin, giInv, mood; mat4 mirVP; vec4 mirP; vec4 globals[32]; vec4 dbg; };
struct OutlineU { mat4 invVP, lvp; vec3 cam; float time; vec3 ldir; float lint; vec3 lcol; float thick; vec2 texel; float dth, nth; vec3 ocol; float ao; float ssr, fog, exposure, pad; };
static_assert(sizeof(OutlineU) == 224);
static VkDescriptorSetLayoutBinding B(uint32_t b, VkDescriptorType t, VkShaderStageFlags s) { return {b, t, 1, s, nullptr}; }
#define TEX_ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER
#define FS_ VK_SHADER_STAGE_FRAGMENT_BIT
#define VS_ VK_SHADER_STAGE_VERTEX_BIT
void Renderer::buildMeshPipelines() {
    if (pOpaque) { for (auto p : {pOpaque, pOpaque2, pCut, pBlend, pGraph, pHull}) if (p) vkDestroyPipeline(gpu.dev, p, nullptr); pOpaque = pOpaque2 = pCut = pBlend = pGraph = pHull = 0; }
    std::vector<VkVertexInputBindingDescription> vb{{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX}}; std::vector<VkVertexInputAttributeDescription> va{{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R8G8B8A8_SNORM, 12}, {2, 0, VK_FORMAT_R8G8B8A8_SNORM, 16}, {3, 0, VK_FORMAT_R32G32_SFLOAT, 20}, {4, 0, VK_FORMAT_R8G8B8A8_UNORM, 28}, {5, 0, VK_FORMAT_R8G8B8A8_UNORM, 32}, {6, 0, VK_FORMAT_R8G8B8A8_UINT, 36}, {7, 0, VK_FORMAT_R8G8B8A8_UNORM, 40}, {8, 0, VK_FORMAT_R8G8B8A8_SNORM, 44}};
    Gpu::PipeDesc d; d.vs = "mesh.vert"; d.fs = "mesh.frag"; d.layout = meshPL; d.pass = mainPass; d.vb = vb; d.va = va; d.targets = 2; d.depthTest = d.depthWrite = true; d.cull = VK_CULL_MODE_BACK_BIT; d.spec = {quality.pcf, 0, 0}; pOpaque = gpu.pipeline(d); d.cull = 0; std::vector<Gpu::PipeDesc> meshJobs{d, d, d, d}; meshJobs[3].spec = {quality.pcf, 0, 0}; meshJobs[0].spec = {quality.pcf, 0, 1}; meshJobs[1].spec = {quality.pcf, 1, 0}; meshJobs[1].blend = 1; meshJobs[1].depthWrite = false; meshJobs[1].writeAux = false; meshJobs[2] = meshJobs[1]; meshJobs[2].fs = "graph.frag"; std::vector<VkPipeline> meshPipes; gpu.pipelineAsync(meshJobs, meshPipes); pOpaque2 = meshPipes[3]; pCut = meshPipes[0]; pBlend = meshPipes[1]; pGraph = meshPipes[2]; d.fs = "mesh.frag"; d.vs = "hull.vert"; d.fs = "hull.frag"; d.spec = {}; d.cull = VK_CULL_MODE_FRONT_BIT; d.front = VK_FRONT_FACE_COUNTER_CLOCKWISE; d.depthTest = true; d.depthWrite = false; d.blend = 0; d.writeAux = true; pHull = gpu.pipeline(d);
}

void Renderer::buildVatPipelines() {   /* Batch AJ: VAT variants of the mesh pipelines (vat.vert + set2) */
    if (pVat) { for (auto p : {pVat, pVat2, pVatCut, pVatBlend, pVatShadow, pVatShadowCut}) if (p) vkDestroyPipeline(gpu.dev, p, nullptr); pVat = pVat2 = pVatCut = pVatBlend = pVatShadow = pVatShadowCut = 0; }
    std::vector<VkVertexInputBindingDescription> vb{{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX}}; std::vector<VkVertexInputAttributeDescription> va{{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R8G8B8A8_SNORM, 12}, {2, 0, VK_FORMAT_R8G8B8A8_SNORM, 16}, {3, 0, VK_FORMAT_R32G32_SFLOAT, 20}, {4, 0, VK_FORMAT_R8G8B8A8_UNORM, 28}, {5, 0, VK_FORMAT_R8G8B8A8_UNORM, 32}, {6, 0, VK_FORMAT_R8G8B8A8_UINT, 36}, {7, 0, VK_FORMAT_R8G8B8A8_UNORM, 40}, {8, 0, VK_FORMAT_R8G8B8A8_SNORM, 44}};
    Gpu::PipeDesc d; d.vs = "vat.vert"; d.fs = "mesh.frag"; d.layout = vatPL; d.pass = mainPass; d.vb = vb; d.va = va; d.targets = 2; d.depthTest = d.depthWrite = true; d.cull = VK_CULL_MODE_BACK_BIT; d.spec = {quality.pcf, 0, 0};
    std::vector<Gpu::PipeDesc> jobs{d, d, d, d};   /* 0 opaque, 1 double-sided, 2 cutout, 3 blend */
    jobs[1].cull = 0; jobs[2].spec = {quality.pcf, 0, 1}; jobs[3].spec = {quality.pcf, 1, 0}; jobs[3].blend = 1; jobs[3].depthWrite = false; jobs[3].writeAux = false;
    std::vector<VkPipeline> pipes; gpu.pipelineAsync(jobs, pipes);
    pVat = pipes[0]; pVat2 = pipes[1]; pVatCut = pipes[2]; pVatBlend = pipes[3];
    d.vs = "vat_shadow.vert"; d.pass = shadowPass; d.targets = 0; d.depthTest = d.depthWrite = d.bias = true; d.spec = {}; d.fs = ""; pVatShadow = gpu.pipeline(d); d.fs = "shadow.frag"; pVatShadowCut = gpu.pipeline(d);
}
VkDescriptorSet Renderer::vatSetNew(VkImageView pos, VkImageView nt, const Buffer& info) {
    VkDescriptorSet s = gpu.set(vatL); gpu.bindImage(s, 0, pos, gpu.sampNearest); gpu.bindImage(s, 1, nt, gpu.sampNearest); gpu.bindBuffer(s, 2, info, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER); return s; }
void Renderer::drawVat(const Mesh* m, int sub, const MaterialGpu* mat, VkDescriptorSet vs, const InstanceData& i, bool sh, vec3 c, float r) { if (insts.size() >= MAX_INST) return; items.push_back({m, sub, 0, mat, (uint32_t)insts.size(), sh, 0, 0, c, r, vs}); items.back().ent = curEntId; insts.push_back(i); }
void Renderer::buildOutlinePipeline() { if (pOutline) vkDestroyPipeline(gpu.dev, pOutline, nullptr); Gpu::PipeDesc d; d.vs = "fullscreen.vert"; d.fs = quality.mobile ? "outline_mobile.frag" : "outline.frag"; d.layout = outlinePL; d.pass = colorPass; pOutline = gpu.pipeline(d); }
void Renderer::setMobile(bool m, int pcf) { quality.mobile = m; if (pcf > 0) quality.pcf = pcf; if (m) { quality.cascade[0] = 6; quality.cascade[1] = 22; quality.cascade[2] = 90; } else { quality.cascade[0] = 5; quality.cascade[1] = 16; quality.cascade[2] = 58; } /* mobile: tighter splits = fewer shadow casters drawn per cascade */ buildOutlinePipeline(); buildMeshPipelines(); buildVatPipelines(); }
bool Renderer::init() {
    VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(gpu.phys, VK_FORMAT_B10G11R11_UFLOAT_PACK32, &fp); if (quality.mobile && (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT)) hdr = VK_FORMAT_B10G11R11_UFLOAT_PACK32; // half the bandwidth on tilers
    const VkFormat ND = VK_FORMAT_R16G16B16A16_SFLOAT, Z = VK_FORMAT_D32_SFLOAT; auto RO = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    mainPass = gpu.pass({hdr, ND}, Z, true, RO, false); shadowPass = gpu.pass({}, VK_FORMAT_D16_UNORM, true, RO, true); colorPass = gpu.pass({hdr}, VK_FORMAT_UNDEFINED, false, RO, false); ldrPass = gpu.pass({VK_FORMAT_R8G8B8A8_SRGB}, VK_FORMAT_UNDEFINED, false, RO, false); outPass = gpu.pass({VK_FORMAT_R8G8B8A8_UNORM}, VK_FORMAT_UNDEFINED, false, RO, false); envPass = gpu.pass({VK_FORMAT_R16G16B16A16_SFLOAT}, VK_FORMAT_UNDEFINED, false, RO, false);
    frameL = gpu.setLayout({B(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VS_ | FS_), B(1, TEX_, FS_), B(2, TEX_, FS_), B(3, TEX_, FS_), B(4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VS_), B(5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VS_), B(6, TEX_, FS_), B(7, TEX_, FS_), B(8, TEX_, FS_), B(9, TEX_, FS_), B(10, TEX_, FS_), B(11, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VS_)}); tripleL = gpu.setLayout({B(0, TEX_, FS_), B(1, TEX_, FS_), B(2, TEX_, FS_)}); triplePL = gpu.layout({tripleL}, 128, FS_); matL = gpu.setLayout({B(0, TEX_, FS_), B(1, TEX_, FS_), B(2, TEX_, FS_), B(3, TEX_, FS_), B(4, TEX_, FS_), B(5, TEX_, FS_)}); texL = gpu.setLayout({B(0, TEX_, FS_)}); spriteNL = gpu.setLayout({B(0, TEX_, FS_), B(1, TEX_, FS_)}); outlineL = gpu.setLayout({B(0, TEX_, FS_), B(1, TEX_, FS_), B(2, TEX_, FS_), B(3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FS_)});
    meshPL = gpu.layout({frameL, matL}, sizeof(MaterialPush), VS_ | FS_);
    vatL = gpu.setLayout({B(0, TEX_, VS_), B(1, TEX_, VS_), B(2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VS_)}); vatPL = gpu.layout({frameL, matL, vatL}, sizeof(MaterialPush), VS_ | FS_);   /* Batch AJ */ skyPL = gpu.layout({}, 96, VS_ | FS_); texPL = gpu.layout({texL}, 64, FS_); aoBlurL = gpu.setLayout({B(0, TEX_, FS_), B(1, TEX_, FS_)}); postL = gpu.setLayout({B(0, TEX_, FS_), B(1, TEX_, FS_), B(2, TEX_, FS_), B(3, TEX_, FS_)}); ssaoPL = gpu.layout({texL}, 96, FS_); aoBlurPL = gpu.layout({aoBlurL}, 32, FS_); postPL = gpu.layout({postL}, 128, FS_); ssrPL = gpu.layout({aoBlurL}, 96, FS_); outlinePL = gpu.layout({outlineL}, 0, 0); colorPL = gpu.layout({}, 64, VS_);
buildMeshPipelines(); buildVatPipelines();
    std::vector<VkVertexInputBindingDescription> vb{{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX}};
      std::vector<VkVertexInputAttributeDescription> va{{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R8G8B8A8_SNORM, 12}, {2, 0, VK_FORMAT_R8G8B8A8_SNORM, 16}, {3, 0, VK_FORMAT_R32G32_SFLOAT, 20}, {4, 0, VK_FORMAT_R8G8B8A8_UNORM, 28}, {5, 0, VK_FORMAT_R8G8B8A8_UNORM, 32}, {6, 0, VK_FORMAT_R8G8B8A8_UINT, 36}, {7, 0, VK_FORMAT_R8G8B8A8_UNORM, 40}, {8, 0, VK_FORMAT_R8G8B8A8_SNORM, 44}};
      Gpu::PipeDesc d; d.vs = "shadow.vert"; d.layout = meshPL; d.pass = shadowPass; d.vb = vb; d.va = va; d.targets = 0; d.depthTest = d.depthWrite = d.bias = true; pShadow = gpu.pipeline(d); d.fs = "shadow.frag"; pShadowCut = gpu.pipeline(d);
    d = {}; d.vs = "procedural_sky.vert"; d.fs = "procedural_sky.frag"; d.layout = skyPL; d.pass = mainPass; d.targets = 2; d.writeAux = false; d.depthTest = true; pSky = gpu.pipeline(d); d.pass = envPass; d.targets = 1; d.depthTest = false; pSkyEnv = gpu.pipeline(d);
    d = {}; d.vs = "fullscreen.vert"; d.fs = "env.frag"; d.layout = texPL; d.pass = envPass; pEnv = gpu.pipeline(d); buildOutlinePipeline(); d.layout = triplePL; d.fs = "taa.frag"; pTaa = gpu.pipeline(d); d.fs = "bloom.frag"; pBloom = gpu.pipeline(d); d.pass = envPass; pMeter = gpu.pipeline(d); d.fs = "postprocess.frag"; d.layout = postPL; d.pass = ldrPass; pPost = gpu.pipeline(d); d = {}; d.vs = "fullscreen.vert"; d.fs = "ssao.frag"; d.layout = ssaoPL; d.pass = colorPass; pSSAO = gpu.pipeline(d); d.fs = "ssao_blur.frag"; d.layout = aoBlurPL; pAOBlur = gpu.pipeline(d); d = {}; d.vs = "fullscreen.vert"; d.fs = "ssr.frag"; d.layout = ssrPL; d.pass = colorPass; pSSR = gpu.pipeline(d); d.layout = texPL; d.fs = "fxaa.frag"; d.pass = outPass; pFxaa = gpu.pipeline(d); d.fs = "fsr_easu.frag"; d.pass = envPass; pFsr = gpu.pipeline(d); d.fs = "fsr_rcas.frag"; d.pass = outPass; pRcas = gpu.pipeline(d);
    d = {}; d.vs = "color.vert"; d.fs = "color.frag"; d.layout = colorPL; d.pass = mainPass; d.targets = 2; d.writeAux = false; d.blend = 2; d.depthTest = true; d.vb = {{0, sizeof(ColorVertex), VK_VERTEX_INPUT_RATE_VERTEX}}; d.va = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32_SFLOAT, 12}, {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 20}}; pTri = gpu.pipeline(d); d.lines = true; d.blend = 1; pLine = gpu.pipeline(d); d.depthTest = false; pLineTop = gpu.pipeline(d);
    { /* ocean grid: unit plane (193x193, world-scale via the entity transform), dedicated Gerstner pipeline */
      const int ON = 192; std::vector<vec3> ov; std::vector<uint32_t> oi;
      for (int j = 0; j <= ON; j++) for (int i = 0; i <= ON; i++) ov.push_back({i / float(ON) - .5f, 0, j / float(ON) - .5f});
      for (int j = 0; j < ON; j++) for (int i = 0; i < ON; i++) { uint32_t a = j * (ON + 1) + i, c = a + ON + 1; for (uint32_t x : {a, c, a + 1, a + 1, c, c + 1}) oi.push_back(x); }
      oceanVB = gpu.upload(ov.data(), ov.size() * sizeof(vec3), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT); oceanIB = gpu.upload(oi.data(), oi.size() * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT); oceanIdx = (uint32_t)oi.size();
      oceanPL = gpu.layout({frameL}, 128, VS_ | FS_); Gpu::PipeDesc od; od.vs = "ocean.vert"; od.fs = "ocean.frag"; od.layout = oceanPL; od.pass = mainPass; od.targets = 2; od.depthTest = true; od.depthWrite = false; od.blend = 1; od.vb = {{0, (uint32_t)sizeof(vec3), VK_VERTEX_INPUT_RATE_VERTEX}}; od.va = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}}; pOcean = gpu.pipeline(od); }
    { spritePL = gpu.layout({frameL, spriteNL}, 0, VS_ | FS_); Gpu::PipeDesc sd; sd.vs = "sprite.vert"; sd.fs = "sprite.frag"; sd.layout = spritePL; sd.pass = mainPass; sd.targets = 2; sd.depthTest = true; sd.depthWrite = false; sd.blend = 1; sd.vb = {{0, (uint32_t)sizeof(SpriteVertex), VK_VERTEX_INPUT_RATE_VERTEX}}; sd.va = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32_SFLOAT, 12}, {2, 0, VK_FORMAT_R32G32_SFLOAT, 20}, {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 28}}; pSprite = gpu.pipeline(sd); }

    // environment cubes
    auto RT = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; envSky = gpu.image(ENV, ENV, ND, RT, 5, 6); envMap = gpu.image(ENV, ENV, ND, RT, ENV_MIPS, 6); irrMap = gpu.image(8, 8, ND, RT, 1, 6);
    for (uint32_t f = 0; f < 6; f++) { auto v = [&](Image& i, uint32_t m) { return gpu.view(i, VK_IMAGE_VIEW_TYPE_2D, m, 1, f, 1); }; skyFb[f] = gpu.framebuffer(envPass, {v(envSky, 0)}, ENV, ENV); for (uint32_t m = 0; m < ENV_MIPS; m++) envFb[f][m] = gpu.framebuffer(envPass, {v(envMap, m)}, ENV >> m, ENV >> m); irrFb[f] = gpu.framebuffer(envPass, {v(irrMap, 0)}, 8, 8); }
    envSet = gpu.set(texL); gpu.bindImage(envSet, 0, envSky.view, gpu.sampLinear); for (auto* s : {&taaSet[0], &taaSet[1], &downSet[0], &downSet[1], &meterSet}) *s = gpu.set(tripleL); postSet[0] = gpu.set(postL); postSet[1] = gpu.set(postL); ssrSet[0] = gpu.set(aoBlurL); ssrSet[1] = gpu.set(aoBlurL); for (int k = 1; k < 6; k++) { chainSet[k] = gpu.set(tripleL); upSet[k] = gpu.set(tripleL); } meter = gpu.image(32, 18, ND, RT); meterF = gpu.framebuffer(envPass, {meter.view}, 32, 18); for (int i = 0; i < FRAMES; i++) { meterB[i] = gpu.buffer(32 * 18 * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true); skyB[i] = gpu.buffer(2 * 64 * 8, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true); } fxaaSet = gpu.set(texL); fsrSet = gpu.set(texL); rcasSet = gpu.set(texL); ssaoSet = gpu.set(texL); aoBlurSet = gpu.set(aoBlurL);
    uint32_t w = 0xffffffff, fl = 0xffff8080; white = gpu.image(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); gpu.uploadImage(white, &w, 4, {0}); flat = gpu.image(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); gpu.uploadImage(flat, &fl, 4, {0}); uint32_t fn = 0x00ff8080; flatN = gpu.image(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); gpu.uploadImage(flatN, &fn, 4, {0});
    for (int i = 0; i < FRAMES; i++) { ubo[i] = gpu.buffer(sizeof(FrameU), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true); outlineU[i] = gpu.buffer(sizeof(OutlineU), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true); instB[i] = gpu.buffer(MAX_INST * sizeof(InstanceData), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true); jointB[i] = gpu.buffer(MAX_JOINT * 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true); morphB[i] = gpu.buffer((1 << 20) * sizeof(vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true); dynV[i] = gpu.buffer(MAX_DYN * sizeof(ColorVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true); sprB[i] = gpu.buffer(MAX_SPRV * sizeof(SpriteVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true);
        frameSet[i] = gpu.set(frameL); outlineSet[i] = gpu.set(outlineL); gpu.bindBuffer(frameSet[i], 0, ubo[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER); gpu.bindImage(frameSet[i], 2, envMap.view, gpu.sampLinear); gpu.bindImage(frameSet[i], 3, irrMap.view, gpu.sampLinear); gpu.bindBuffer(frameSet[i], 4, instB[i], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER); gpu.bindBuffer(frameSet[i], 5, jointB[i], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER); gpu.bindBuffer(frameSet[i], 11, morphB[i], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER); for (int k = 0; k < 4; k++) gpu.bindImage(frameSet[i], 6 + k, giView(k), gpu.sampLinear); gpu.bindBuffer(outlineSet[i], 3, outlineU[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER); mirUbo[i] = gpu.buffer(sizeof(FrameU), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true); mirSet[i] = gpu.set(frameL); gpu.bindBuffer(mirSet[i], 0, mirUbo[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER); gpu.bindImage(mirSet[i], 2, envMap.view, gpu.sampLinear); gpu.bindImage(mirSet[i], 3, irrMap.view, gpu.sampLinear); gpu.bindBuffer(mirSet[i], 4, instB[i], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER); gpu.bindBuffer(mirSet[i], 5, jointB[i], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER); gpu.bindBuffer(mirSet[i], 11, morphB[i], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER); for (int k = 0; k < 4; k++) gpu.bindImage(mirSet[i], 6 + k, giView(k), gpu.sampLinear); }
    makeShapes(); createShadow();  return true;
}
void Renderer::createShadow() { gpu.waitIdle(); for (int k = 0; k < 3; k++) { if (shadowFb[k]) vkDestroyFramebuffer(gpu.dev, shadowFb[k], nullptr); if (shadowLayer[k]) vkDestroyImageView(gpu.dev, shadowLayer[k], nullptr); } gpu.destroy(shadowMap); frameNo = 0; shadowSz = quality.shadowSize; shadowMap = gpu.image(shadowSz, shadowSz, VK_FORMAT_D16_UNORM, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 3); for (int k = 0; k < 3; k++) { shadowLayer[k] = gpu.view(shadowMap, VK_IMAGE_VIEW_TYPE_2D, 0, 1, k, 1); shadowFb[k] = gpu.framebuffer(shadowPass, {shadowLayer[k]}, shadowSz, shadowSz); } for (int i = 0; i < FRAMES; i++) { gpu.bindImage(frameSet[i], 1, shadowMap.view, gpu.sampShadow); gpu.bindImage(outlineSet[i], 2, shadowLayer[1], gpu.sampNearest); gpu.bindImage(mirSet[i], 1, shadowMap.view, gpu.sampShadow); } }
bool Renderer::screenshot(const char* path) {
    if (!T.out.h || !outW || !outH) return false;
    uint32_t w = outW, h = outH; size_t stride = (size_t)w * 4, bytes = stride * h;
    Buffer s = gpu.buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    gpu.immediate([&](VkCommandBuffer c) {
        Gpu::barrier(c, T.out.h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy r{}; r.bufferRowLength = w; r.bufferImageHeight = h; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {w, h, 1};
        vkCmdCopyImageToBuffer(c, T.out.h, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s.h, 1, &r);
        Gpu::barrier(c, T.out.h, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    });
    std::vector<uint8_t> px(bytes); memcpy(px.data(), s.map, bytes); gpu.destroy(s);
    /* Vulkan copy row 0 is already the top row for this output target: no flip. */
    int ok = stbi_write_png(path, (int)w, (int)h, 4, px.data(), (int)stride);
    return ok != 0;
}
void Renderer::destroyTargets() { for (auto f : {T.main, T.outline, T.post, T.fxaa, T.easuF, T.aoF, T.aoBF, T.ssrF}) if (f) vkDestroyFramebuffer(gpu.dev, f, nullptr); for (int k = 0; k < 6; k++) { if (k < 2) { if (T.histF[k]) vkDestroyFramebuffer(gpu.dev, T.histF[k], nullptr); gpu.destroy(T.hist[k]); } for (auto f : {T.downF[k], T.upF[k]}) if (f) vkDestroyFramebuffer(gpu.dev, f, nullptr); gpu.destroy(T.down[k]); gpu.destroy(T.up[k]); } for (auto* i : {&T.color, &T.nd, &T.depth, &T.lit, &T.ldr, &T.out, &T.easu, &T.aoT, &T.aoB, &T.ssrT}) gpu.destroy(*i); if (mirFb) vkDestroyFramebuffer(gpu.dev, mirFb, nullptr); mirFb = 0; gpu.destroy(mirColor); gpu.destroy(mirND); gpu.destroy(mirDepth); if (outTex) ImGui_ImplVulkan_RemoveTexture(outTex); outTex = 0; T = {}; }
static const float FSR_DIV[6] = {1.f, 1.3f, 1.5f, 1.7f, 2.f, 3.f};
static const char* FSR_NAMES[6] = {"off", "ultra quality", "quality", "balanced", "performance", "ultra performance"};
int fsrMode() { return renderer.quality.fsr; }
float glitchAmount() { return renderer.glitch; }
void glitchSet(float v) { renderer.glitch = std::clamp(v, 0.f, 1.f); }
const char* fsrModeName(int m) { return FSR_NAMES[std::clamp(m, 0, 5)]; }
float fsrSharpness() { return renderer.quality.fsrSharp; }
void fsrSetSharpness(float s) { renderer.quality.fsrSharp = std::clamp(s, 0.f, 1.f); }
void fsrSetMode(int m) { m = std::clamp(m, 0, 5); static float savedScale = 1; if (m && !renderer.quality.fsr) savedScale = renderer.quality.scale; renderer.quality.fsr = m; renderer.quality.scale = m ? 1.f / FSR_DIV[m] : savedScale; if (renderer.outW) renderer.resize(renderer.outW, renderer.outH); }
void Renderer::resize(uint32_t w, uint32_t h) { uint32_t a = std::max(64u, uint32_t(w * quality.scale)), b = std::max(64u, uint32_t(h * quality.scale)); if (!w || !h || (w == outW && h == outH && a == rw && b == rh)) return; outW = w; outH = h; rw = a; rh = b; createTargets(); }
void Renderer::createTargets() {
    gpu.waitIdle(); destroyTargets(); auto U = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; T.color = gpu.image(rw, rh, hdr, U); T.nd = gpu.image(rw, rh, VK_FORMAT_R16G16B16A16_SFLOAT, U); T.depth = gpu.image(rw, rh, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT); T.lit = gpu.image(rw, rh, hdr, U); T.ldr = gpu.image(rw, rh, VK_FORMAT_R8G8B8A8_SRGB, U); T.out = gpu.image(outW, outH, VK_FORMAT_R8G8B8A8_UNORM, U); T.easu = gpu.image(outW, outH, hdr, U);
    T.main = gpu.framebuffer(mainPass, {T.color.view, T.nd.view, T.depth.view}, rw, rh); uint32_t aw = std::max(2u, rw / 2), ah = std::max(2u, rh / 2); T.aoT = gpu.image(aw, ah, hdr, U); T.aoB = gpu.image(aw, ah, hdr, U); T.aoF = gpu.framebuffer(colorPass, {T.aoT.view}, aw, ah); T.aoBF = gpu.framebuffer(colorPass, {T.aoB.view}, aw, ah); T.ssrT = gpu.image(aw, ah, hdr, U); T.ssrF = gpu.framebuffer(colorPass, {T.ssrT.view}, aw, ah); mirW = std::clamp(rw / 2, 256u, 1024u); mirH = std::clamp(rh * mirW / std::max(rw, 1u), 2u, 1024u); { auto MU = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; static Image mirDummy; static bool mirDummyInit = false; if (!mirDummyInit) { mirDummyInit = true; mirDummy = gpu.image(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT); gpu.immediate([&](VkCommandBuffer c) { Gpu::barrier(c, mirDummy.h, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); }); } mirColor = gpu.image(mirW, mirH, hdr, MU); mirND = gpu.image(mirW, mirH, VK_FORMAT_R16G16B16A16_SFLOAT, MU); mirDepth = gpu.image(mirW, mirH, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT); mirFb = gpu.framebuffer(mainPass, {mirColor.view, mirND.view, mirDepth.view}, mirW, mirH); for (int i = 0; i < FRAMES; i++) { gpu.bindImage(frameSet[i], 10, mirColor.view, gpu.sampLinear); if (mirSet[i]) gpu.bindImage(mirSet[i], 10, mirDummy.view, gpu.sampLinear); } } T.outline = gpu.framebuffer(colorPass, {T.lit.view}, rw, rh); T.post = gpu.framebuffer(ldrPass, {T.ldr.view}, rw, rh); T.fxaa = gpu.framebuffer(outPass, {T.out.view}, outW, outH); T.easuF = gpu.framebuffer(envPass, {T.easu.view}, outW, outH);
    for (int i = 0; i < FRAMES; i++) { gpu.bindImage(outlineSet[i], 0, T.color.view, gpu.sampLinear); gpu.bindImage(outlineSet[i], 1, T.nd.view, gpu.sampNearest); } gpu.bindImage(ssaoSet, 0, T.nd.view, gpu.sampNearest); gpu.bindImage(aoBlurSet, 0, T.aoT.view, gpu.sampLinear); gpu.bindImage(aoBlurSet, 1, T.nd.view, gpu.sampNearest); gpu.bindImage(ssrSet[0], 0, T.nd.view, gpu.sampNearest); gpu.bindImage(ssrSet[1], 0, T.nd.view, gpu.sampNearest); cut = true; for (int k = 0; k < 2; k++) { T.hist[k] = gpu.image(rw, rh, hdr, U); T.histF[k] = gpu.framebuffer(colorPass, {T.hist[k].view}, rw, rh); } gpu.immediate([&](VkCommandBuffer c) { for (auto& h : T.hist) Gpu::barrier(c, h.h, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); });
    for (int k = 0; k < 6; k++) { uint32_t w = std::max(2u, rw >> (k + 1)), h = std::max(2u, rh >> (k + 1)); T.down[k] = gpu.image(w, h, hdr, U); T.downF[k] = gpu.framebuffer(colorPass, {T.down[k].view}, w, h); if (k && k < 5) { T.up[k] = gpu.image(w, h, hdr, U); T.upF[k] = gpu.framebuffer(colorPass, {T.up[k].view}, w, h); } }
    auto tri = [&](VkDescriptorSet s, VkImageView a, VkImageView b, VkImageView c, VkSampler sc) { gpu.bindImage(s, 0, a, gpu.sampLinear); gpu.bindImage(s, 1, b, gpu.sampLinear); gpu.bindImage(s, 2, c, sc); }; for (int k = 0; k < 2; k++) { tri(taaSet[k], T.lit.view, T.hist[1 - k].view, T.nd.view, gpu.sampNearest); tri(downSet[k], T.hist[k].view, T.hist[k].view, T.hist[k].view, gpu.sampLinear); tri(postSet[k], T.hist[k].view, T.up[1].view, T.aoB.view, gpu.sampLinear); gpu.bindImage(postSet[k], 3, T.ssrT.view, gpu.sampLinear); gpu.bindImage(ssrSet[k], 1, T.hist[k].view, gpu.sampLinear); }
    tri(meterSet, T.down[0].view, T.down[0].view, T.down[0].view, gpu.sampLinear); for (int k = 1; k < 6; k++) { auto v = T.down[k - 1].view; tri(chainSet[k], v, v, v, gpu.sampLinear); } for (int k = 4; k > 0; k--) { auto v = k == 4 ? T.down[5].view : T.up[k + 1].view; tri(upSet[k], v, T.down[k].view, v, gpu.sampLinear); }
    gpu.bindImage(fxaaSet, 0, T.ldr.view, gpu.sampLinear); gpu.bindImage(fsrSet, 0, T.ldr.view, gpu.sampLinear); gpu.bindImage(rcasSet, 0, T.easu.view, gpu.sampLinear); outTex = ImGui_ImplVulkan_AddTexture(T.out.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}
// ---------------------------------------------------------------- resources
void Renderer::prefetchTexture(const std::string& p) {
    if (p.empty() || textures.count(p)) return;
    { std::lock_guard<std::mutex> lk(texPoolMutex); if (texQueued.count(p) || texPool.count(p)) return; texQueued.insert(p); }
    std::thread([this, p] {
        std::vector<uint8_t> f;
        bool ok = readFile(p, f);
        if (!ok) { std::string alt = p; if (p.size() > 5 && p.substr(p.size() - 5) == ".btex") alt = p.substr(0, p.size() - 5) + ".ktx2"; else if (p.size() > 5 && p.substr(p.size() - 5) == ".ktx2") alt = p.substr(0, p.size() - 5) + ".btex"; if (alt != p) ok = readFile(alt, f); }
        { std::lock_guard<std::mutex> lk(texPoolMutex); texQueued.erase(p); if (ok) texPool[p] = std::move(f); }
    }).detach();
}
int Renderer::texPoolCount() { std::lock_guard<std::mutex> lk(texPoolMutex); return (int)texPool.size() + (int)texQueued.size(); }
VkImageView Renderer::texture(const std::string& p, const Image& fb) {
    if (p.empty()) return fb.view; auto it = textures.find(p); if (it != textures.end()) { texUse[p] = frameNo; return it->second.view ? it->second.view : fb.view; } BK_ZONE("Texture load"); Image im; std::vector<uint8_t> f;
    { std::lock_guard<std::mutex> lk(texPoolMutex); auto pi = texPool.find(p); if (pi != texPool.end()) { f = std::move(pi->second); texPool.erase(pi); } }
    if (f.empty() && !readFile(p, f) && quality.mobile) { // Batch FJ per-platform stacks: phones prefer <base>_astc.btex/.ktx2
        std::string base = p; for (const char* ext : {".btex", ".ktx2"}) { std::string e = ext; if (base.size() > e.size() && base.compare(base.size() - e.size(), e.size(), e) == 0) base = base.substr(0, base.size() - e.size()); }
        for (const char* ext : {".btex", ".ktx2"}) { std::string cand = base + "_astc" + ext; if (readFile(cand, f)) { LOGI("texture %s using platform variant %s", p.c_str(), cand.c_str()); break; } } }
    if (f.empty()) { // .btex/.ktx2 are interchangeable containers: retry with the other extension
        std::string alt = p;
        if (p.size() > 5 && p.substr(p.size() - 5) == ".btex") alt = p.substr(0, p.size() - 5) + ".ktx2";
        else if (p.size() > 5 && p.substr(p.size() - 5) == ".ktx2") alt = p.substr(0, p.size() - 5) + ".btex";
        if (alt != p && readFile(alt, f)) LOGI("texture %s loaded as %s", p.c_str(), alt.c_str());
        else { LOGW("texture not found: %s", p.c_str()); textures[p] = im; return fb.view; } }
    if (texBudgetMB > 0) { size_t budget = size_t(texBudgetMB * 1024 * 1024);
        while (texBytesTotal + f.size() > budget) { std::string victim; uint32_t best = 0xffffffff; for (auto& [k, v] : textures) { if (!v.view) continue; auto ui = texUse.find(k); uint32_t u = ui == texUse.end() ? 0 : ui->second; if (u < best) { best = u; victim = k; } } if (victim.empty()) break; textureBust(victim); texEvicted++; }
        if (texBytesTotal + f.size() > budget) { if (texWarned.insert(p).second) LOGW("texture %s over texBudget (%.0f MB) with nothing evictable; using fallback", p.c_str(), texBudgetMB); return fb.view; } }
    texBytes[p] = f.size(); texBytesTotal += f.size(); texUse[p] = frameNo;
    auto U = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    auto dim = [&](uint32_t v, uint32_t m) { return std::max(1u, v >> m); };
    if (ktx2IsKtx2(f.data(), f.size())) {
        Ktx2Info ki; Ktx2Kind kind; uint32_t bw = 0, bh = 0, bb = 0; bool srgb = false;
        if (!ktx2Parse(f.data(), f.size(), ki) || !ktx2BlockInfo(ki.vkFormat, kind, bw, bh, bb, srgb)) {
            LOGW("unsupported KTX2 texture: %s", p.c_str()); textures[p] = im; return fb.view; }
        auto supported = [&](VkFormat fmt) { VkFormatProperties fp{}; vkGetPhysicalDeviceFormatProperties(gpu.phys, fmt, &fp); return (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0; };
        if (kind == KTX2_ASTC && !gpu.astc && ki.vkFormat < 1000168000u) {
#ifndef __ANDROID__
            static std::map<uint32_t, astcenc_context*> ctxs; uint32_t key = bw * 256 + bh + (srgb ? 4096 : 0);
            if (!ctxs[key]) { astcenc_config c; astcenc_config_init(srgb ? ASTCENC_PRF_LDR_SRGB : ASTCENC_PRF_LDR, bw, bh, 1, ASTCENC_PRE_FASTEST, ASTCENC_FLG_DECOMPRESS_ONLY, &c); astcenc_context_alloc(&c, 1, &ctxs[key]); }
            std::vector<uint8_t> px; std::vector<size_t> off; astcenc_swizzle sw{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
            for (uint32_t m = 0; m < ki.mips; m++) { uint32_t w = dim(ki.w, m), hh = dim(ki.h, m); off.push_back(px.size()); px.resize(px.size() + w * hh * 4); void* sl = &px[off.back()]; astcenc_image ai{w, hh, 1, ASTCENC_TYPE_U8, &sl}; astcenc_decompress_image(ctxs[key], f.data() + ki.levels[m].off, ki.levels[m].len, &ai, &sw, 0); astcenc_decompress_reset(ctxs[key]); }
            im = gpu.image(ki.w, ki.h, srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM, U, ki.mips); gpu.uploadImage(im, px.data(), px.size(), off);
#else
            LOGE("GPU lacks ASTC for KTX2 texture: %s", p.c_str()); textures[p] = im; return fb.view;
#endif
        } else if (supported((VkFormat)ki.vkFormat)) {
            std::vector<uint8_t> buf; std::vector<size_t> off;
            for (uint32_t m = 0; m < ki.mips; m++) { off.push_back(buf.size()); buf.insert(buf.end(), f.begin() + (ptrdiff_t)ki.levels[m].off, f.begin() + (ptrdiff_t)(ki.levels[m].off + ki.levels[m].len)); }
            im = gpu.image(ki.w, ki.h, (VkFormat)ki.vkFormat, U, ki.mips); gpu.uploadImage(im, buf.data(), buf.size(), off);
        } else { LOGW("KTX2 format %u unsupported on this GPU: %s", ki.vkFormat, p.c_str()); textures[p] = im; return fb.view; }
        textures[p] = im; return textures[p].view;
    }
    if (f.size() < sizeof(BtexHeader)) { LOGW("texture not found: %s", p.c_str()); textures[p] = im; return fb.view; } auto& h = *(BtexHeader*)f.data(); const uint8_t* d = f.data() + sizeof h; size_t n = f.size() - sizeof h; std::vector<size_t> off; size_t o = 0;
    if (gpu.astc) { for (uint32_t m = 0; m < h.mips; m++) { off.push_back(o); o += ((dim(h.w, m) + h.block - 1) / h.block) * ((dim(h.h, m) + h.block - 1) / h.block) * 16; } im = gpu.image(h.w, h.h, h.srgb ? VK_FORMAT_ASTC_6x6_SRGB_BLOCK : VK_FORMAT_ASTC_6x6_UNORM_BLOCK, U, h.mips); gpu.uploadImage(im, d, n, off); }
#ifndef __ANDROID__
    else { static astcenc_context* ctx[2] = {}; int k = h.srgb; if (!ctx[k]) { astcenc_config c; astcenc_config_init(k ? ASTCENC_PRF_LDR_SRGB : ASTCENC_PRF_LDR, 6, 6, 1, ASTCENC_PRE_FASTEST, ASTCENC_FLG_DECOMPRESS_ONLY, &c); astcenc_context_alloc(&c, 1, &ctx[k]); } std::vector<uint8_t> px; size_t s = 0; astcenc_swizzle sw{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A}; for (uint32_t m = 0; m < h.mips; m++) { uint32_t w = dim(h.w, m), hh = dim(h.h, m); size_t bl = ((w + 5) / 6) * ((hh + 5) / 6) * 16; off.push_back(px.size()); px.resize(px.size() + w * hh * 4); void* sl = &px[off.back()]; astcenc_image ai{w, hh, 1, ASTCENC_TYPE_U8, &sl}; astcenc_decompress_image(ctx[k], d + s, bl, &ai, &sw, 0); astcenc_decompress_reset(ctx[k]); s += bl; } im = gpu.image(h.w, h.h, h.srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM, U, h.mips); gpu.uploadImage(im, px.data(), px.size(), off); }
#else
    else { LOGE("GPU lacks ASTC"); textures[p] = im; return fb.view; }
#endif
    textures[p] = im; return textures[p].view;
}
VkImageView Renderer::textureView(const std::string& rel) { return texture(rel, white); }
void Renderer::textureBust(const std::string& rel) { auto i = textures.find(rel); if (i != textures.end()) { auto bi = texBytes.find(rel); if (bi != texBytes.end()) { texBytesTotal -= std::min(texBytesTotal, bi->second); texBytes.erase(bi); } graveyard.push_back({std::move(i->second), frameNo}); textures.erase(i); texUse.erase(rel); } }
bool Renderer::texCached(const std::string& key) { auto i = textures.find(key); return i != textures.end() && i->second.view != nullptr; }
bool Renderer::registerTextureBytes(const std::string& key, const std::string& bytes) {
    int w = 0, h = 0, comp = 0;
    uint8_t* px = stbi_load_from_memory((const uint8_t*)bytes.data(), (int)bytes.size(), &w, &h, &comp, 4);
    if (!px || !w || !h) { if (px) stbi_image_free(px); LOGW("registerTextureBytes: cannot decode %s (%zu bytes)", key.c_str(), bytes.size()); return false; }
    auto old = textures.find(key);
    if (auto bo = texBytes.find(key); bo != texBytes.end()) { texBytesTotal -= std::min(texBytesTotal, bo->second); texBytes.erase(bo); }
    if (old != textures.end() && old->second.h) { vkDeviceWaitIdle(gpu.dev); gpu.destroy(old->second); }
    auto U = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    Image im = gpu.image((uint32_t)w, (uint32_t)h, VK_FORMAT_R8G8B8A8_SRGB, U, 1);
    std::vector<size_t> off{0};
    gpu.uploadImage(im, px, (size_t)w * (size_t)h * 4, off);
    stbi_image_free(px);
    textures[key] = im;
    texBytes[key] = bytes.size(); texBytesTotal += bytes.size(); texUse[key] = frameNo;
    return im.view != nullptr;
}
int Renderer::globalSlotFor(const std::string& name, bool create) {
    for (auto& g : globalList) if (g.name == name) return g.slot;
    if (!create) return -1;
    for (int i = 0; i < 32; i++) if (!globalUsed[i]) { globalUsed[i] = true; globalList.push_back({name, {0, 0, 0, 0}, i}); return i; }
    return -1;
}
void Renderer::setGlobal(const std::string& name, vec4 v) { int s = globalSlotFor(name); if (s < 0) return; globalVals[s] = v; for (auto& g : globalList) if (g.slot == s) g.v = v; }
vec4 Renderer::getGlobal(const std::string& name) { int s = globalSlotFor(name, false); return s >= 0 ? globalVals[s] : vec4(0, 0, 0, 0); }
bool Renderer::removeGlobal(const std::string& name) { for (size_t i = 0; i < globalList.size(); i++) if (globalList[i].name == name) { int s = globalList[i].slot; globalUsed[s] = false; globalVals[s] = vec4(0, 0, 0, 0); globalList.erase(globalList.begin() + i); return true; } return false; }
MaterialGpu Renderer::material(const std::string& a, const std::string& n, const std::string& o, const MaterialPush& p) {
    
    MaterialGpu m; m.push = p; std::string k = a + "|" + n + "|" + o; auto& s = matSets[k]; if (!s) { s = gpu.set(matL);  gpu.bindImage(s, 0, texture(a, white), gpu.sampRepeat); gpu.bindImage(s, 1, texture(n, flat), gpu.sampRepeat); gpu.bindImage(s, 2, texture(o, white), gpu.sampRepeat); gpu.bindImage(s, 3, texture("", white), gpu.sampRepeat); gpu.bindImage(s, 4, texture("", white), gpu.sampRepeat); gpu.bindImage(s, 5, texture("", white), gpu.sampRepeat); } m.set = s; m.push.hasNormal = !n.empty(); m.id = ++matIds; return m;
}
Mesh Renderer::meshFrom(const std::vector<Vertex>& v, const std::vector<uint32_t>& i) { Mesh m; m.cpuI = i; m.cpuV = v; m.cpuP.reserve(v.size()); for (auto& x : v) m.cpuP.push_back({x.p[0], x.p[1], x.p[2]}); m.vb = gpu.upload(v.data(), v.size() * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT); m.ib = gpu.upload(i.data(), i.size() * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT); BmdlSub s{}; for (int l = 0; l < 3; l++) s.count[l] = (uint32_t)i.size(); m.subs = {s}; m.bmin = vec3(1e9f); m.bmax = vec3(-1e9f); for (auto& x : v) { vec3 p{x.p[0], x.p[1], x.p[2]}; m.bmin = vmin(m.bmin, p); m.bmax = vmax(m.bmax, p); } m.center = (m.bmin + m.bmax) * .5f; m.radius = length(m.bmax - m.bmin) * .5f; return m; }

// ---- skin-weight sidecars (Batch EW): <model>.weights.json next to the
// .bmdl holds base64 j[4]+w[4] per vertex, applied over the baked weights.
static const char WB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static std::string wB64enc(const uint8_t* d, size_t n) {
    std::string r; r.reserve((n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i += 3) { uint32_t v = (uint32_t)d[i] << 16; int k = 1; if (i + 1 < n) { v |= (uint32_t)d[i + 1] << 8; k++; } if (i + 2 < n) { v |= d[i + 2]; k++; } r += WB64[(v >> 18) & 63]; r += WB64[(v >> 12) & 63]; r += k > 1 ? WB64[(v >> 6) & 63] : '='; r += k > 2 ? WB64[v & 63] : '='; }
    return r;
}
static bool wB64dec(const std::string& s, std::vector<uint8_t>& d) {
    d.clear(); int val = 0, bits = -8;
    for (char c : s) { if (c == '=') break; int v = -1; for (int i = 0; i < 64; i++) if (WB64[i] == c) { v = i; break; } if (v < 0) { if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue; return false; } val = (val << 6) | v; bits += 6; if (bits >= 0) { d.push_back((uint8_t)((val >> bits) & 255)); bits -= 8; } }
    return true;
}
std::string weightsPathFor(const std::string& modelPath) {
    size_t slash = modelPath.rfind('/'), dot = modelPath.rfind('.');
    if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return modelPath + ".weights.json";
    return modelPath.substr(0, dot) + ".weights.json";
}
bool weightsApplySidecar(const std::string& modelPath, std::vector<Vertex>& verts) {
    std::string wp = weightsPathFor(modelPath);
    json wj = json::parse(readText(wp), nullptr, false);
    if (!wj.is_object() || wj.value("verts", 0u) != (uint32_t)verts.size()) return false;
    std::vector<uint8_t> raw;
    if (!wB64dec(wj.value("data", ""), raw) || raw.size() != verts.size() * 8) return false;
    for (size_t i = 0; i < verts.size(); i++) { memcpy(verts[i].j, raw.data() + i * 8, 4); memcpy(verts[i].w, raw.data() + i * 8 + 4, 4); }
    return true;
}

bool weightsWriteSidecar(const std::string& modelPath, const std::vector<Vertex>& verts) {
    std::vector<uint8_t> raw; raw.reserve(verts.size() * 8);
    for (auto& v : verts) { raw.insert(raw.end(), v.j, v.j + 4); raw.insert(raw.end(), v.w, v.w + 4); }
    json wj; wj["model"] = modelPath; wj["verts"] = (uint32_t)verts.size(); wj["data"] = wB64enc(raw.data(), raw.size());
    return writeText(weightsPathFor(modelPath), wj.dump(2));
}
Model* Renderer::model(const std::string& path) {
    
    if (path.empty()) return nullptr; auto it = models.find(path); if (it != models.end()) return it->second.get(); auto& slot = models[path]; std::vector<uint8_t> f; bool rf = readFile(path, f);  if (!rf || f.size() < sizeof(BmdlHeader) || memcmp(f.data(), "BMDL", 4)) { LOGE("model not found: %s", path.c_str()); return nullptr; }
    
    auto m = std::make_unique<Model>(); m->path = path; const uint8_t* p = f.data(); BmdlHeader h; memcpy(&h, p, sizeof h); p += sizeof h; m->mesh.cpuP.resize(h.nVerts); { const Vertex* vv = (const Vertex*)p; for (uint32_t vi = 0; vi < h.nVerts; vi++) m->mesh.cpuP[vi] = {vv[vi].p[0], vv[vi].p[1], vv[vi].p[2]}; m->mesh.cpuV.assign(vv, vv + h.nVerts); } if (weightsApplySidecar(path, m->mesh.cpuV)) LOGI("[weights] applied %s overrides for %s", weightsPathFor(path).c_str(), path.c_str()); m->mesh.vb = gpu.upload(m->mesh.cpuV.data(), h.nVerts * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);  p += h.nVerts * sizeof(Vertex); m->mesh.cpuI.assign((const uint32_t*)p, (const uint32_t*)p + h.nIdx); m->mesh.ib = gpu.upload(p, h.nIdx * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT);  p += h.nIdx * 4; m->mesh.subs.resize(h.nSub); memcpy(m->mesh.subs.data(), p, h.nSub * sizeof(BmdlSub)); p += h.nSub * sizeof(BmdlSub); m->matDesc.resize(h.nMat); memcpy(m->matDesc.data(), p, h.nMat * sizeof(BmdlMat)); p += h.nMat * sizeof(BmdlMat); m->joints.resize(h.nJoint); if (h.nJoint) memcpy(m->joints.data(), p, h.nJoint * sizeof(BmdlJoint)); p += h.nJoint * sizeof(BmdlJoint); 
    m->mesh.bmin = {h.bmin[0], h.bmin[1], h.bmin[2]}; m->mesh.bmax = {h.bmax[0], h.bmax[1], h.bmax[2]}; m->mesh.center = (m->mesh.bmin + m->mesh.bmax) * .5f; m->mesh.radius = length(m->mesh.bmax - m->mesh.bmin) * .5f;
    for (uint32_t c = 0; c < h.nClip; c++) { BmdlClip bc; memcpy(&bc, p, sizeof bc); p += sizeof bc; Clip cl; cl.name = bc.name; cl.duration = bc.duration; cl.frames = bc.frames; for (uint32_t k = 0; k < bc.frames; k++) { vec3 r; memcpy(&r, p, 12); p += 12; cl.root.push_back(r); for (uint32_t j = 0; j < h.nJoint; j++) { int16_t q[4]; memcpy(q, p, 8); p += 8; cl.q.push_back(normalize(quat(q[0], q[1], q[2], q[3]))); } } m->clips.push_back(std::move(cl)); }
    
    if (h.version >= 2 && f.size() - (size_t)(p - f.data()) >= 4) { uint32_t nm; memcpy(&nm, p, 4); p += 4; for (uint32_t mi = 0; mi < nm && f.size() - (size_t)(p - f.data()) >= 32 + (size_t)h.nVerts * sizeof(vec3); mi++) { char nb[33] = {}; memcpy(nb, p, 32); p += 32; m->morphNames.push_back(nb); size_t ob = m->morphDeltas.size(); m->morphDeltas.resize(ob + h.nVerts); memcpy(m->morphDeltas.data() + ob, p, (size_t)h.nVerts * sizeof(vec3)); p += (size_t)h.nVerts * sizeof(vec3); } }
    for (size_t j = 0; j < m->joints.size(); j++) m->jointIndex[m->joints[j].name] = (int)j;
    
    std::string dir = path.substr(0, path.rfind('/') + 1); auto rel = [&](const char* t) { return *t ? dir + t : std::string(); }; for (auto& d : m->matDesc) { MaterialPush q; q.base = {d.base[0], d.base[1], d.base[2], d.base[3]}; q.mr = {d.mr[0], d.mr[1], 0, d.flags & MF_CUTOUT ? (d.shading == SH_HAIR ? 0.42f : 0.5f) : 0}; q.shading = d.shading; q.flags = d.flags;  m->mats.push_back(material(rel(d.albedo), rel(d.normal), rel(d.orm), q));  }
    
    LOGI("loaded %s (%u verts, %u joints, %u clips)", path.c_str(), h.nVerts, h.nJoint, h.nClip); slot = std::move(m); return slot.get();
}
GenMesh::~GenMesh() { gpu.waitIdle(); gpu.destroy(mesh.vb); gpu.destroy(mesh.ib); }
std::shared_ptr<GenMesh> Renderer::generated(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, GiMesh col) { auto g = std::make_shared<GenMesh>(); g->mesh = meshFrom(v, i); g->col = std::move(col); return g; }
// The smallest mip of a texture is its average. ASTC stores such a block as a plain colour, which can be read without a decoder.
vec3 Renderer::mean(const std::string& p) { if (p.empty()) return vec3(1); auto it = means.find(p); if (it != means.end()) return it->second; vec3 c(.25f); std::vector<uint8_t> f; if (readFile(p, f) && f.size() > sizeof(BtexHeader) + 16) { auto b = f.data() + f.size() - 16; if (b[0] == 0xfc && (b[1] & 1)) for (int i = 0; i < 3; i++) c[i] = std::pow((b[8 + i * 2] | b[9 + i * 2] << 8) / 65535.f, 2.2f); } return means[p] = c; }
void Renderer::reloadContent() { gpu.waitIdle(); for (auto& [k, m] : models) if (m) { gpu.destroy(m->mesh.vb); gpu.destroy(m->mesh.ib); } models.clear(); for (auto& [k, s] : matSets) vkFreeDescriptorSets(gpu.dev, gpu.dpool, 1, &s); matSets.clear(); for (auto& [k, t] : textures) gpu.destroy(t); textures.clear(); for (auto& g : graveyard) gpu.destroy(g.first); graveyard.clear(); texBytes.clear(); texBytesTotal = 0; texUse.clear(); }
Mesh* Renderer::shape(int k) { return &shapes[std::clamp(k, 0, 7)]; }
void Renderer::makeShapes() {
    auto V = [](vec3 p, vec3 n, vec3 t, vec2 uv) { Vertex v{}; memcpy(v.p, &p, 12); n = normalize(n); t = normalize(t); for (int i = 0; i < 3; i++) { v.n[i] = int8_t(n[i] * 127); v.t[i] = int8_t(t[i] * 127); } v.t[3] = 127; v.uv[0] = uv.x; v.uv[1] = uv.y; memset(v.c, 255, 4); memset(v.mr, 255, 4); v.w[0] = 255; return v; };
    std::vector<Vertex> v; std::vector<uint32_t> I; auto done = [&](int k) { shapes[k] = meshFrom(v, I); v.clear(); I.clear(); }; auto quad = [&](vec3 c, vec3 r, vec3 u) { vec3 n = cross(r, u); uint32_t b = (uint32_t)v.size(); v.push_back(V(c - r - u, n, r, {0, 1})); v.push_back(V(c + r - u, n, r, {1, 1})); v.push_back(V(c + r + u, n, r, {1, 0})); v.push_back(V(c - r + u, n, r, {0, 0})); for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) I.push_back(b + i); };
    // 0 box (unit, centred)
    float h = .5f; quad({0, 0, h}, {h, 0, 0}, {0, h, 0}); quad({0, 0, -h}, {-h, 0, 0}, {0, h, 0}); quad({h, 0, 0}, {0, 0, -h}, {0, h, 0}); quad({-h, 0, 0}, {0, 0, h}, {0, h, 0}); quad({0, h, 0}, {h, 0, 0}, {0, 0, -h}); quad({0, -h, 0}, {h, 0, 0}, {0, 0, h}); done(0);
    auto surf = [&](int nu, int nv, auto fn) { uint32_t b = (uint32_t)v.size(); for (int j = 0; j <= nv; j++) for (int i = 0; i <= nu; i++) v.push_back(fn(i / float(nu), j / float(nv))); for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++) { uint32_t a = b + j * (nu + 1) + i, c = a + nu + 1; for (uint32_t x : {a, c, a + 1, a + 1, c, c + 1}) I.push_back(x); } };
    // 1 sphere (diameter 1), 2 cylinder (diameter 1, height 1), 3 torus (outer diameter 1), 4 plane, 5 shard prism, 6 cone
    surf(28, 16, [&](float a, float b) { float t = a * 2 * PI, p = b * PI; vec3 n{std::sin(p) * std::sin(t), std::cos(p), std::sin(p) * std::cos(t)}; return V(n * .5f, n, {std::cos(t), 0, -std::sin(t)}, {a, b}); }); done(1);
    auto cap = [&](float y, float s, float rad) { uint32_t b = (uint32_t)v.size(); v.push_back(V({0, y, 0}, {0, s, 0}, {1, 0, 0}, {.5f, .5f})); for (int i = 0; i <= 24; i++) { float t = i / 24.f * 2 * PI; v.push_back(V({std::sin(t) * rad, y, std::cos(t) * rad}, {0, s, 0}, {1, 0, 0}, {std::sin(t) * .5f + .5f, std::cos(t) * .5f + .5f})); } for (uint32_t i = 1; i <= 24; i++) { I.push_back(b); I.push_back(s > 0 ? b + i : b + i + 1); I.push_back(s > 0 ? b + i + 1 : b + i); } };
    surf(24, 1, [&](float a, float b) { float t = a * 2 * PI; vec3 n{std::sin(t), 0, std::cos(t)}; return V(n * .5f + vec3(0, .5f - b, 0), n, {std::cos(t), 0, -std::sin(t)}, {a, b}); }); cap(.5f, 1, .5f); cap(-.5f, -1, .5f); done(2);
    surf(36, 12, [&](float a, float b) { float t = a * 2 * PI, p = -b * 2 * PI; vec3 r{std::sin(t), 0, std::cos(t)}; vec3 n = r * std::cos(p) + vec3(0, std::sin(p), 0); return V(r * .43f + n * .07f, n, {std::cos(t), 0, -std::sin(t)}, {a * 6, b}); }); done(3);
    quad({0, 0, 0}, {.5f, 0, 0}, {0, 0, -.5f}); done(4);
    { vec3 a{0, 0, .5f}, b{1, 0, .5f}, c{0, 1, .5f}; auto tri = [&](vec3 p, vec3 q, vec3 r) { vec3 n = cross(q - p, r - p); uint32_t s = (uint32_t)v.size(); for (auto x : {p, q, r}) v.push_back(V(x, n, q - p, {x.x, x.y})); for (uint32_t i = 0; i < 3; i++) I.push_back(s + i); }; vec3 z{0, 0, -1}; tri(a, b, c); tri(a + z, c + z, b + z); vec3 e[3][2] = {{a, b}, {b, c}, {c, a}}; for (auto& x : e) { tri(x[0], x[0] + z, x[1]); tri(x[1], x[0] + z, x[1] + z); } done(5); }
    surf(24, 1, [&](float a, float b) { float t = a * 2 * PI; vec3 n{std::sin(t), .5f, std::cos(t)}; return V({std::sin(t) * .5f * b, .5f - b, std::cos(t) * .5f * b}, n, {std::cos(t), 0, -std::sin(t)}, {a, b}); }); cap(-.5f, -1, .5f); done(6); shapes[7] = shapes[0];
}
// ---------------------------------------------------------------- submission
void Renderer::begin() { oceans.clear(); sprs.clear(); for (size_t i2 = 0; i2 < graveyard.size();) { if (frameNo > graveyard[i2].second + 4) { gpu.destroy(graveyard[i2].first); graveyard[i2] = graveyard.back(); graveyard.pop_back(); } else i2++; } items.clear(); hulls.clear(); insts.clear(); curEntId = -1; lights.clear(); tris.clear(); lines.clear(); linesTop.clear(); pal.clear(); morphPal.clear(); morphCache.clear(); mirOn = false; }
uint32_t Renderer::joints(const std::vector<mat4>& p) { uint32_t o = (uint32_t)pal.size(); if (o + p.size() > MAX_JOINT) return 0; pal.insert(pal.end(), p.begin(), p.end()); return o; }
int Renderer::morphs(const Model& m) { if (m.morphDeltas.empty()) return -1; auto it = morphCache.find(&m); if (it != morphCache.end()) return it->second; if (morphPal.size() + m.morphDeltas.size() > (1 << 20)) return -1; int o = (int)morphPal.size(); for (auto& d : m.morphDeltas) morphPal.push_back({d.x, d.y, d.z, 0}); morphCache[&m] = o; return o; }
void Renderer::draw(const Mesh* m, int sub, const MaterialGpu* mat, const InstanceData& i, bool sh, vec3 c, float r) { if (insts.size() >= MAX_INST) return; items.push_back({m, sub, 0, mat, (uint32_t)insts.size(), sh, 0, 0, c, r}); items.back().ent = curEntId; insts.push_back(i); }
void Renderer::hull(const Mesh* m, int sub, const MaterialGpu* mat, const InstanceData& i) { if (insts.size() >= MAX_INST) return; hulls.push_back({m, sub, 0, mat, (uint32_t)insts.size(), false, 0, 0, {}, 0}); hulls.back().ent = curEntId; insts.push_back(i); }
void Renderer::light(vec3 p, float r, vec3 c) { lights.push_back({p, r, c, 0}); }
void Renderer::lightSpot(vec3 p, vec3 dir, float r, vec3 c, float cosO, float cosI) { Light l; l.p = p; l.r = r; l.c = c; l.dir = normalize(dir); l.cosO = cosO; l.cosI = cosI; lights.push_back(l); }
void Renderer::mirror(const mat4& w) { if (mirOn) return; mirP0 = w.pos(); mirN = normalize(w.col(1)); mirOn = true; }
void Renderer::line(vec3 a, vec3 b, uint32_t c, bool top) { auto& l = top ? linesTop : lines; l.push_back({a, {-1, 0}, c}); l.push_back({b, {-1, 0}, c}); }
void Renderer::box(const mat4& m, vec3 a, vec3 b, uint32_t c) { vec3 p[8]; for (int i = 0; i < 8; i++) p[i] = xfPoint(m, {i & 1 ? b.x : a.x, i & 2 ? b.y : a.y, i & 4 ? b.z : a.z}); for (int i = 0; i < 8; i++) for (int k : {1, 2, 4}) if (!(i & k)) line(p[i], p[i | k], c); }
static vec3 camR, camU, camP;
void Renderer::sprite(vec3 p, float s, vec3 c, float a) { uint32_t col = rgba(c.x, c.y, c.z, a); vec3 r = camR * s, u = camU * s; ColorVertex q[4] = {{p - r - u, {0, 0}, col}, {p + r - u, {1, 0}, col}, {p + r + u, {1, 1}, col}, {p - r + u, {0, 1}, col}}; for (int i : {0, 1, 2, 0, 2, 3}) tris.push_back(q[i]); }
void Renderer::streak(vec3 a, vec3 b, float w, vec3 c, float al) { uint32_t col = rgba(c.x, c.y, c.z, al); vec3 s = normalize(cross(b - a, camP - a)) * w; ColorVertex q[4] = {{a - s, {.5f, 0}, col}, {b - s, {.5f, 0}, col}, {b + s, {.5f, 1}, col}, {a + s, {.5f, 1}, col}}; for (int i : {0, 1, 2, 0, 2, 3}) tris.push_back(q[i]); }
void Renderer::quad(vec3 a, vec3 b, vec3 c, vec3 d, uint32_t col) { ColorVertex q[4] = {{a, {0, 0}, col}, {b, {1, 0}, col}, {c, {1, 1}, col}, {d, {0, 1}, col}}; for (int i : {0, 1, 2, 0, 2, 3}) tris.push_back(q[i]); } // Batch FI
void Renderer::fullscreen(VkCommandBuffer c, VkRenderPass p, VkFramebuffer f, uint32_t w, uint32_t h, VkPipeline pi, VkPipelineLayout l, VkDescriptorSet s, const void* push, uint32_t n) { VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO}; b.renderPass = p; b.framebuffer = f; b.renderArea.extent = {w, h}; vkCmdBeginRenderPass(c, &b, VK_SUBPASS_CONTENTS_INLINE); VkViewport vp{0, 0, (float)w, (float)h, 0, 1}; VkRect2D sc{{0, 0}, {w, h}}; vkCmdSetViewport(c, 0, 1, &vp); vkCmdSetScissor(c, 0, 1, &sc); vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pi); if (s) vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, l, 0, 1, &s, 0, nullptr); if (n) vkCmdPushConstants(c, l, l == skyPL ? VS_ | FS_ : FS_, 0, n, push); vkCmdDraw(c, 3, 1, 0, 0); if (fdCapturing) fdDraws.push_back({6, -1, nullptr, -1, 0, 3, 1, 0, false, -1}); vkCmdEndRenderPass(c); }
void Renderer::renderEnv(VkCommandBuffer c) {
    vec3 sd = normalize(env.sunDir); if (length(sd - envSun) < 0.012f) return; envSun = sd; static const vec3 F[6][3] = {{{0, 0, -1}, {0, -1, 0}, {1, 0, 0}}, {{0, 0, 1}, {0, -1, 0}, {-1, 0, 0}}, {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{1, 0, 0}, {0, 0, -1}, {0, -1, 0}}, {{1, 0, 0}, {0, -1, 0}, {0, 0, 1}}, {{-1, 0, 0}, {0, -1, 0}, {0, 0, -1}}};
    for (int f = 0; f < 6; f++) { struct { mat4 m; vec3 s; float t; float cloud; float pad[3]; } p; vec3 r = F[f][0], u = F[f][1], w = F[f][2]; float M[16] = {r.x, r.y, r.z, 0, u.x, u.y, u.z, 0, w.x, w.y, w.z, 0, 0, 0, 0, 1}; memcpy(p.m.m, M, 64); p.s = sd; p.t = env.time; p.cloud = env.cloud; fullscreen(c, envPass, skyFb[f], ENV, ENV, pSkyEnv, skyPL, 0, &p, sizeof(p)); }
    Gpu::barrier(c, envSky.h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1); Gpu::barrier(c, envSky.h, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT, 1);
    for (int m = 1; m < 5; m++) { VkImageBlit b{}; b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)m - 1, 0, 6}; b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)m, 0, 6}; int s = ENV >> (m - 1); b.srcOffsets[1] = {s, s, 1}; b.dstOffsets[1] = {s / 2, s / 2, 1}; vkCmdBlitImage(c, envSky.h, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, envSky.h, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR); Gpu::barrier(c, envSky.h, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_ASPECT_COLOR_BIT, m, 1); }
    Gpu::barrier(c, envSky.h, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    for (int f = 0; f < 6; f++) { struct { vec4 a, b, c; } p{vec4(F[f][0], 0), vec4(F[f][1], 1), vec4(F[f][2], 0)}; for (uint32_t m = 0; m < ENV_MIPS; m++) { float r = m / float(ENV_MIPS - 1); p.a.w = r * r; p.b.w = m ? 24.f : 1.f; fullscreen(c, envPass, envFb[f][m], ENV >> m, ENV >> m, pEnv, texPL, envSet, &p, 48); } p.a.w = -1; p.b.w = 48; fullscreen(c, envPass, irrFb[f], 8, 8, pEnv, texPL, envSet, &p, 48); }
    Gpu::barrier(c, irrMap.h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); VkBufferImageCopy r[2]{}; for (uint32_t k = 0; k < 2; k++) { r[k].bufferOffset = k * 512; r[k].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, k ? 0u : 2u, 1}; r[k].imageExtent = {8, 8, 1}; } vkCmdCopyImageToBuffer(c, irrMap.h, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, skyB[fr].h, 2, r); Gpu::barrier(c, irrMap.h, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); skyOk[fr] = true;
}
static float half(uint16_t h) { int e = h >> 10 & 31; return e ? std::ldexp(1 + (h & 1023) / 1024.f, e - 15) : 0; }
void Renderer::drawItems(VkCommandBuffer c, const std::vector<uint32_t>& ix, int cas) {
    bool sh = cas >= 0;
    VkPipeline bound = 0; const Mesh* bm = nullptr; uint32_t bmat = 0; VkDescriptorSet bvat = 0; bool bvon = false; auto* dst = (InstanceData*)instB[fr].map; static uint32_t cursor = 0, frame = 0; if (frame != frameNo) { frame = frameNo; cursor = 0; } // contiguous instance runs per batch
    for (size_t i = 0; i < ix.size();) { auto& it = items[ix[i]]; auto& s = it.m->subs[it.sub]; size_t j = i; uint32_t first = cursor; while (j < ix.size() && cursor < MAX_INST) { auto& o = items[ix[j]]; if (o.m != it.m || o.sub != it.sub || o.mat->id != it.mat->id || o.lod != it.lod || o.vatSet != it.vatSet) break; dst[cursor++] = insts[o.inst]; j++; } if (j == i) break; uint32_t n = (uint32_t)(j - i); i = j; if (!s.count[it.lod]) continue;
        uint32_t fl = it.mat->push.flags; VkPipeline p = it.vatSet ? (sh ? (fl & MF_CUTOUT ? pVatShadowCut : pVatShadow) : fl & MF_BLEND ? pVatBlend : fl & MF_CUTOUT ? pVatCut : fl & MF_DOUBLE ? pVat2 : pVat) : (sh ? (fl & MF_CUTOUT ? pShadowCut : pShadow) : fl & MF_BLEND ? pBlend : fl & MF_CUTOUT ? pCut : fl & MF_DOUBLE ? pOpaque2 : pOpaque); if (p != bound) { vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, p); bound = p; } if (bm != it.m) { VkDeviceSize z = 0; vkCmdBindVertexBuffers(c, 0, 1, &it.m->vb.h, &z); vkCmdBindIndexBuffer(c, it.m->ib.h, 0, VK_INDEX_TYPE_UINT32); bm = it.m; }
        if (bmat != it.mat->id || (it.vatSet != 0) != bvon) { auto push = it.mat->push; push.pad = sh ? cas : 0; VkPipelineLayout pl = it.vatSet ? vatPL : meshPL; vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 1, 1, &it.mat->set, 0, nullptr); vkCmdPushConstants(c, pl, VS_ | FS_, 0, sizeof(MaterialPush), &push); bmat = it.mat->id; bvon = it.vatSet != 0; } if (it.vatSet && bvat != it.vatSet) { vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, vatPL, 2, 1, &it.vatSet, 0, nullptr); bvat = it.vatSet; } vkCmdDrawIndexed(c, s.count[it.lod], n, s.first[it.lod], 0, first); stats.draws++; if (fdCapturing) fdDraws.push_back({sh ? 0 : 1, it.ent, it.m, it.sub, it.mat ? it.mat->id : 0, s.count[it.lod], n, it.lod, it.vatSet != 0, cas}); stats.tris += size_t(s.count[it.lod] / 3) * n; if (!sh) stats.instances += n; }
    if (cas < 0) { for (auto& hi : hulls) { auto& sm = hi.m->subs[hi.sub]; if (!sm.count[0]) continue; vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pHull); VkDeviceSize z = 0; vkCmdBindVertexBuffers(c, 0, 1, &hi.m->vb.h, &z); vkCmdBindIndexBuffer(c, hi.m->ib.h, 0, VK_INDEX_TYPE_UINT32); vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPL, 1, 1, &hi.mat->set, 0, nullptr); auto push = hi.mat->push; vkCmdPushConstants(c, meshPL, VS_ | FS_, 0, sizeof(MaterialPush), &push); dst[cursor] = insts[hi.inst]; vkCmdDrawIndexed(c, sm.count[0], 1, sm.first[0], 0, cursor); cursor++; stats.draws++; if (fdCapturing) fdDraws.push_back({7, hi.ent, hi.m, hi.sub, hi.mat ? hi.mat->id : 0, sm.count[0], 1, 0, false, -1}); } hulls.clear(); }
}
void Renderer::drawOceans(VkCommandBuffer c) {
    if (oceans.empty() || !pOcean) return;
    vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pOcean);
    vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, oceanPL, 0, 1, &frameSet[fr], 0, nullptr);
    VkDeviceSize z = 0; vkCmdBindVertexBuffers(c, 0, 1, &oceanVB.h, &z); vkCmdBindIndexBuffer(c, oceanIB.h, 0, VK_INDEX_TYPE_UINT32);
    struct { mat4 model; vec4 deep; vec4 shallow; vec4 wave; vec4 misc; } pp{};
    for (auto& o : oceans) { pp.model = o.model; pp.deep = {o.deep.x, o.deep.y, o.deep.z, float(frameNo) / 60.f}; pp.shallow = {o.shallow.x, o.shallow.y, o.shallow.z, 0}; pp.wave = {o.amp, o.len, o.speed, o.steep}; pp.misc = {o.fresnel, o.foam, o.opacity, o.reflect}; vkCmdPushConstants(c, oceanPL, VS_ | FS_, 0, sizeof(pp), &pp); vkCmdDrawIndexed(c, oceanIdx, 1, 0, 0, 0); stats.draws++; stats.tris += oceanIdx / 3; if (fdCapturing) fdDraws.push_back({2, -1, nullptr, -1, 0, (uint32_t)oceanIdx, 1, 0, false, -1}); }
}
void Renderer::pushSprite(const SpriteQuad& q) { sprs.push_back(q); }
VkDescriptorSet Renderer::spriteSet(const std::string& tex, const std::string& nrm, bool nearest) {
    std::string key = tex + "|" + nrm + (nearest ? "|n" : "|l");
    uint64_t view = (uint64_t)(uintptr_t)textureView(tex);
    auto it = sprSets.find(key);
    if (it != sprSets.end() && it->second.second == view) return it->second.first;
    VkDescriptorSet set = it == sprSets.end() ? gpu.set(spriteNL) : it->second.first;
    gpu.bindImage(set, 0, (VkImageView)view, nearest ? gpu.sampNearest : gpu.sampLinear); gpu.bindImage(set, 1, nrm.empty() ? flatN.view : textureView(nrm), gpu.sampLinear);
    sprSets[key] = {set, view};
    return set;
}
void Renderer::drawSprites(VkCommandBuffer c, const View& v) {
    if (sprs.empty() || !pSprite) { sprs.clear(); return; }
    std::vector<float> dist; dist.reserve(sprs.size());
    for (auto& q : sprs) dist.push_back(length(xfPoint(q.model, {}) - v.cam));
    std::vector<uint32_t> idx(sprs.size()); for (uint32_t i = 0; i < idx.size(); i++) idx[i] = i;
    std::sort(idx.begin(), idx.end(), [&](uint32_t a, uint32_t b) { auto& A = sprs[a]; auto& B = sprs[b]; if (A.layer != B.layer) return A.layer < B.layer; if (A.order != B.order) return A.order < B.order; return dist[a] > dist[b]; });
    struct Run { std::string tex, nrm; bool nearest; uint32_t first, count; };
    std::vector<SpriteVertex> verts; verts.reserve(std::min<size_t>(sprs.size(), MAX_SPRV / 6) * 6);
    std::vector<Run> runs;
    for (uint32_t id : idx) {
        auto& q = sprs[id];
        if (verts.size() + 6 > MAX_SPRV) break;
        float x0 = -q.pivot.x * q.size.x, x1 = (1 - q.pivot.x) * q.size.x, y0 = -q.pivot.y * q.size.y, y1 = (1 - q.pivot.y) * q.size.y;
        vec3 c0 = xfPoint(q.model, {x0, y0, 0}), c1 = xfPoint(q.model, {x1, y0, 0}), c2 = xfPoint(q.model, {x1, y1, 0}), c3 = xfPoint(q.model, {x0, y1, 0});
        float u0 = q.rect.x, u1 = q.rect.x + q.rect.z, vv0 = q.rect.y, vv1 = q.rect.y + q.rect.w;
        SpriteVertex vs[6] = {{c0, {u0, vv1}, {u0, vv1}, q.color}, {c1, {u1, vv1}, {u1, vv1}, q.color}, {c2, {u1, vv0}, {u1, vv0}, q.color}, {c0, {u0, vv1}, {u0, vv1}, q.color}, {c2, {u1, vv0}, {u1, vv0}, q.color}, {c3, {u0, vv0}, {u0, vv0}, q.color}};
        if (q.transpose && q.rect.z && q.rect.w) for (auto& sv : vs) { float fu = (sv.uv.x - u0) / q.rect.z, fv = (sv.uv.y - vv0) / q.rect.w; sv.uv = {u0 + fv * q.rect.z, vv0 + fu * q.rect.w}; sv.nuv = sv.uv; }
        uint32_t first = (uint32_t)verts.size();
        for (auto& sv : vs) verts.push_back(sv);
        if (!runs.empty() && runs.back().tex == q.tex && runs.back().nrm == q.normalTex && runs.back().nearest == q.nearest) runs.back().count += 6;
        else runs.push_back({q.tex, q.normalTex, q.nearest, first, 6});
    }
    size_t drawn = verts.size() / 6;
    if (!verts.empty()) {
        memcpy(sprB[fr].map, verts.data(), verts.size() * sizeof(SpriteVertex));
        vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pSprite);
        VkDescriptorSet fs = frameSet[fr]; vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, spritePL, 0, 1, &fs, 0, nullptr);
        VkDeviceSize z = 0; vkCmdBindVertexBuffers(c, 0, 1, &sprB[fr].h, &z);
        for (auto& r : runs) { VkDescriptorSet s = spriteSet(r.tex, r.nrm, r.nearest); vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, spritePL, 1, 1, &s, 0, nullptr); vkCmdDraw(c, r.count, 1, r.first, 0); stats.draws++; if (fdCapturing) fdDraws.push_back({3, -1, nullptr, -1, 0, (uint32_t)r.count, 1, 0, false, -1}); }
        stats.instances += (int)drawn;
    }
    sprs.clear();
}
void Renderer::render(VkCommandBuffer c, const View& v_) { BK_ZONE("Render");
    double t0 = now(); fr = gpu.fi; stats = {}; if (!T.main) return; frameNo++; if (fdArmed) { fdDraws.clear(); fdCapturing = true; fdArmed = false; fdFrame = frameNo; } else if (fdCapturing) fdCapturing = false; const View& v0 = v_;
    if (skyOk[fr]) { skyOk[fr] = false; auto h = (const uint16_t*)skyB[fr].map; auto q = h + 27 * 4, r = h + 256 + 27 * 4; skyLight.up = {half(q[0]), half(q[1]), half(q[2])}; skyLight.side = {half(r[0]), half(r[1]), half(r[2])}; }
    { float dt = std::clamp(float(t0 - lastT), 0.f, .2f), want = env.exposure; lastT = t0; if (meterOk[fr]) { auto h = (const uint16_t*)meterB[fr].map; float s = 0, w = 0; for (int y = 0; y < 18; y++) for (int x = 0; x < 32; x++, h += 4) { float k = 1.2f - std::fabs(x - 15.5f) / 20 - std::fabs(y - 9.f) / 18, l = half(h[0]) * .2126f + half(h[1]) * .7152f + half(h[2]) * .0722f; if (!(l >= 0)) l = 0; s += k * std::log(std::clamp(l, .002f, 8.f)); w += k; } stats.sceneLight = std::exp(s / w); want *= lerp(1.f, std::clamp(std::pow(.26f / stats.sceneLight, .7f), .35f, 5.f), env.autoExposure); if (cut) exposure = want; } exposure = damp(exposure, want, want > exposure ? 1.3f : 2.6f, dt); stats.exposure = exposure; }
    bool taa = quality.taa && !quality.fsr; /* FSR1 is spatial-only: jittered/history-blended input shimmers and smears through EASU */ auto hal = [](uint32_t i, uint32_t b) { float f = 1, r = 0; for (; i; i /= b) { f /= b; r += f * (i % b); } return r; }; View v = v0; float jx = 0, jy = 0; if (taa) { jx = (hal(frameNo % 8 + 1, 2) - .5f) * 2 / rw; jy = (hal(frameNo % 8 + 1, 3) - .5f) * 2 / rh; v.proj.m[8] -= jx; v.proj.m[9] -= jy; } if (before) before(c, v0); if (shadowSz != quality.shadowSize) createShadow(); if (pal.empty()) pal.push_back({}); memcpy(jointB[fr].map, pal.data(), pal.size() * 64); if (!morphPal.empty()) memcpy(morphB[fr].map, morphPal.data(), morphPal.size() * sizeof(vec4));
    mat4 vp = v.proj * v.view, rot = v.view; rot.m[12] = rot.m[13] = rot.m[14] = 0; camR = {v.view.m[0], v.view.m[4], v.view.m[8]}; camU = {v.view.m[1], v.view.m[5], v.view.m[9]}; camP = v.cam;
    vec3 L = normalize(env.sunDir); if (L.y < 0) L = normalize(vec3(-L.x, std::max(-L.y, .3f), -L.z)); // same moon direction the sky shader derives
    // three shadow maps, each covering a wider area at the same size; they move in whole texels so edges do not crawl
    vec3 up = std::fabs(L.y) > .95f ? vec3(0, 0, 1) : vec3(0, 1, 0), fwd = normalize(inverse(v0.view).col(2) * -1.f); mat4 lv = lookAt(L * 60.f, {}, up); vec3 sf[3]; bool redo[3]; for (int k = 0; k < 3; k++) { float R = quality.cascade[k]; redo[k] = k < 2 || frameNo % 3 == 1 || cut; sf[k] = xfPoint(lv, v.cam + fwd * (R * .6f)); float tx = 2 * R / shadowSz; vec3& f = sf[k]; f.x = std::floor(f.x / tx) * tx; f.y = std::floor(f.y / tx) * tx; if (redo[k]) lvps[k] = ortho(f.x - R, f.x + R, f.y - R, f.y + R, -f.z - 70 - R * .5f, -f.z + 30 + R) * lv; }
    FrameU u{}; u.vp = vp; for (int k = 0; k < 3; k++) u.lvp[k] = lvps[k]; u.cascade = {quality.cascade[0], quality.cascade[1], quality.cascade[2], taa ? float(frameNo % 8) : 0}; if (cut) exposure = std::max(exposure, .01f); giFrame(c, fr, v.cam, u.giMin, u.giInv); u.cam = vec4(v.cam, 1); u.sunDir = vec4(L, 0); u.sunColor = vec4(env.sunColor * env.sunIntensity, quality.shadows ? 1 : 0); u.params = {env.ambient, 1.f / shadowSz, env.time, float(ENV_MIPS - 1)}; u.mood = {env.wet, env.cloud, env.rain, 0}; for (int gi = 0; gi < 32; gi++) u.globals[gi] = globalVals[gi]; for (auto& l : lights) l.score = length(l.p - v.cam) - l.r; std::sort(lights.begin(), lights.end(), [](auto& a, auto& b) { return a.score < b.score; }); u.counts[0] = (int)std::min<size_t>(16, lights.size()); for (int i = 0; i < u.counts[0]; i++) { u.lights[i].a = vec4(lights[i].p, lights[i].r); u.lights[i].b = vec4(lights[i].c, lights[i].cosI); u.lights[i].c = vec4(lights[i].dir, lights[i].cosO); } stats.lights = u.counts[0];
        /* planar mirror: one reflected render of the scene into mirFb, sampled projectively by mode-7 (Mirror) surfaces */
        mat4 mirVPm, viewM, projM, refl; vec3 mirCam = v.cam, mirN2 = mirN; bool doMir = mirOn && mirFb && mirW > 0 && length(v.cam - mirP0) > .05f;
        if (doMir) {
            vec3 N = mirN2; if (dot(N, v.cam - mirP0) < 0) N = -N; mirN2 = N;
            mirCam = v.cam - N * (2.f * dot(v.cam - mirP0, N));
            float dn = dot(mirP0, N), Nv[3] = {N.x, N.y, N.z}; for (int col = 0; col < 4; col++) for (int row = 0; row < 4; row++) refl.m[col * 4 + row] = (col == row ? 1.f : 0.f) - 2.f * Nv[row] * Nv[col]; refl.m[12] = 2.f * dn * N.x; refl.m[13] = 2.f * dn * N.y; refl.m[14] = 2.f * dn * N.z; refl.m[15] = 1;
            viewM = v.view * refl; projM = v.proj; projM.m[5] *= -1; mirVPm = projM * viewM;
            mat4 bias; for (int k = 0; k < 16; k++) bias.m[k] = 0; bias.m[0] = .5f; bias.m[5] = -.5f; bias.m[10] = .5f; bias.m[12] = .5f; bias.m[13] = .5f; bias.m[14] = .5f; bias.m[15] = 1;
            u.mirVP = bias * mirVPm; u.mirP = {1, 0, 0, 0};
        }
        u.dbg = {env.debugView, 0, 0, 0}; memcpy(ubo[fr].map, &u, sizeof u);
        if (doMir) {
            FrameU mu = u; mu.vp = mirVPm; mu.cam = vec4(mirCam, 1); memcpy(mirUbo[fr].map, &mu, sizeof mu);
            vec4 mpl[4]; for (int i = 0; i < 4; i++) { float sg = (i & 1 ? -1.f : 1.f), rn = (float)(i / 2); mpl[i] = {mirVPm.m[3] + sg * mirVPm.m[(int)rn], mirVPm.m[7] + sg * mirVPm.m[4 + (int)rn], mirVPm.m[11] + sg * mirVPm.m[8 + (int)rn], mirVPm.m[15] + sg * mirVPm.m[12 + (int)rn]}; } for (int i = 0; i < 4; i++) { float n = length(mpl[i].xyz()); mpl[i] = {mpl[i].x / n, mpl[i].y / n, mpl[i].z / n, mpl[i].w / n}; }
            std::vector<uint32_t> mop, mbl;
            for (uint32_t i = 0; i < items.size(); i++) { auto& it = items[i]; if (it.mat->push.shading == SH_MIRROR) continue; if (dot(it.c - mirP0, mirN2) < 0.f) continue; /* centre behind plane: without oblique clipping, exclude so it cannot occlude the reflected view */ vec3 cm = xfPoint(refl, it.c); bool bad = false; for (int k = 0; k < 4; k++) { float dk = mpl[k].x * cm.x + mpl[k].y * cm.y + mpl[k].z * cm.z + mpl[k].w; if (dk < -it.r) { bad = true; break; } } if (bad) continue; it.dist = length(cm - mirCam); it.lod = 0; (it.mat->push.flags & MF_BLEND ? mbl : mop).push_back(i); }
            auto mless = [&](uint32_t a, uint32_t b) { return items[a].key != items[b].key ? items[a].key < items[b].key : items[a].dist < items[b].dist; };
            std::sort(mop.begin(), mop.end(), mless); std::sort(mbl.begin(), mbl.end(), [&](uint32_t a, uint32_t b) { return items[a].dist > items[b].dist; });
            VkClearValue cv[3]; cv[0].color = {{0, 0, 0, 1}}; cv[1].color = {{.5f, 1, .5f, 1000}}; cv[2].depthStencil = {1, 0};
            VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO}; b.renderPass = mainPass; b.framebuffer = mirFb; b.renderArea.extent = {mirW, mirH}; b.clearValueCount = 3; b.pClearValues = cv; vkCmdBeginRenderPass(c, &b, VK_SUBPASS_CONTENTS_INLINE);
            VkViewport vpt{0, (float)mirH, (float)mirW, -(float)mirH, 0, 1}; VkRect2D sc{{0, 0}, {mirW, mirH}}; vkCmdSetViewport(c, 0, 1, &vpt); vkCmdSetScissor(c, 0, 1, &sc);
            struct { mat4 m; vec3 s; float t; float cloud; float pad[3]; } sp; mat4 rotM = viewM; rotM.m[12] = rotM.m[13] = rotM.m[14] = 0; sp.m = inverse(projM * rotM); sp.s = normalize(env.sunDir); sp.t = env.time; sp.cloud = env.cloud; vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pSky); vkCmdPushConstants(c, skyPL, VS_ | FS_, 0, sizeof(sp), &sp); vkCmdDraw(c, 3, 1, 0, 0);
            vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPL, 0, 1, &mirSet[fr], 0, nullptr);
            drawItems(c, mop, -1); drawItems(c, mbl, -1);
            vkCmdEndRenderPass(c);
        }
    // frustum culling + LOD selection
    vec4 pl[5]; for (int i = 0; i < 4; i++) { float sg = (i & 1 ? -1.f : 1.f), rn = (float)(i / 2); pl[i] = {vp.m[3] + sg * vp.m[(int)rn], vp.m[7] + sg * vp.m[4 + (int)rn], vp.m[11] + sg * vp.m[8 + (int)rn], vp.m[15] + sg * vp.m[12 + (int)rn]}; } for (int i = 0; i < 4; i++) { float n = length(pl[i].xyz()); pl[i] = {pl[i].x / n, pl[i].y / n, pl[i].z / n, pl[i].w / n}; }
    std::vector<uint32_t> op, bl, sh[3]; float fs = v.proj.m[5]; items.reserve(items.size() * 2 + 64); insts.reserve(insts.size() * 2 + 64); size_t nIt0 = items.size(); for (uint32_t i = 0; i < nIt0; i++) { auto& it = items[i]; it.dist = length(it.c - v.cam); float px = it.r * fs / std::max(it.dist, .01f); it.lod = px > .42f ? 0 : px > .16f ? 1 : 2; int lodB = -1; float fadeA = 1.f, fadeB = 0.f; { static const bool lodFadeOn = [] { const char* e = getenv("BLACK_LODFADE"); return !e || strcmp(e, "0") != 0; }(); if (lodFadeOn) { const float T0 = .42f, T1 = .16f, BW = .38f; if (px > T0 * (1 - BW) && px <= T0 * (1 + BW)) { float t = (px / T0 - (1 - BW)) / (2 * BW); t = t * t * (3 - 2 * t); it.lod = 0; fadeA = t; lodB = 1; fadeB = 1 - t; } else if (px > T1 * (1 - BW) && px <= T1 * (1 + BW)) { float t = (px / T1 - (1 - BW)) / (2 * BW); t = t * t * (3 - 2 * t); it.lod = 1; fadeA = t; lodB = 2; fadeB = 1 - t; } } } if (it.vatSet) { it.lod = 0; lodB = -1; } /* Batch AJ: VAT is baked against LOD0 vertices */ uint32_t fl = it.mat->push.flags; int cls = fl & MF_CUTOUT ? 2 : fl & MF_DOUBLE ? 1 : 0; it.key = uint64_t(cls) << 60 | uint64_t(it.mat->id & 0xfffff) << 24 | uint64_t(it.sub & 0xff) << 16 | uint64_t(it.lod); bool vis = true; for (int k = 0; k < 4 && vis; k++) vis = dot(pl[k].xyz(), it.c) + pl[k].w > -it.r; if (vis) (fl & MF_BLEND ? bl : op).push_back(i); if (vis && lodB >= 0) { auto& ss = it.m->subs[it.sub]; bool sameLod = !ss.count[lodB] || !ss.count[it.lod] || ss.count[lodB] == ss.count[it.lod]; if (sameLod) { if (!ss.count[it.lod] && ss.count[lodB]) { it.lod = lodB; it.key = it.key & ~uint64_t(3) | uint64_t(lodB); } } else if (fadeA <= .02f) { it.lod = lodB; it.key = it.key & ~uint64_t(3) | uint64_t(lodB); } else if (fadeB > .02f && insts.size() < MAX_INST) { insts[it.inst].misc.w = fadeA; InstanceData ci = insts[it.inst]; ci.misc.w = fadeB; Item src = it; src.lod = lodB; src.inst = (uint32_t)insts.size(); src.key = it.key & ~uint64_t(3) | uint64_t(lodB); items.push_back(src); insts.push_back(ci); (fl & MF_BLEND ? bl : op).push_back((uint32_t)items.size() - 1); } } vec3 sc = xfPoint(lv, it.c); if (it.shadow && !(fl & MF_BLEND) && quality.shadows) for (int k = 0; k < 3; k++) { float R = quality.cascade[k]; if (redo[k] && std::fabs(sc.x - sf[k].x) < R + it.r && std::fabs(sc.y - sf[k].y) < R + it.r && it.r > R * .0025f) sh[k].push_back(i); } }
    auto less = [&](uint32_t a, uint32_t b) { return items[a].key != items[b].key ? items[a].key < items[b].key : items[a].dist < items[b].dist; }; std::sort(op.begin(), op.end(), less); for (auto& q : sh) std::sort(q.begin(), q.end(), less); std::sort(bl.begin(), bl.end(), [&](uint32_t a, uint32_t b) { return items[a].dist > items[b].dist; });
    renderEnv(c);
    for (int k = 0; k < 3; k++) if (redo[k]) { VkClearValue cv; cv.depthStencil = {1, 0}; VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO}; b.renderPass = shadowPass; b.framebuffer = shadowFb[k]; b.renderArea.extent = {(uint32_t)shadowSz, (uint32_t)shadowSz}; b.clearValueCount = 1; b.pClearValues = &cv; vkCmdBeginRenderPass(c, &b, VK_SUBPASS_CONTENTS_INLINE); VkViewport vpt{0, 0, (float)shadowSz, (float)shadowSz, 0, 1}; vkCmdSetViewport(c, 0, 1, &vpt); vkCmdSetScissor(c, 0, 1, &b.renderArea); vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPL, 0, 1, &frameSet[fr], 0, nullptr); drawItems(c, sh[k], k); vkCmdEndRenderPass(c); }
    { VkClearValue cv[3]; cv[0].color = {{0, 0, 0, 1}}; cv[1].color = {{.5f, 1, .5f, 1000}}; cv[2].depthStencil = {1, 0}; VkRenderPassBeginInfo b{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO}; b.renderPass = mainPass; b.framebuffer = T.main; b.renderArea.extent = {rw, rh}; b.clearValueCount = 3; b.pClearValues = cv; vkCmdBeginRenderPass(c, &b, VK_SUBPASS_CONTENTS_INLINE); VkViewport vpt{0, (float)rh, (float)rw, -(float)rh, 0, 1}; vkCmdSetViewport(c, 0, 1, &vpt); vkCmdSetScissor(c, 0, 1, &b.renderArea); vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPL, 0, 1, &frameSet[fr], 0, nullptr); drawItems(c, op, -1);
        struct { mat4 m; vec3 s; float t; float cloud; float pad[3]; } sp; sp.m = inverse(v.proj * rot); sp.s = normalize(env.sunDir); sp.t = env.time; sp.cloud = env.cloud; vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pSky); vkCmdPushConstants(c, skyPL, VS_ | FS_, 0, sizeof(sp), &sp); vkCmdDraw(c, 3, 1, 0, 0);
        vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPL, 0, 1, &frameSet[fr], 0, nullptr); drawItems(c, bl, -1);
            drawOceans(c);
            drawSprites(c, v);

        size_t o = 0; auto dyn = [&](std::vector<ColorVertex>& a, VkPipeline p) { if (a.empty()) return; size_t n = std::min(a.size(), MAX_DYN - o); memcpy((ColorVertex*)dynV[fr].map + o, a.data(), n * sizeof(ColorVertex)); vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, p); vkCmdPushConstants(c, colorPL, VS_, 0, 64, &vp); VkDeviceSize z = 0; vkCmdBindVertexBuffers(c, 0, 1, &dynV[fr].h, &z); vkCmdDraw(c, (uint32_t)n, 1, (uint32_t)o, 0); o += n; }; dyn(lines, pLine); dyn(tris, pTri); dyn(linesTop, pLineTop); vkCmdEndRenderPass(c); }
    OutlineU ou{}; ou.invVP = inverse(vp); ou.lvp = lvps[1]; ou.cam = v.cam; ou.time = env.time; ou.ldir = L; ou.lint = env.sunIntensity; ou.lcol = env.sunColor * env.sunIntensity; ou.thick = env.outline * std::max(1.f, rh / 900.f); ou.texel = {1.f / rw, 1.f / rh}; ou.dth = ou.nth = 1; ou.ocol = env.outlineColor; ou.ao = 0; /* outline-pass GTAO superseded by the dedicated SSAO pass (Batch AE) */ ou.ssr = 0; /* outline SSR superseded by the dedicated pass (Batch AF) */ ou.fog = env.fog; ou.exposure = env.exposure; memcpy(outlineU[fr].map, &ou, sizeof ou); fullscreen(c, colorPass, T.outline, rw, rh, pOutline, outlinePL, outlineSet[fr], nullptr, 0);
    { // SSAO (Batch AE): half-res hemisphere gather from ND + bilateral blur, composited in postprocess
        struct SSAOPush { mat4 viewRot; vec4 projP; vec4 misc; } sp{v.view, {v.proj.m[0], v.proj.m[5], 0.8f, std::clamp(env.ao, 0.f, 3.f) * 0.75f}, {rw ? 1.f / rw : 0, rh ? 1.f / rh : 0, 0.02f, 0}};
        fullscreen(c, colorPass, T.aoF, T.aoT.w, T.aoT.h_, pSSAO, ssaoPL, ssaoSet, &sp, sizeof sp);
        struct AOBlurPush { vec4 tex; } bp{{T.aoT.w ? 1.f / T.aoT.w : 0, T.aoT.h_ ? 1.f / T.aoT.h_ : 0, 0, 0}};
        fullscreen(c, colorPass, T.aoBF, T.aoB.w, T.aoB.h_, pAOBlur, aoBlurPL, aoBlurSet, &bp, sizeof bp);
    }
    // carry earlier frames over (TAA), then glow, light meter and grading
    int hi = frameNo & 1; mat4 vpn = v0.proj * v0.view; if (length(v.cam - prevCam) > 4) cut = true; { struct { mat4 p; vec4 cam, r0, rx, ry; } q; q.p = prevVP; q.cam = vec4(v.cam, .9f); vec3 X = camR / v0.proj.m[0], Y = camU / v0.proj.m[5]; q.r0 = vec4(fwd - X + Y, cut || !taa ? 1.f : 0.f); q.rx = vec4(X * 2.f, 0); q.ry = vec4(Y * -2.f, 0); fullscreen(c, colorPass, T.histF[hi], rw, rh, pTaa, triplePL, taaSet[hi], &q, 128); } prevVP = vpn; prevCam = v.cam; cut = false;
    auto step = [&](VkFramebuffer f, const Image& i, VkDescriptorSet s, vec4 p) { fullscreen(c, colorPass, f, i.w, i.h_, pBloom, triplePL, s, &p, 16); }; step(T.downF[0], T.down[0], downSet[hi], {0, 0, 0, 0}); step(T.downF[1], T.down[1], chainSet[1], {1, env.bloomThreshold / exposure, 0, 0}); for (int k = 2; k < 6; k++) step(T.downF[k], T.down[k], chainSet[k], {2, 0, 0, 0}); for (int k = 4; k > 0; k--) step(T.upF[k], T.up[k], upSet[k], {3, 0, 1, .75f});
    { vec4 p{0, 0, 0, 0}; fullscreen(c, envPass, meterF, 32, 18, pMeter, triplePL, meterSet, &p, 16); Gpu::barrier(c, meter.h, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {32, 18, 1}; vkCmdCopyImageToBuffer(c, meter.h, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, meterB[fr].h, 1, &r); meterOk[fr] = true; }
    struct { float bt, bi, sat, con; vec3 tint; float vig; float exp, glitch, gt, grain, ca; } pp{env.bloomThreshold, env.bloom * .16f * exposure, env.saturation, env.contrast, env.tint, env.vignette, exposure, glitch, float(frameNo % 36000) / 60.f, env.grain, env.ca}; { // SSR (Batch AF): half-res view-space ray march vs ND, samples TAA history color
        struct SSRPush { mat4 viewRot; vec4 projP; vec4 prm; } rp{v.view, {v.proj.m[0], v.proj.m[5], 0, 0}, {std::clamp(env.ssr, 0.f, 2.f), 0.3f, 0.04f, 0}};
        fullscreen(c, colorPass, T.ssrF, T.ssrT.w, T.ssrT.h_, pSSR, ssrPL, ssrSet[hi], &rp, sizeof rp);
    } fullscreen(c, ldrPass, T.post, rw, rh, pPost, postPL, postSet[hi], &pp, sizeof pp); if (quality.fsr) { vec4 ep{rw ? 1.f / float(rw) : 0, rh ? 1.f / float(rh) : 0, outW ? float(rw) / float(outW) : 1, 0}; fullscreen(c, envPass, T.easuF, outW, outH, pFsr, texPL, fsrSet, &ep, 16); vec4 rp{quality.fsrSharp, 0, 0, 0}; fullscreen(c, outPass, T.fxaa, outW, outH, pRcas, texPL, rcasSet, &rp, 16); } else { vec4 fx{quality.sharpen, 0, 0, 0}; fullscreen(c, outPass, T.fxaa, outW, outH, pFxaa, texPL, fxaaSet, &fx, 16); } stats.cpuMs = float((now() - t0) * 1000);
}
}
