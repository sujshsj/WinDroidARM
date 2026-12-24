#define VK_NO_PROTOTYPES
#ifdef __ANDROID__
#define VK_USE_PLATFORM_ANDROID_KHR
#include <android/native_window.h>
#endif
#include <vulkan/vulkan.h>

#include "windroid/json_util.hpp"
#include "windroid/logger.hpp"
#include "windroid/shaders_spv.hpp"
#include "windroid/vulkan_detector.hpp"
#include "windroid/vulkan_renderer.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <dlfcn.h>
#include <sstream>
#include <vector>

namespace windroid {

namespace {

struct PushConstants {
    uint32_t mode;
    uint32_t swizzleBgra;
    float timeSec;
    float aspectScaleX;
    float aspectScaleY;
    uint32_t reserved0;
    uint32_t reserved1;
    uint32_t reserved2;
};

struct VkApi {
    void* lib = nullptr;
    PFN_vkGetInstanceProcAddr getInstanceProcAddr = nullptr;
    PFN_vkGetDeviceProcAddr getDeviceProcAddr = nullptr;
    PFN_vkCreateInstance createInstance = nullptr;
    PFN_vkDestroyInstance destroyInstance = nullptr;
    PFN_vkEnumerateInstanceExtensionProperties enumInstExt = nullptr;
    PFN_vkEnumerateInstanceLayerProperties enumInstLayers = nullptr;
    PFN_vkEnumeratePhysicalDevices enumPhys = nullptr;
    PFN_vkGetPhysicalDeviceProperties getPhysProps = nullptr;
    PFN_vkGetPhysicalDeviceMemoryProperties getPhysMemProps = nullptr;
    PFN_vkGetPhysicalDeviceQueueFamilyProperties getQueueProps = nullptr;
    PFN_vkEnumerateDeviceExtensionProperties enumDevExt = nullptr;
    PFN_vkCreateDevice createDevice = nullptr;
    PFN_vkDestroyDevice destroyDevice = nullptr;
    PFN_vkGetDeviceQueue getDeviceQueue = nullptr;
    PFN_vkDeviceWaitIdle deviceWaitIdle = nullptr;
    PFN_vkDestroySurfaceKHR destroySurface = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR getSurfaceSupport = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR getSurfaceCaps = nullptr;
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR getSurfaceFormats = nullptr;
    PFN_vkGetPhysicalDeviceSurfacePresentModesKHR getPresentModes = nullptr;
#ifdef __ANDROID__
    PFN_vkCreateAndroidSurfaceKHR createAndroidSurface = nullptr;
#endif
    PFN_vkCreateSwapchainKHR createSwapchain = nullptr;
    PFN_vkDestroySwapchainKHR destroySwapchain = nullptr;
    PFN_vkGetSwapchainImagesKHR getSwapchainImages = nullptr;
    PFN_vkAcquireNextImageKHR acquireNextImage = nullptr;
    PFN_vkQueuePresentKHR queuePresent = nullptr;
    PFN_vkCreateImageView createImageView = nullptr;
    PFN_vkDestroyImageView destroyImageView = nullptr;
    PFN_vkCreateImage createImage = nullptr;
    PFN_vkDestroyImage destroyImage = nullptr;
    PFN_vkGetImageMemoryRequirements getImageMemReq = nullptr;
    PFN_vkCreateBuffer createBuffer = nullptr;
    PFN_vkDestroyBuffer destroyBuffer = nullptr;
    PFN_vkGetBufferMemoryRequirements getBufferMemReq = nullptr;
    PFN_vkAllocateMemory allocMem = nullptr;
    PFN_vkFreeMemory freeMem = nullptr;
    PFN_vkBindImageMemory bindImageMem = nullptr;
    PFN_vkBindBufferMemory bindBufferMem = nullptr;
    PFN_vkMapMemory mapMem = nullptr;
    PFN_vkUnmapMemory unmapMem = nullptr;
    PFN_vkCreateSampler createSampler = nullptr;
    PFN_vkDestroySampler destroySampler = nullptr;
    PFN_vkCreateRenderPass createRenderPass = nullptr;
    PFN_vkDestroyRenderPass destroyRenderPass = nullptr;
    PFN_vkCreateFramebuffer createFramebuffer = nullptr;
    PFN_vkDestroyFramebuffer destroyFramebuffer = nullptr;
    PFN_vkCreateDescriptorSetLayout createDescLayout = nullptr;
    PFN_vkDestroyDescriptorSetLayout destroyDescLayout = nullptr;
    PFN_vkCreateDescriptorPool createDescPool = nullptr;
    PFN_vkDestroyDescriptorPool destroyDescPool = nullptr;
    PFN_vkAllocateDescriptorSets allocDescSets = nullptr;
    PFN_vkUpdateDescriptorSets updateDescSets = nullptr;
    PFN_vkCreatePipelineLayout createPipelineLayout = nullptr;
    PFN_vkDestroyPipelineLayout destroyPipelineLayout = nullptr;
    PFN_vkCreateShaderModule createShaderModule = nullptr;
    PFN_vkDestroyShaderModule destroyShaderModule = nullptr;
    PFN_vkCreateGraphicsPipelines createGraphicsPipelines = nullptr;
    PFN_vkDestroyPipeline destroyPipeline = nullptr;
    PFN_vkCreateCommandPool createCmdPool = nullptr;
    PFN_vkDestroyCommandPool destroyCmdPool = nullptr;
    PFN_vkAllocateCommandBuffers allocCmdBuffers = nullptr;
    PFN_vkResetCommandBuffer resetCmdBuffer = nullptr;
    PFN_vkBeginCommandBuffer beginCmdBuffer = nullptr;
    PFN_vkEndCommandBuffer endCmdBuffer = nullptr;
    PFN_vkCmdBeginRenderPass cmdBeginRenderPass = nullptr;
    PFN_vkCmdEndRenderPass cmdEndRenderPass = nullptr;
    PFN_vkCmdBindPipeline cmdBindPipeline = nullptr;
    PFN_vkCmdBindDescriptorSets cmdBindDescSets = nullptr;
    PFN_vkCmdPushConstants cmdPushConstants = nullptr;
    PFN_vkCmdSetViewport cmdSetViewport = nullptr;
    PFN_vkCmdSetScissor cmdSetScissor = nullptr;
    PFN_vkCmdDraw cmdDraw = nullptr;
    PFN_vkCmdPipelineBarrier cmdPipelineBarrier = nullptr;
    PFN_vkCmdCopyBufferToImage cmdCopyBufferToImage = nullptr;
    PFN_vkQueueSubmit queueSubmit = nullptr;
    PFN_vkCreateSemaphore createSemaphore = nullptr;
    PFN_vkDestroySemaphore destroySemaphore = nullptr;
    PFN_vkCreateFence createFence = nullptr;
    PFN_vkDestroyFence destroyFence = nullptr;
    PFN_vkWaitForFences waitForFences = nullptr;
    PFN_vkResetFences resetFences = nullptr;
};

template <typename Fn>
void LoadInst(const VkApi& vk, VkInstance inst, Fn& fn, const char* name) {
    fn = reinterpret_cast<Fn>(vk.getInstanceProcAddr(inst, name));
}

template <typename Fn>
void LoadDev(const VkApi& vk, VkDevice dev, Fn& fn, const char* name) {
    fn = reinterpret_cast<Fn>(vk.getDeviceProcAddr(dev, name));
}

uint32_t FindMemoryType(
    const VkPhysicalDeviceMemoryProperties& memProps,
    uint32_t typeBits,
    VkMemoryPropertyFlags required) {
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeBits & (1u << i)) && ((memProps.memoryTypes[i].propertyFlags & required) == required)) {
            return i;
        }
    }
    return UINT32_MAX;
}

} // namespace

