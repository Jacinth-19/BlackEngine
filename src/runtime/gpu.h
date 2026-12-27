// Black Engine - thin Vulkan 1.1 layer (device, swapchain, memory, pipelines)
#pragma once
#include "volk.h"
#include "vk_mem_alloc.h"
#include <vector>
#include <string>
#include <functional>
#include <map>
namespace blk {
#define VKC(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) ::blk::vkFail(r_, #x); } while (0)
void vkFail(VkResult r, const char* what);
struct Buffer { VkBuffer h = 0; VmaAllocation a = 0; void* map = nullptr; VkDeviceSize size = 0; };
struct Image { VkImage h = 0; VmaAllocation a = 0; VkImageView view = 0; VkFormat fmt = VK_FORMAT_UNDEFINED; uint32_t w = 0, h_ = 0, mips = 1, layers = 1; };
constexpr int FRAMES = 2;
struct Gpu {
    VkInstance inst = 0; VkPhysicalDevice phys = 0; VkDevice dev = 0; VkQueue queue = 0; uint32_t qf = 0; VmaAllocator vma = 0; VkPhysicalDeviceProperties props{}; bool astc = false, mobile = false, f16 = false; std::string gpuName;
    int pref = 0; /* GPU pick: 0 auto(best) 1 integrated 2 discrete; BLACK_GPU_PREF env overrides */
    VkSurfaceKHR surface = 0; VkSwapchainKHR swap = 0; VkFormat swapFmt = VK_FORMAT_UNDEFINED; uint32_t sw = 0, sh = 0; bool vsync = true, swapDirty = false; std::vector<VkImage> swapImgs; std::vector<VkImageView> swapViews; std::vector<VkFramebuffer> swapFbs; std::vector<VkSemaphore> doneSem; VkRenderPass swapPass = 0;
    struct Frame { VkCommandPool pool = 0; VkCommandBuffer cmd = 0; VkSemaphore acquire = 0; VkFence fence = 0; VkQueryPool ts = 0; bool tsValid = false; } frames[FRAMES]; int fi = 0; uint32_t imageIndex = 0; float gpuMs = 0;
    VkPipelineCache cache = 0; VkDescriptorPool dpool = 0;
    /* Batch AI: async/persistent pipeline caching. pipeCachePath empty =
       in-memory only. thread_local cache used by pipelineAsync workers. */
    std::string pipeCachePath; std::map<std::string, VkShaderModule> shaderCache; std::vector<VkShaderModule> shaderList; unsigned pipeCount = 0, pipeCacheBuilt = 0;
    void savePipeCache(); VkSampler sampLinear = 0, sampRepeat = 0, sampShadow = 0, sampNearest = 0;
    bool init(const std::vector<const char*>& exts, std::function<VkSurfaceKHR(VkInstance)> mk, bool validate);
    void setSurface(VkSurfaceKHR s); void dropSurface(); void createSwap(uint32_t w, uint32_t h); void destroySwap();
    VkCommandBuffer beginFrame(uint32_t w, uint32_t h); void beginSwapPass(VkCommandBuffer c); void endFrame(VkCommandBuffer c); void waitIdle() { if (dev) vkDeviceWaitIdle(dev); }
    Buffer buffer(VkDeviceSize n, VkBufferUsageFlags u, bool host); void destroy(Buffer& b); Buffer upload(const void* d, VkDeviceSize n, VkBufferUsageFlags u);
    Image image(uint32_t w, uint32_t h, VkFormat f, VkImageUsageFlags u, uint32_t mips = 1, uint32_t layers = 1); Image volume(uint32_t w, uint32_t h, uint32_t d, VkFormat f); void destroy(Image& i); VkImageView view(const Image& i, VkImageViewType t, uint32_t mip, uint32_t mipN, uint32_t layer, uint32_t layerN);
    void immediate(const std::function<void(VkCommandBuffer)>& f); void uploadImage(Image& i, const void* d, size_t n, const std::vector<size_t>& mipOff);
    static void barrier(VkCommandBuffer c, VkImage i, VkImageLayout a, VkImageLayout b, VkImageAspectFlags asp = VK_IMAGE_ASPECT_COLOR_BIT, uint32_t baseMip = 0, uint32_t mips = VK_REMAINING_MIP_LEVELS);
    VkRenderPass pass(const std::vector<VkFormat>& color, VkFormat depth, bool clear, VkImageLayout final, bool keepDepth); VkFramebuffer framebuffer(VkRenderPass p, const std::vector<VkImageView>& v, uint32_t w, uint32_t h);
    VkShaderModule shader(const std::string& name); VkDescriptorSetLayout setLayout(const std::vector<VkDescriptorSetLayoutBinding>& b); VkDescriptorSet set(VkDescriptorSetLayout l); void bindImage(VkDescriptorSet s, uint32_t b, VkImageView v, VkSampler sm, VkImageLayout l = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); void bindBuffer(VkDescriptorSet s, uint32_t b, const Buffer& bf, VkDescriptorType t);
    struct PipeDesc { std::string vs, fs; VkPipelineLayout layout = 0; VkRenderPass pass = 0; std::vector<VkVertexInputBindingDescription> vb; std::vector<VkVertexInputAttributeDescription> va; VkCullModeFlags cull = VK_CULL_MODE_NONE; VkFrontFace front = VK_FRONT_FACE_COUNTER_CLOCKWISE; bool depthTest = false, depthWrite = false; VkCompareOp cmp = VK_COMPARE_OP_LESS_OR_EQUAL; int blend = 0; int targets = 1; bool bias = false; bool lines = false; bool writeAux = true; std::vector<int32_t> spec; };
    VkPipeline pipeline(const PipeDesc& d);
    VkPipeline pipelineWithCache(const PipeDesc& d, VkPipelineCache c);
    /* Batch AI: build many pipelines in parallel (per-thread caches merged
       into the shared cache afterwards). results[i] = pipeline for jobs[i].
       Set useAsync=false (env BLACK_PIPE_SYNC=1) for the serial path. */
    void pipelineAsync(const std::vector<PipeDesc>& jobs, std::vector<VkPipeline>& results); VkPipelineLayout layout(const std::vector<VkDescriptorSetLayout>& s, uint32_t push, VkShaderStageFlags st);
    int pipeThreads = 0; size_t memUsed(size_t* budget);
};
extern Gpu gpu;
}