struct VulkanRenderer::Impl {
    VkApi vk;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physDevice = VK_NULL_HANDLE;
    VkPhysicalDeviceMemoryProperties memProps{};
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;
    uint32_t graphicsFamily = 0;

    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat swapchainFormat = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D swapchainExtent{0, 0};
    std::vector<VkImage> swapchainImages;
    std::vector<VkImageView> swapchainViews;
    std::vector<VkFramebuffer> framebuffers;

    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkDescriptorSetLayout descSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkDescriptorSet descSet = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkSemaphore imgAvailable = VK_NULL_HANDLE;
    VkSemaphore renderFinished = VK_NULL_HANDLE;
    VkFence inFlight = VK_NULL_HANDLE;

    // Guest 2D texture + staging buffer
    VkImage guestImage = VK_NULL_HANDLE;
    VkDeviceMemory guestImageMem = VK_NULL_HANDLE;
    VkImageView guestImageView = VK_NULL_HANDLE;
    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;
    uint64_t guestImageAllocId = 0;
    uint64_t stagingAllocId = 0;
    uint32_t guestTexWidth = 0;
    uint32_t guestTexHeight = 0;
    uint64_t lastFrameSeq = 0;
    PixelFormat lastPixelFormat = PixelFormat::BGRA8888;
    std::vector<uint8_t> scratchPixels;

    bool initialized = false;
    bool surfaceAttached = false;
    uint32_t requestedWidth = 0;
    uint32_t requestedHeight = 0;
    std::string selectedGpuName;
    std::string apiVersion;
    uint64_t framesPresented = 0;
    uint64_t swapchainRecreations = 0;
    std::string lastError;
    std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point lastFrameTime = std::chrono::steady_clock::now();

    void DestroyGuestTexture(ResourceManager& rm) {
        if (device == VK_NULL_HANDLE) return;
        if (guestImageView) { vk.destroyImageView(device, guestImageView, nullptr); guestImageView = VK_NULL_HANDLE; }
        if (guestImage) { vk.destroyImage(device, guestImage, nullptr); guestImage = VK_NULL_HANDLE; }
        if (guestImageMem) { vk.freeMem(device, guestImageMem, nullptr); guestImageMem = VK_NULL_HANDLE; }
        if (stagingBuffer) { vk.destroyBuffer(device, stagingBuffer, nullptr); stagingBuffer = VK_NULL_HANDLE; }
        if (stagingMem) { vk.freeMem(device, stagingMem, nullptr); stagingMem = VK_NULL_HANDLE; }
        if (guestImageAllocId) { rm.ReleaseAllocation(guestImageAllocId); guestImageAllocId = 0; }
        if (stagingAllocId) { rm.ReleaseAllocation(stagingAllocId); stagingAllocId = 0; }
        guestTexWidth = 0;
        guestTexHeight = 0;
    }

    void DestroySwapchainObjects() {
        if (device == VK_NULL_HANDLE) return;
        for (auto fb : framebuffers) { if (fb) vk.destroyFramebuffer(device, fb, nullptr); }
        framebuffers.clear();
        if (pipeline) { vk.destroyPipeline(device, pipeline, nullptr); pipeline = VK_NULL_HANDLE; }
        if (renderPass) { vk.destroyRenderPass(device, renderPass, nullptr); renderPass = VK_NULL_HANDLE; }
        for (auto iv : swapchainViews) { if (iv) vk.destroyImageView(device, iv, nullptr); }
        swapchainViews.clear();
        swapchainImages.clear();
        if (swapchain) { vk.destroySwapchain(device, swapchain, nullptr); swapchain = VK_NULL_HANDLE; }
        swapchainExtent = {0, 0};
    }

    ErrorInfo EnsureGuestTexture(ResourceManager& rm, uint32_t w, uint32_t h) {
        if (guestImage && guestTexWidth == w && guestTexHeight == h) {
            return ErrorInfo::Success();
        }
        vk.deviceWaitIdle(device);
        DestroyGuestTexture(rm);

        const uint64_t byteSize = static_cast<uint64_t>(w) * static_cast<uint64_t>(h) * 4ULL;
        auto imgReg = rm.RegisterAllocation(ResourceKind::GUEST_TEXTURE, byteSize, "guest_fb_image");
        if (!imgReg) return imgReg.Error();
        auto stgReg = rm.RegisterAllocation(ResourceKind::STAGING_BUFFER, byteSize, "guest_fb_staging");
        if (!stgReg) {
            rm.ReleaseAllocation(imgReg.Value());
            return stgReg.Error();
        }
        guestImageAllocId = imgReg.Value();
        stagingAllocId = stgReg.Value();

        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = VK_FORMAT_R8G8B8A8_UNORM;
        ici.extent = {w, h, 1};
        ici.mipLevels = 1;
        ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vk.createImage(device, &ici, nullptr, &guestImage) != VK_SUCCESS) {
            DestroyGuestTexture(rm);
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkCreateImage failed for guest framebuffer");
        }

        VkMemoryRequirements imgReq{};
        vk.getImageMemReq(device, guestImage, &imgReq);
        uint32_t imgMemType = FindMemoryType(memProps, imgReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (imgMemType == UINT32_MAX) {
            DestroyGuestTexture(rm);
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "No device-local memory type for guest texture");
        }
        VkMemoryAllocateInfo imgAlloc{};
        imgAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        imgAlloc.allocationSize = imgReq.size;
        imgAlloc.memoryTypeIndex = imgMemType;
        if (vk.allocMem(device, &imgAlloc, nullptr, &guestImageMem) != VK_SUCCESS) {
            DestroyGuestTexture(rm);
            return ErrorInfo::Make(ErrorCode::OUT_OF_MEMORY, "vkAllocateMemory failed for guest texture");
        }
        vk.bindImageMem(device, guestImage, guestImageMem, 0);

        VkImageViewCreateInfo ivci{};
        ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivci.image = guestImage;
        ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivci.format = VK_FORMAT_R8G8B8A8_UNORM;
        ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vk.createImageView(device, &ivci, nullptr, &guestImageView) != VK_SUCCESS) {
            DestroyGuestTexture(rm);
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkCreateImageView failed for guest texture");
        }

        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = byteSize;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vk.createBuffer(device, &bci, nullptr, &stagingBuffer) != VK_SUCCESS) {
            DestroyGuestTexture(rm);
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkCreateBuffer failed for guest staging buffer");
        }
        VkMemoryRequirements bufReq{};
        vk.getBufferMemReq(device, stagingBuffer, &bufReq);
        uint32_t bufMemType = FindMemoryType(
            memProps, bufReq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (bufMemType == UINT32_MAX) {
            DestroyGuestTexture(rm);
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "No host-visible coherent memory for staging buffer");
        }
        VkMemoryAllocateInfo bufAlloc{};
        bufAlloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        bufAlloc.allocationSize = bufReq.size;
        bufAlloc.memoryTypeIndex = bufMemType;
        if (vk.allocMem(device, &bufAlloc, nullptr, &stagingMem) != VK_SUCCESS) {
            DestroyGuestTexture(rm);
            return ErrorInfo::Make(ErrorCode::OUT_OF_MEMORY, "vkAllocateMemory failed for staging buffer");
        }
        vk.bindBufferMem(device, stagingBuffer, stagingMem, 0);

        VkDescriptorImageInfo dii{};
        dii.sampler = sampler;
        dii.imageView = guestImageView;
        dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = descSet;
        write.dstBinding = 0;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &dii;
        vk.updateDescSets(device, 1, &write, 0, nullptr);

        guestTexWidth = w;
        guestTexHeight = h;
        return ErrorInfo::Success();
    }

    ErrorInfo CreateSwapchainAndPipeline(uint32_t width, uint32_t height) {
        if (!surface) return ErrorInfo::Make(ErrorCode::NOT_INITIALIZED, "No surface attached");
        DestroySwapchainObjects();

        VkSurfaceCapabilitiesKHR caps{};
        VkResult res = vk.getSurfaceCaps(physDevice, surface, &caps);
        if (res != VK_SUCCESS) {
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed");
        }

        uint32_t fmtCount = 0;
        vk.getSurfaceFormats(physDevice, surface, &fmtCount, nullptr);
        if (fmtCount == 0) return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "No surface formats reported");
        std::vector<VkSurfaceFormatKHR> formats(fmtCount);
        vk.getSurfaceFormats(physDevice, surface, &fmtCount, formats.data());

        VkSurfaceFormatKHR chosen = formats[0];
        for (const auto& f : formats) {
            if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) {
                chosen = f;
                break;
            }
        }
        swapchainFormat = chosen.format;

        if (caps.currentExtent.width != UINT32_MAX) {
            swapchainExtent = caps.currentExtent;
        } else {
            swapchainExtent.width = std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width);
            swapchainExtent.height = std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }

        uint32_t imgCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imgCount > caps.maxImageCount) imgCount = caps.maxImageCount;

        VkSwapchainCreateInfoKHR sci{};
        sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        sci.surface = surface;
        sci.minImageCount = imgCount;
        sci.imageFormat = chosen.format;
        sci.imageColorSpace = chosen.colorSpace;
        sci.imageExtent = swapchainExtent;
        sci.imageArrayLayers = 1;
        sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        sci.preTransform = (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR)
            ? VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR
            : caps.currentTransform;
        sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        sci.presentMode = VK_PRESENT_MODE_FIFO_KHR; // Guaranteed supported; avoids overheating/tearing.
        sci.clipped = VK_TRUE;

        if (vk.createSwapchain(device, &sci, nullptr, &swapchain) != VK_SUCCESS) {
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkCreateSwapchainKHR failed");
        }

        uint32_t scCount = 0;
        vk.getSwapchainImages(device, swapchain, &scCount, nullptr);
        swapchainImages.resize(scCount);
        vk.getSwapchainImages(device, swapchain, &scCount, swapchainImages.data());

        swapchainViews.reserve(scCount);
        for (VkImage img : swapchainImages) {
            VkImageViewCreateInfo ivci{};
            ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            ivci.image = img;
            ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
            ivci.format = swapchainFormat;
            ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VkImageView iv = VK_NULL_HANDLE;
            if (vk.createImageView(device, &ivci, nullptr, &iv) != VK_SUCCESS) {
                return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkCreateImageView failed for swapchain image");
            }
            swapchainViews.push_back(iv);
        }

        VkAttachmentDescription colorAtt{};
        colorAtt.format = swapchainFormat;
        colorAtt.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtt.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAtt.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAtt.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorAtt.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;

        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL;
        dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &colorAtt;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &subpass;
        rpci.dependencyCount = 1;
        rpci.pDependencies = &dep;
        if (vk.createRenderPass(device, &rpci, nullptr, &renderPass) != VK_SUCCESS) {
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkCreateRenderPass failed");
        }

        VkShaderModuleCreateInfo vsInfo{}; vsInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        vsInfo.codeSize = shaders::kFullscreenQuadVertSpvSizeBytes;
        vsInfo.pCode = shaders::kFullscreenQuadVertSpv;
        VkShaderModule vertMod = VK_NULL_HANDLE;
        if (vk.createShaderModule(device, &vsInfo, nullptr, &vertMod) != VK_SUCCESS) {
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "Failed creating vertex shader module");
        }

        VkShaderModuleCreateInfo fsInfo{}; fsInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        fsInfo.codeSize = shaders::kFramebufferBlitFragSpvSizeBytes;
        fsInfo.pCode = shaders::kFramebufferBlitFragSpv;
        VkShaderModule fragMod = VK_NULL_HANDLE;
        if (vk.createShaderModule(device, &fsInfo, nullptr, &fragMod) != VK_SUCCESS) {
            vk.destroyShaderModule(device, vertMod, nullptr);
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "Failed creating fragment shader module");
        }

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertMod;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fragMod;
        stages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        VkPipelineInputAssemblyStateCreateInfo ia{}; ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkDynamicState dynStates[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{}; dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dyn.dynamicStateCount = 2;
        dyn.pDynamicStates = dynStates;

        VkPipelineViewportStateCreateInfo vp{}; vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1;
        vp.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rs{}; rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo ms{}; ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo cb{}; cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;

        VkGraphicsPipelineCreateInfo gpci{}; gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia;
        gpci.pViewportState = &vp;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &dyn;
        gpci.layout = pipelineLayout;
        gpci.renderPass = renderPass;
        gpci.subpass = 0;

        res = vk.createGraphicsPipelines(device, VK_NULL_HANDLE, 1, &gpci, nullptr, &pipeline);
        vk.destroyShaderModule(device, fragMod, nullptr);
        vk.destroyShaderModule(device, vertMod, nullptr);
        if (res != VK_SUCCESS) {
            return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkCreateGraphicsPipelines failed");
        }

        framebuffers.reserve(swapchainViews.size());
        for (VkImageView iv : swapchainViews) {
            VkFramebufferCreateInfo fbci{}; fbci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            fbci.renderPass = renderPass;
            fbci.attachmentCount = 1;
            fbci.pAttachments = &iv;
            fbci.width = swapchainExtent.width;
            fbci.height = swapchainExtent.height;
            fbci.layers = 1;
            VkFramebuffer fb = VK_NULL_HANDLE;
            if (vk.createFramebuffer(device, &fbci, nullptr, &fb) != VK_SUCCESS) {
                return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, "vkCreateFramebuffer failed");
            }
            framebuffers.push_back(fb);
        }
        return ErrorInfo::Success();
    }
};

VulkanRenderer::VulkanRenderer(
    ResourceManager& resourceManager,
    PerformanceEngine& perfEngine,
    DisplayBuffer& displayBuffer)
    : impl_(std::make_unique<Impl>()),
      resourceManager_(resourceManager),
      perfEngine_(perfEngine),
      displayBuffer_(displayBuffer) {}

VulkanRenderer::~VulkanRenderer() {
    Shutdown();
}

ErrorInfo VulkanRenderer::Initialize(bool enableValidation) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (impl_->initialized) {
        return ErrorInfo::Success();
    }

    auto& vk = impl_->vk;
#ifdef __ANDROID__
    vk.lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
#else
    vk.lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!vk.lib) vk.lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
#endif
    if (!vk.lib) {
        impl_->lastError = "Unable to load libvulkan";
        return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, impl_->lastError);
    }

    vk.getInstanceProcAddr = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(vk.lib, "vkGetInstanceProcAddr"));
    if (!vk.getInstanceProcAddr) {
        impl_->lastError = "vkGetInstanceProcAddr missing";
        dlclose(vk.lib);
        vk.lib = nullptr;
        return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, impl_->lastError);
    }

    LoadInst(vk, nullptr, vk.createInstance, "vkCreateInstance");
    LoadInst(vk, nullptr, vk.enumInstExt, "vkEnumerateInstanceExtensionProperties");
    LoadInst(vk, nullptr, vk.enumInstLayers, "vkEnumerateInstanceLayerProperties");

    std::vector<const char*> instExts;
#ifdef __ANDROID__
    instExts.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    instExts.push_back(VK_KHR_ANDROID_SURFACE_EXTENSION_NAME);
#endif

    std::vector<const char*> layers;
    if (enableValidation && vk.enumInstLayers) {
        uint32_t lCount = 0;
        if (vk.enumInstLayers(&lCount, nullptr) == VK_SUCCESS && lCount > 0) {
            std::vector<VkLayerProperties> available(lCount);
            if (vk.enumInstLayers(&lCount, available.data()) == VK_SUCCESS) {
                for (const auto& l : available) {
                    if (std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation") == 0) {
                        layers.push_back("VK_LAYER_KHRONOS_validation");
                        break;
                    }
                }
            }
        }
    }

    VkApplicationInfo appInfo{}; appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "WinDroidARM";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "WinDroidCoreM0";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo ici{}; ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &appInfo;
    ici.enabledExtensionCount = static_cast<uint32_t>(instExts.size());
    ici.ppEnabledExtensionNames = instExts.data();
    ici.enabledLayerCount = static_cast<uint32_t>(layers.size());
    ici.ppEnabledLayerNames = layers.data();

    VkResult res = vk.createInstance(&ici, nullptr, &impl_->instance);
    if (res != VK_SUCCESS) {
        impl_->lastError = "vkCreateInstance failed: " + std::to_string(res);
        dlclose(vk.lib);
        vk.lib = nullptr;
        return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, impl_->lastError);
    }

    LoadInst(vk, impl_->instance, vk.destroyInstance, "vkDestroyInstance");
    LoadInst(vk, impl_->instance, vk.enumPhys, "vkEnumeratePhysicalDevices");
    LoadInst(vk, impl_->instance, vk.getPhysProps, "vkGetPhysicalDeviceProperties");
    LoadInst(vk, impl_->instance, vk.getPhysMemProps, "vkGetPhysicalDeviceMemoryProperties");
    LoadInst(vk, impl_->instance, vk.getQueueProps, "vkGetPhysicalDeviceQueueFamilyProperties");
    LoadInst(vk, impl_->instance, vk.enumDevExt, "vkEnumerateDeviceExtensionProperties");
    LoadInst(vk, impl_->instance, vk.createDevice, "vkCreateDevice");
    LoadInst(vk, impl_->instance, vk.getDeviceProcAddr, "vkGetDeviceProcAddr");
    LoadInst(vk, impl_->instance, vk.destroySurface, "vkDestroySurfaceKHR");
    LoadInst(vk, impl_->instance, vk.getSurfaceSupport, "vkGetPhysicalDeviceSurfaceSupportKHR");
    LoadInst(vk, impl_->instance, vk.getSurfaceCaps, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    LoadInst(vk, impl_->instance, vk.getSurfaceFormats, "vkGetPhysicalDeviceSurfaceFormatsKHR");
    LoadInst(vk, impl_->instance, vk.getPresentModes, "vkGetPhysicalDeviceSurfacePresentModesKHR");
#ifdef __ANDROID__
    LoadInst(vk, impl_->instance, vk.createAndroidSurface, "vkCreateAndroidSurfaceKHR");
#endif

    uint32_t devCount = 0;
    if (vk.enumPhys(impl_->instance, &devCount, nullptr) != VK_SUCCESS || devCount == 0) {
        impl_->lastError = "No Vulkan physical devices found";
        vk.destroyInstance(impl_->instance, nullptr);
        impl_->instance = VK_NULL_HANDLE;
        dlclose(vk.lib);
        vk.lib = nullptr;
        return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, impl_->lastError);
    }

    std::vector<VkPhysicalDevice> devs(devCount);
    vk.enumPhys(impl_->instance, &devCount, devs.data());

    VkPhysicalDevice chosen = VK_NULL_HANDLE;
    uint32_t chosenQueue = 0;
    int bestRank = -1;
    for (VkPhysicalDevice d : devs) {
        uint32_t qCount = 0;
        vk.getQueueProps(d, &qCount, nullptr);
        std::vector<VkQueueFamilyProperties> queues(qCount);
        vk.getQueueProps(d, &qCount, queues.data());
        for (uint32_t qi = 0; qi < qCount; ++qi) {
            if ((queues[qi].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) continue;
            VkPhysicalDeviceProperties p{};
            vk.getPhysProps(d, &p);
            int rank = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 4 :
                       p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 3 :
                       p.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU ? 2 : 1;
            if (rank > bestRank) {
                bestRank = rank;
                chosen = d;
                chosenQueue = qi;
            }
            break;
        }
    }

    if (chosen == VK_NULL_HANDLE) {
        impl_->lastError = "No Vulkan GPU with graphics queue found";
        vk.destroyInstance(impl_->instance, nullptr);
        impl_->instance = VK_NULL_HANDLE;
        dlclose(vk.lib);
        vk.lib = nullptr;
        return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, impl_->lastError);
    }

    impl_->physDevice = chosen;
    impl_->graphicsFamily = chosenQueue;
    vk.getPhysMemProps(chosen, &impl_->memProps);
    VkPhysicalDeviceProperties props{};
    vk.getPhysProps(chosen, &props);
    impl_->selectedGpuName = props.deviceName;
    impl_->apiVersion = VulkanDetector::FormatApiVersion(props.apiVersion);

    std::vector<const char*> devExts;
#ifdef __ANDROID__
    devExts.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
#endif

    float qPrio = 1.0f;
    VkDeviceQueueCreateInfo qci{}; qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = chosenQueue;
    qci.queueCount = 1;
    qci.pQueuePriorities = &qPrio;

    VkDeviceCreateInfo dci{}; dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = static_cast<uint32_t>(devExts.size());
    dci.ppEnabledExtensionNames = devExts.data();

    res = vk.createDevice(chosen, &dci, nullptr, &impl_->device);
    if (res != VK_SUCCESS) {
        impl_->lastError = "vkCreateDevice failed: " + std::to_string(res);
        vk.destroyInstance(impl_->instance, nullptr);
        impl_->instance = VK_NULL_HANDLE;
        dlclose(vk.lib);
        vk.lib = nullptr;
        return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, impl_->lastError);
    }

    VkDevice d = impl_->device;
    LoadDev(vk, d, vk.destroyDevice, "vkDestroyDevice");
    LoadDev(vk, d, vk.getDeviceQueue, "vkGetDeviceQueue");
    LoadDev(vk, d, vk.deviceWaitIdle, "vkDeviceWaitIdle");
    LoadDev(vk, d, vk.createSwapchain, "vkCreateSwapchainKHR");
    LoadDev(vk, d, vk.destroySwapchain, "vkDestroySwapchainKHR");
    LoadDev(vk, d, vk.getSwapchainImages, "vkGetSwapchainImagesKHR");
    LoadDev(vk, d, vk.acquireNextImage, "vkAcquireNextImageKHR");
    LoadDev(vk, d, vk.queuePresent, "vkQueuePresentKHR");
    LoadDev(vk, d, vk.createImageView, "vkCreateImageView");
    LoadDev(vk, d, vk.destroyImageView, "vkDestroyImageView");
    LoadDev(vk, d, vk.createImage, "vkCreateImage");
    LoadDev(vk, d, vk.destroyImage, "vkDestroyImage");
    LoadDev(vk, d, vk.getImageMemReq, "vkGetImageMemoryRequirements");
    LoadDev(vk, d, vk.createBuffer, "vkCreateBuffer");
    LoadDev(vk, d, vk.destroyBuffer, "vkDestroyBuffer");
    LoadDev(vk, d, vk.getBufferMemReq, "vkGetBufferMemoryRequirements");
    LoadDev(vk, d, vk.allocMem, "vkAllocateMemory");
    LoadDev(vk, d, vk.freeMem, "vkFreeMemory");
    LoadDev(vk, d, vk.bindImageMem, "vkBindImageMemory");
    LoadDev(vk, d, vk.bindBufferMem, "vkBindBufferMemory");
    LoadDev(vk, d, vk.mapMem, "vkMapMemory");
    LoadDev(vk, d, vk.unmapMem, "vkUnmapMemory");
    LoadDev(vk, d, vk.createSampler, "vkCreateSampler");
    LoadDev(vk, d, vk.destroySampler, "vkDestroySampler");
    LoadDev(vk, d, vk.createRenderPass, "vkCreateRenderPass");
    LoadDev(vk, d, vk.destroyRenderPass, "vkDestroyRenderPass");
    LoadDev(vk, d, vk.createFramebuffer, "vkCreateFramebuffer");
    LoadDev(vk, d, vk.destroyFramebuffer, "vkDestroyFramebuffer");
    LoadDev(vk, d, vk.createDescLayout, "vkCreateDescriptorSetLayout");
    LoadDev(vk, d, vk.destroyDescLayout, "vkDestroyDescriptorSetLayout");
    LoadDev(vk, d, vk.createDescPool, "vkCreateDescriptorPool");
    LoadDev(vk, d, vk.destroyDescPool, "vkDestroyDescriptorPool");
    LoadDev(vk, d, vk.allocDescSets, "vkAllocateDescriptorSets");
    LoadDev(vk, d, vk.updateDescSets, "vkUpdateDescriptorSets");
    LoadDev(vk, d, vk.createPipelineLayout, "vkCreatePipelineLayout");
    LoadDev(vk, d, vk.destroyPipelineLayout, "vkDestroyPipelineLayout");
    LoadDev(vk, d, vk.createShaderModule, "vkCreateShaderModule");
    LoadDev(vk, d, vk.destroyShaderModule, "vkDestroyShaderModule");
    LoadDev(vk, d, vk.createGraphicsPipelines, "vkCreateGraphicsPipelines");
    LoadDev(vk, d, vk.destroyPipeline, "vkDestroyPipeline");
    LoadDev(vk, d, vk.createCmdPool, "vkCreateCommandPool");
    LoadDev(vk, d, vk.destroyCmdPool, "vkDestroyCommandPool");
    LoadDev(vk, d, vk.allocCmdBuffers, "vkAllocateCommandBuffers");
    LoadDev(vk, d, vk.resetCmdBuffer, "vkResetCommandBuffer");
    LoadDev(vk, d, vk.beginCmdBuffer, "vkBeginCommandBuffer");
    LoadDev(vk, d, vk.endCmdBuffer, "vkEndCommandBuffer");
    LoadDev(vk, d, vk.cmdBeginRenderPass, "vkCmdBeginRenderPass");
    LoadDev(vk, d, vk.cmdEndRenderPass, "vkCmdEndRenderPass");
    LoadDev(vk, d, vk.cmdBindPipeline, "vkCmdBindPipeline");
    LoadDev(vk, d, vk.cmdBindDescSets, "vkCmdBindDescriptorSets");
    LoadDev(vk, d, vk.cmdPushConstants, "vkCmdPushConstants");
    LoadDev(vk, d, vk.cmdSetViewport, "vkCmdSetViewport");
    LoadDev(vk, d, vk.cmdSetScissor, "vkCmdSetScissor");
    LoadDev(vk, d, vk.cmdDraw, "vkCmdDraw");
    LoadDev(vk, d, vk.cmdPipelineBarrier, "vkCmdPipelineBarrier");
    LoadDev(vk, d, vk.cmdCopyBufferToImage, "vkCmdCopyBufferToImage");
    LoadDev(vk, d, vk.queueSubmit, "vkQueueSubmit");
    LoadDev(vk, d, vk.createSemaphore, "vkCreateSemaphore");
    LoadDev(vk, d, vk.destroySemaphore, "vkDestroySemaphore");
    LoadDev(vk, d, vk.createFence, "vkCreateFence");
    LoadDev(vk, d, vk.destroyFence, "vkDestroyFence");
    LoadDev(vk, d, vk.waitForFences, "vkWaitForFences");
    LoadDev(vk, d, vk.resetFences, "vkResetFences");

    vk.getDeviceQueue(d, chosenQueue, 0, &impl_->graphicsQueue);

    VkSamplerCreateInfo sampInfo{}; sampInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampInfo.magFilter = VK_FILTER_LINEAR;
    sampInfo.minFilter = VK_FILTER_LINEAR;
    sampInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sampInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    vk.createSampler(d, &sampInfo, nullptr, &impl_->sampler);

    VkDescriptorSetLayoutBinding bind{};
    bind.binding = 0;
    bind.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bind.descriptorCount = 1;
    bind.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dslci{}; dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslci.bindingCount = 1;
    dslci.pBindings = &bind;
    vk.createDescLayout(d, &dslci, nullptr, &impl_->descSetLayout);

    VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo dpci{}; dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets = 1;
    dpci.poolSizeCount = 1;
    dpci.pPoolSizes = &poolSize;
    vk.createDescPool(d, &dpci, nullptr, &impl_->descPool);

    VkDescriptorSetAllocateInfo dsai{}; dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool = impl_->descPool;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts = &impl_->descSetLayout;
    vk.allocDescSets(d, &dsai, &impl_->descSet);

    VkPushConstantRange pcr{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants)};
    VkPipelineLayoutCreateInfo plci{}; plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &impl_->descSetLayout;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges = &pcr;
    vk.createPipelineLayout(d, &plci, nullptr, &impl_->pipelineLayout);

    VkCommandPoolCreateInfo cpci{}; cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpci.queueFamilyIndex = chosenQueue;
    vk.createCmdPool(d, &cpci, nullptr, &impl_->commandPool);

    VkCommandBufferAllocateInfo cbai{}; cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = impl_->commandPool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    vk.allocCmdBuffers(d, &cbai, &impl_->commandBuffer);

    VkSemaphoreCreateInfo smci{}; smci.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    vk.createSemaphore(d, &smci, nullptr, &impl_->imgAvailable);
    vk.createSemaphore(d, &smci, nullptr, &impl_->renderFinished);
    VkFenceCreateInfo fci{}; fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    vk.createFence(d, &fci, nullptr, &impl_->inFlight);

    // Seed a 1x1 fallback guest texture so descriptor binding 0 is always valid before the first guest frame.
    auto seedErr = impl_->EnsureGuestTexture(resourceManager_, 1, 1);
    if (!seedErr.Ok()) {
        Logger::Instance().Warn("VulkanRenderer", "Initial 1x1 texture seed skipped: " + seedErr.message);
    }

    impl_->initialized = true;
    impl_->lastError.clear();
    Logger::Instance().Info("VulkanRenderer", "Initialized M0 Vulkan renderer on " + impl_->selectedGpuName + " (API " + impl_->apiVersion + ")");
    return ErrorInfo::Success();
}

ErrorInfo VulkanRenderer::AttachSurface(void* nativeWindowHandle, uint32_t width, uint32_t height) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!impl_->initialized) {
        return ErrorInfo::Make(ErrorCode::NOT_INITIALIZED, "VulkanRenderer not initialized");
    }
#ifdef __ANDROID__
    if (!nativeWindowHandle || !impl_->vk.createAndroidSurface) {
        return ErrorInfo::Make(ErrorCode::INVALID_ARGUMENT, "Null ANativeWindow or missing vkCreateAndroidSurfaceKHR");
    }
    impl_->vk.deviceWaitIdle(impl_->device);
    impl_->DestroySwapchainObjects();
    if (impl_->surface) {
        impl_->vk.destroySurface(impl_->instance, impl_->surface, nullptr);
        impl_->surface = VK_NULL_HANDLE;
    }

    VkAndroidSurfaceCreateInfoKHR asci{}; asci.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
    asci.window = static_cast<ANativeWindow*>(nativeWindowHandle);
    VkResult res = impl_->vk.createAndroidSurface(impl_->instance, &asci, nullptr, &impl_->surface);
    if (res != VK_SUCCESS) {
        impl_->lastError = "vkCreateAndroidSurfaceKHR failed: " + std::to_string(res);
        return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, impl_->lastError);
    }

    VkBool32 supported = VK_FALSE;
    impl_->vk.getSurfaceSupport(impl_->physDevice, impl_->graphicsFamily, impl_->surface, &supported);
    if (!supported) {
        impl_->vk.destroySurface(impl_->instance, impl_->surface, nullptr);
        impl_->surface = VK_NULL_HANDLE;
        impl_->lastError = "Selected queue family does not support surface presentation";
        return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, impl_->lastError);
    }

    impl_->requestedWidth = width;
    impl_->requestedHeight = height;
    auto err = impl_->CreateSwapchainAndPipeline(width, height);
    if (!err.Ok()) {
        impl_->lastError = err.message;
        return err;
    }
    impl_->surfaceAttached = true;
    impl_->lastFrameTime = std::chrono::steady_clock::now();
    return ErrorInfo::Success();
#else
    (void)nativeWindowHandle;
    (void)width;
    (void)height;
    impl_->lastError = "Android surface presentation is only available on Android hosts";
    return ErrorInfo::Make(ErrorCode::NOT_AVAILABLE, impl_->lastError);
#endif
}

ErrorInfo VulkanRenderer::ResizeSurface(uint32_t width, uint32_t height) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!impl_->initialized || !impl_->surfaceAttached) {
        return ErrorInfo::Make(ErrorCode::NOT_INITIALIZED, "Surface not attached");
    }
    if (width == 0 || height == 0) {
        return ErrorInfo::Success();
    }
    impl_->vk.deviceWaitIdle(impl_->device);
    impl_->requestedWidth = width;
    impl_->requestedHeight = height;
    auto err = impl_->CreateSwapchainAndPipeline(width, height);
    if (err.Ok()) {
        ++impl_->swapchainRecreations;
    } else {
        impl_->lastError = err.message;
    }
    return err;
}

void VulkanRenderer::DetachSurface() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!impl_->initialized) return;
    if (impl_->device) impl_->vk.deviceWaitIdle(impl_->device);
    impl_->DestroySwapchainObjects();
    if (impl_->surface && impl_->instance) {
        impl_->vk.destroySurface(impl_->instance, impl_->surface, nullptr);
        impl_->surface = VK_NULL_HANDLE;
    }
    impl_->surfaceAttached = false;
}

ErrorInfo VulkanRenderer::RenderFrame() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!impl_->initialized || !impl_->surfaceAttached || impl_->swapchain == VK_NULL_HANDLE) {
        return ErrorInfo::Make(ErrorCode::NOT_INITIALIZED, "Renderer or swapchain not ready");
    }
    auto& vk = impl_->vk;
    VkDevice d = impl_->device;

    vk.waitForFences(d, 1, &impl_->inFlight, VK_TRUE, UINT64_MAX);
    uint32_t imageIndex = 0;
    VkResult acq = vk.acquireNextImage(d, impl_->swapchain, UINT64_MAX, impl_->imgAvailable, VK_NULL_HANDLE, &imageIndex);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
        ++impl_->swapchainRecreations;
        return impl_->CreateSwapchainAndPipeline(impl_->requestedWidth, impl_->requestedHeight);
    }
    if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
        perfEngine_.RecordDroppedFrame();
        impl_->lastError = "vkAcquireNextImageKHR failed: " + std::to_string(acq);
        return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, impl_->lastError);
    }

    DisplayFrameView meta{};
    bool uploadGuest = displayBuffer_.ReadLatestIfNewer(impl_->lastFrameSeq, impl_->scratchPixels, meta);
    if (uploadGuest) {
        auto texErr = impl_->EnsureGuestTexture(resourceManager_, meta.width, meta.height);
        if (texErr.Ok() && impl_->stagingMem) {
            void* mapped = nullptr;
            if (vk.mapMem(d, impl_->stagingMem, 0, meta.byteSize, 0, &mapped) == VK_SUCCESS) {
                std::memcpy(mapped, meta.pixels, meta.byteSize);
                vk.unmapMem(d, impl_->stagingMem);
                impl_->lastFrameSeq = meta.sequence;
                impl_->lastPixelFormat = meta.format;
            } else {
                uploadGuest = false;
            }
        } else {
            uploadGuest = false;
        }
    }

    vk.resetFences(d, 1, &impl_->inFlight);
    vk.resetCmdBuffer(impl_->commandBuffer, 0);

    VkCommandBufferBeginInfo bi{}; bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vk.beginCmdBuffer(impl_->commandBuffer, &bi);

    if (uploadGuest && impl_->guestImage && impl_->stagingBuffer) {
        VkImageMemoryBarrier toTransfer{}; toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toTransfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.image = impl_->guestImage;
        toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vk.cmdPipelineBarrier(
            impl_->commandBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &toTransfer);

        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {meta.width, meta.height, 1};
        vk.cmdCopyBufferToImage(impl_->commandBuffer, impl_->stagingBuffer, impl_->guestImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

        VkImageMemoryBarrier toRead{}; toRead.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toRead.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toRead.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toRead.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toRead.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toRead.image = impl_->guestImage;
        toRead.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toRead.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        toRead.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vk.cmdPipelineBarrier(
            impl_->commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            0, 0, nullptr, 0, nullptr, 1, &toRead);
    }

    VkClearValue clear{};
    clear.color = {{0.03f, 0.04f, 0.07f, 1.0f}};
    VkRenderPassBeginInfo rpbi{}; rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rpbi.renderPass = impl_->renderPass;
    rpbi.framebuffer = impl_->framebuffers[imageIndex];
    rpbi.renderArea = {{0, 0}, impl_->swapchainExtent};
    rpbi.clearValueCount = 1;
    rpbi.pClearValues = &clear;
    vk.cmdBeginRenderPass(impl_->commandBuffer, &rpbi, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{0.0f, 0.0f, static_cast<float>(impl_->swapchainExtent.width), static_cast<float>(impl_->swapchainExtent.height), 0.0f, 1.0f};
    VkRect2D scissor{{0, 0}, impl_->swapchainExtent};
    vk.cmdSetViewport(impl_->commandBuffer, 0, 1, &viewport);
    vk.cmdSetScissor(impl_->commandBuffer, 0, 1, &scissor);
    vk.cmdBindPipeline(impl_->commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, impl_->pipeline);
    vk.cmdBindDescSets(impl_->commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, impl_->pipelineLayout, 0, 1, &impl_->descSet, 0, nullptr);

    PushConstants pc{};
    const auto now = std::chrono::steady_clock::now();
    pc.timeSec = std::chrono::duration<float>(now - impl_->startTime).count();
    if (impl_->lastFrameSeq > 0 && impl_->guestTexWidth > 0 && impl_->guestTexHeight > 0) {
        pc.mode = 1u;
        pc.swizzleBgra = (impl_->lastPixelFormat == PixelFormat::BGRA8888) ? 1u : 0u;
        float guestAspect = static_cast<float>(impl_->guestTexWidth) / static_cast<float>(impl_->guestTexHeight);
        float surfAspect = static_cast<float>(impl_->swapchainExtent.width) / std::max(1.0f, static_cast<float>(impl_->swapchainExtent.height));
        if (guestAspect > surfAspect) {
            pc.aspectScaleX = 1.0f;
            pc.aspectScaleY = surfAspect / guestAspect;
        } else {
            pc.aspectScaleX = guestAspect / surfAspect;
            pc.aspectScaleY = 1.0f;
        }
    } else {
        pc.mode = 0u;
        pc.aspectScaleX = 1.0f;
        pc.aspectScaleY = 1.0f;
    }

    vk.cmdPushConstants(impl_->commandBuffer, impl_->pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    vk.cmdDraw(impl_->commandBuffer, 3, 1, 0, 0);
    vk.cmdEndRenderPass(impl_->commandBuffer);
    vk.endCmdBuffer(impl_->commandBuffer);

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si{}; si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.waitSemaphoreCount = 1;
    si.pWaitSemaphores = &impl_->imgAvailable;
    si.pWaitDstStageMask = &waitStage;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &impl_->commandBuffer;
    si.signalSemaphoreCount = 1;
    si.pSignalSemaphores = &impl_->renderFinished;

    VkResult sub = vk.queueSubmit(impl_->graphicsQueue, 1, &si, impl_->inFlight);
    if (sub != VK_SUCCESS) {
        perfEngine_.RecordDroppedFrame();
        impl_->lastError = "vkQueueSubmit failed: " + std::to_string(sub);
        return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, impl_->lastError);
    }

    VkPresentInfoKHR pi{}; pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    pi.waitSemaphoreCount = 1;
    pi.pWaitSemaphores = &impl_->renderFinished;
    pi.swapchainCount = 1;
    pi.pSwapchains = &impl_->swapchain;
    pi.pImageIndices = &imageIndex;
    VkResult pres = vk.queuePresent(impl_->graphicsQueue, &pi);
    if (pres == VK_ERROR_OUT_OF_DATE_KHR || pres == VK_SUBOPTIMAL_KHR) {
        ++impl_->swapchainRecreations;
        impl_->CreateSwapchainAndPipeline(impl_->requestedWidth, impl_->requestedHeight);
    } else if (pres != VK_SUCCESS) {
        perfEngine_.RecordDroppedFrame();
        impl_->lastError = "vkQueuePresentKHR failed: " + std::to_string(pres);
        return ErrorInfo::Make(ErrorCode::VULKAN_ERROR, impl_->lastError);
    }

    const double dtMs = std::chrono::duration<double, std::milli>(now - impl_->lastFrameTime).count();
    impl_->lastFrameTime = now;
    if (impl_->framesPresented > 0) {
        perfEngine_.RecordFrame(dtMs);
    }
    ++impl_->framesPresented;
    return ErrorInfo::Success();
}

void VulkanRenderer::Shutdown() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!impl_->vk.lib) return;
    auto& vk = impl_->vk;
    if (impl_->device) {
        vk.deviceWaitIdle(impl_->device);
        impl_->DestroyGuestTexture(resourceManager_);
        impl_->DestroySwapchainObjects();
        if (impl_->inFlight) { vk.destroyFence(impl_->device, impl_->inFlight, nullptr); impl_->inFlight = VK_NULL_HANDLE; }
        if (impl_->renderFinished) { vk.destroySemaphore(impl_->device, impl_->renderFinished, nullptr); impl_->renderFinished = VK_NULL_HANDLE; }
        if (impl_->imgAvailable) { vk.destroySemaphore(impl_->device, impl_->imgAvailable, nullptr); impl_->imgAvailable = VK_NULL_HANDLE; }
        if (impl_->commandPool) { vk.destroyCmdPool(impl_->device, impl_->commandPool, nullptr); impl_->commandPool = VK_NULL_HANDLE; }
        if (impl_->pipelineLayout) { vk.destroyPipelineLayout(impl_->device, impl_->pipelineLayout, nullptr); impl_->pipelineLayout = VK_NULL_HANDLE; }
        if (impl_->descPool) { vk.destroyDescPool(impl_->device, impl_->descPool, nullptr); impl_->descPool = VK_NULL_HANDLE; }
        if (impl_->descSetLayout) { vk.destroyDescLayout(impl_->device, impl_->descSetLayout, nullptr); impl_->descSetLayout = VK_NULL_HANDLE; }
        if (impl_->sampler) { vk.destroySampler(impl_->device, impl_->sampler, nullptr); impl_->sampler = VK_NULL_HANDLE; }
        vk.destroyDevice(impl_->device, nullptr);
        impl_->device = VK_NULL_HANDLE;
    }
    if (impl_->surface && impl_->instance) {
        vk.destroySurface(impl_->instance, impl_->surface, nullptr);
        impl_->surface = VK_NULL_HANDLE;
    }
    if (impl_->instance) {
        vk.destroyInstance(impl_->instance, nullptr);
        impl_->instance = VK_NULL_HANDLE;
    }
    dlclose(vk.lib);
    vk.lib = nullptr;
    impl_->initialized = false;
    impl_->surfaceAttached = false;
}

RendererStatus VulkanRenderer::Status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return RendererStatus{
        impl_->initialized,
        impl_->surfaceAttached,
        impl_->lastFrameSeq > 0,
        impl_->swapchainExtent.width,
        impl_->swapchainExtent.height,
        impl_->selectedGpuName,
        impl_->apiVersion,
        impl_->framesPresented,
        impl_->swapchainRecreations,
        impl_->lastError,
    };
}

std::string VulkanRenderer::StatusToJson(const RendererStatus& status) {
    std::ostringstream oss;
    oss << "{"
        << "\"initialized\":" << (status.initialized ? "true" : "false") << ","
        << "\"surfaceAttached\":" << (status.surfaceAttached ? "true" : "false") << ","
        << "\"hasGuestFrame\":" << (status.hasGuestFrame ? "true" : "false") << ","
        << "\"swapchainWidth\":" << status.swapchainWidth << ","
        << "\"swapchainHeight\":" << status.swapchainHeight << ","
        << "\"selectedGpuName\":" << json::Quote(status.selectedGpuName) << ","
        << "\"apiVersion\":" << json::Quote(status.apiVersion) << ","
        << "\"framesPresented\":" << status.framesPresented << ","
        << "\"swapchainRecreations\":" << status.swapchainRecreations << ","
        << "\"lastError\":" << json::Quote(status.lastError)
        << "}";
    return oss.str();
}

} // namespace windroid
