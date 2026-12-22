// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "maxwell_to_spirv.hpp"
#include "spirv_shaders.hpp"

namespace nx2 {

void Log(const char* fmt, ...);

constexpr uint32_t kFbWidth = 1280;
constexpr uint32_t kFbHeight = 720;

struct VulkanRenderer {
    struct PushConstData {
        float rect[4];
        float color[4];
    };
    static_assert(sizeof(PushConstData) == 32);

    struct CompiledVertex {
        float pos[4];
        float col[4];
        float uv[4];
    };
    static_assert(sizeof(CompiledVertex) == 48);
    static constexpr size_t kMaxCompiledVerts = 2048;
    static constexpr size_t kMaxCompiledIndices = 8192;
    static constexpr size_t kMaxTexStagingBytes = 2048U * 2048U * 4U;

    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice phys_dev = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queue_family = 0;

    VkImage color_image = VK_NULL_HANDLE;
    VkDeviceMemory color_mem = VK_NULL_HANDLE;
    VkImageView color_view = VK_NULL_HANDLE;

    VkBuffer staging_buf = VK_NULL_HANDLE;
    VkDeviceMemory staging_mem = VK_NULL_HANDLE;
    void* mapped_staging = nullptr;

    VkBuffer vb_buf = VK_NULL_HANDLE;
    VkDeviceMemory vb_mem = VK_NULL_HANDLE;
    void* mapped_vb = nullptr;

    VkBuffer ib_buf = VK_NULL_HANDLE;
    VkDeviceMemory ib_mem = VK_NULL_HANDLE;
    void* mapped_ib = nullptr;

    static constexpr size_t kCbBanks = 8U;
    static constexpr size_t kCbBankFloats = 512U;
    static constexpr size_t kCbBankBytes = kCbBankFloats * sizeof(float);
    static constexpr size_t kCbTotalFloats = kCbBanks * kCbBankFloats;
    static constexpr VkDeviceSize kCbArrayBytes = kCbTotalFloats * sizeof(float);
    static constexpr size_t kLdgSlots = nx2::spv::CompiledSpirv::kMaxLdgSlots;
    static constexpr size_t kLdgSlotWords = nx2::spv::CompiledSpirv::kLdgSlotWords;
    static constexpr size_t kLdgSlotBytes = kLdgSlotWords * sizeof(uint32_t);
    static constexpr size_t kLdgFloats = kLdgSlots * kLdgSlotWords;
    static constexpr VkDeviceSize kLdgBytes = kLdgFloats * sizeof(uint32_t);

    VkBuffer ubo_buf = VK_NULL_HANDLE;
    VkDeviceMemory ubo_mem = VK_NULL_HANDLE;
    void* mapped_ubo = nullptr;

    VkBuffer ubo1_buf = VK_NULL_HANDLE;
    VkDeviceMemory ubo1_mem = VK_NULL_HANDLE;
    void* mapped_ubo1 = nullptr;

    VkBuffer ubo_fs0_buf = VK_NULL_HANDLE;
    VkDeviceMemory ubo_fs0_mem = VK_NULL_HANDLE;
    void* mapped_ubo_fs0 = nullptr;

    VkBuffer ubo_fs1_buf = VK_NULL_HANDLE;
    VkDeviceMemory ubo_fs1_mem = VK_NULL_HANDLE;
    void* mapped_ubo_fs1 = nullptr;

    VkBuffer tex_staging_buf = VK_NULL_HANDLE;
    VkDeviceMemory tex_staging_mem = VK_NULL_HANDLE;
    void* mapped_tex_staging = nullptr;

    VkImage tex_image = VK_NULL_HANDLE;
    VkDeviceMemory tex_mem = VK_NULL_HANDLE;
    VkImageView tex_view = VK_NULL_HANDLE;
    VkSampler tex_sampler = VK_NULL_HANDLE;
    uint32_t tex_w = 0;
    uint32_t tex_h = 0;
    uint64_t tex_hash = 0;
    VkFormat tex_fmt = VK_FORMAT_UNDEFINED;
    uint32_t tex_swz_key = 0;
    bool astc_ldr_supported = false;

    VkRenderPass render_pass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkShaderModule vert_mod = VK_NULL_HANDLE;
    VkShaderModule frag_mod = VK_NULL_HANDLE;
    VkPipelineLayout pipe_layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;

    VkDescriptorSetLayout desc_layout = VK_NULL_HANDLE;
    VkDescriptorPool desc_pool = VK_NULL_HANDLE;
    VkDescriptorSet desc_set = VK_NULL_HANDLE;
    VkPipelineLayout compiled_pipe_layout = VK_NULL_HANDLE;
    std::unordered_map<uint64_t, VkPipeline> compiled_pipelines;

    // Persistent driver pipeline cache: the guest recreates the same pipelines
    // every boot, so keeping the driver blob on disk removes driver compile work.
    VkPipelineCache pipe_cache = VK_NULL_HANDLE;
    std::string pipe_cache_path;
    size_t pipe_cache_loaded_bytes = 0;
    uint32_t pipe_cache_saves = 0;

    VkCommandPool cmd_pool = VK_NULL_HANDLE;
    VkCommandBuffer cmd_buf = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;

    std::string gpu_name = "Unavailable";
    std::string api_ver = "0.0.0";
    bool ready = false;
    bool pipeline_ready = false;

    uint64_t vk_clears = 0;
    uint64_t vk_draws = 0;
    uint64_t vk_compiled_draws = 0;
    uint64_t vk_indexed_draws = 0;
    uint64_t vk_tex_uploads = 0;
    std::mutex mtx;

    bool CreateMappedBuffer(VkDeviceSize size, VkBufferUsageFlags usage,
                            VkBuffer& out_buf, VkDeviceMemory& out_mem, void*& out_mapped) {
        VkBufferCreateInfo bci{};
        bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bci.size = size;
        bci.usage = usage;
        bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer(device, &bci, nullptr, &out_buf) != VK_SUCCESS) {
            return false;
        }
        VkMemoryRequirements mr{};
        vkGetBufferMemoryRequirements(device, out_buf, &mr);
        uint32_t mt = FindMemoryType(mr.memoryTypeBits,
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (mt == UINT32_MAX) {
            return false;
        }
        VkMemoryAllocateInfo mai{};
        mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = mt;
        if (vkAllocateMemory(device, &mai, nullptr, &out_mem) != VK_SUCCESS) {
            return false;
        }
        if (vkBindBufferMemory(device, out_buf, out_mem, 0) != VK_SUCCESS) {
            return false;
        }
        return vkMapMemory(device, out_mem, 0, size, 0, &out_mapped) == VK_SUCCESS;
    }

    uint32_t FindMemoryType(uint32_t type_filter, VkMemoryPropertyFlags props) const {
        VkPhysicalDeviceMemoryProperties mp{};
        vkGetPhysicalDeviceMemoryProperties(phys_dev, &mp);
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((type_filter & (1U << i)) != 0U &&
                (mp.memoryTypes[i].propertyFlags & props) == props) {
                return i;
            }
        }
        return UINT32_MAX;
    }

    bool BeginSingleTime() {
        vkResetFences(device, 1, &fence);
        vkResetCommandBuffer(cmd_buf, 0);
        VkCommandBufferBeginInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        return vkBeginCommandBuffer(cmd_buf, &bi) == VK_SUCCESS;
    }

    bool SubmitAndWait() {
        if (vkEndCommandBuffer(cmd_buf) != VK_SUCCESS) {
            return false;
        }
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd_buf;
        if (vkQueueSubmit(queue, 1, &si, fence) != VK_SUCCESS) {
            return false;
        }
        return vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX) == VK_SUCCESS;
    }

    void BarrierImgObj(VkImage img, VkImageLayout old_layout, VkImageLayout new_layout,
                       VkAccessFlags src_access, VkAccessFlags dst_access,
                       VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.oldLayout = old_layout;
        b.newLayout = new_layout;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img;
        b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        b.subresourceRange.baseMipLevel = 0;
        b.subresourceRange.levelCount = 1;
        b.subresourceRange.baseArrayLayer = 0;
        b.subresourceRange.layerCount = 1;
        b.srcAccessMask = src_access;
        b.dstAccessMask = dst_access;
        vkCmdPipelineBarrier(cmd_buf, src_stage, dst_stage, 0, 0, nullptr, 0, nullptr, 1, &b);
    }

    void BarrierImage(VkImageLayout old_layout, VkImageLayout new_layout,
                      VkAccessFlags src_access, VkAccessFlags dst_access,
                      VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage) {
        BarrierImgObj(color_image, old_layout, new_layout, src_access, dst_access, src_stage, dst_stage);
    }

    bool UploadTextureLocked(uint64_t hash, uint32_t w, uint32_t h,
                             VkFormat fmt, const void* data, size_t data_bytes,
                             VkComponentMapping swz = {VK_COMPONENT_SWIZZLE_IDENTITY,
                                                       VK_COMPONENT_SWIZZLE_IDENTITY,
                                                       VK_COMPONENT_SWIZZLE_IDENTITY,
                                                       VK_COMPONENT_SWIZZLE_IDENTITY}) {
        if (!mapped_tex_staging || !data || w == 0 || h == 0 ||
            data_bytes == 0 || data_bytes > kMaxTexStagingBytes) {
            return false;
        }
        const uint32_t swz_key = static_cast<uint32_t>(swz.r) |
                                 (static_cast<uint32_t>(swz.g) << 4) |
                                 (static_cast<uint32_t>(swz.b) << 8) |
                                 (static_cast<uint32_t>(swz.a) << 12);
        if (tex_image != VK_NULL_HANDLE && hash != 0ULL && hash == tex_hash &&
            w == tex_w && h == tex_h && fmt == tex_fmt && swz_key == tex_swz_key) {
            return true;
        }
        if (tex_image == VK_NULL_HANDLE || w != tex_w || h != tex_h ||
            fmt != tex_fmt || swz_key != tex_swz_key) {
            vkDeviceWaitIdle(device);
            if (tex_view != VK_NULL_HANDLE) { vkDestroyImageView(device, tex_view, nullptr); tex_view = VK_NULL_HANDLE; }
            if (tex_image != VK_NULL_HANDLE) { vkDestroyImage(device, tex_image, nullptr); tex_image = VK_NULL_HANDLE; }
            if (tex_mem != VK_NULL_HANDLE) { vkFreeMemory(device, tex_mem, nullptr); tex_mem = VK_NULL_HANDLE; }

            VkImageCreateInfo tici{};
            tici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
            tici.imageType = VK_IMAGE_TYPE_2D;
            tici.format = fmt;
            tici.extent = {w, h, 1};
            tici.mipLevels = 1;
            tici.arrayLayers = 1;
            tici.samples = VK_SAMPLE_COUNT_1_BIT;
            tici.tiling = VK_IMAGE_TILING_OPTIMAL;
            tici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            tici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
            tici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            if (vkCreateImage(device, &tici, nullptr, &tex_image) != VK_SUCCESS) {
                return false;
            }
            VkMemoryRequirements mr{};
            vkGetImageMemoryRequirements(device, tex_image, &mr);
            const uint32_t mt = FindMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (mt == UINT32_MAX) {
                return false;
            }
            VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, mr.size, mt};
            if (vkAllocateMemory(device, &mai, nullptr, &tex_mem) != VK_SUCCESS ||
                vkBindImageMemory(device, tex_image, tex_mem, 0) != VK_SUCCESS) {
                return false;
            }
            VkImageViewCreateInfo ivci{};
            ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            ivci.image = tex_image;
            ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
            ivci.format = fmt;
            ivci.components = swz;
            ivci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            if (vkCreateImageView(device, &ivci, nullptr, &tex_view) != VK_SUCCESS) {
                return false;
            }
            tex_w = w;
            tex_h = h;
            tex_fmt = fmt;
            tex_swz_key = swz_key;
        }

        std::memcpy(mapped_tex_staging, data, data_bytes);
        if (!BeginSingleTime()) {
            return false;
        }
        BarrierImgObj(tex_image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                      0, VK_ACCESS_TRANSFER_WRITE_BIT,
                      VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy bic{};
        bic.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        bic.imageExtent = {w, h, 1};
        vkCmdCopyBufferToImage(cmd_buf, tex_staging_buf, tex_image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bic);
        BarrierImgObj(tex_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                      VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        if (!SubmitAndWait()) {
            return false;
        }

        VkDescriptorImageInfo dii{tex_sampler, tex_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet wds{};
        wds.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        wds.dstSet = desc_set;
        wds.dstBinding = 2;
        wds.descriptorCount = 1;
        wds.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        wds.pImageInfo = &dii;
        vkUpdateDescriptorSets(device, 1, &wds, 0, nullptr);
        tex_hash = hash;
        vk_tex_uploads++;
        return true;
    }

    bool UploadTextureRGBA8(uint64_t hash, uint32_t w, uint32_t h, const uint8_t* rgba) {
        std::lock_guard<std::mutex> lk(mtx);
        if (tex_sampler == VK_NULL_HANDLE || desc_set == VK_NULL_HANDLE) {
            return false;
        }
        return UploadTextureLocked(hash, w, h, VK_FORMAT_R8G8B8A8_UNORM,
                                   rgba, static_cast<size_t>(w) * h * 4ULL);
    }

    bool UploadTextureEx(uint64_t hash, uint32_t w, uint32_t h, VkFormat fmt,
                         const void* data, size_t data_bytes, VkComponentMapping swz) {
        std::lock_guard<std::mutex> lk(mtx);
        if (tex_sampler == VK_NULL_HANDLE || desc_set == VK_NULL_HANDLE) {
            return false;
        }
        return UploadTextureLocked(hash, w, h, fmt, data, data_bytes, swz);
    }

    void SetPipelineCachePath(const std::string& path) { pipe_cache_path = path; }

    // Writes the driver pipeline cache blob to pipe_cache_path (atomic rename).
    bool SavePipelineCache() {
        if (device == VK_NULL_HANDLE || pipe_cache == VK_NULL_HANDLE || pipe_cache_path.empty()) {
            return false;
        }
        size_t bytes = 0;
        if (vkGetPipelineCacheData(device, pipe_cache, &bytes, nullptr) != VK_SUCCESS || bytes == 0) {
            return false;
        }
        std::vector<uint8_t> blob(bytes);
        if (vkGetPipelineCacheData(device, pipe_cache, &bytes, blob.data()) != VK_SUCCESS) {
            return false;
        }
        const std::string tmp = pipe_cache_path + ".tmp";
        FILE* out = std::fopen(tmp.c_str(), "wb");
        if (out == nullptr) {
            Log("[vulkan] pipeline cache open failed: %s\n", tmp.c_str());
            return false;
        }
        const size_t written = std::fwrite(blob.data(), 1, bytes, out);
        std::fclose(out);
        if (written != bytes) {
            std::remove(tmp.c_str());
            return false;
        }
        std::rename(tmp.c_str(), pipe_cache_path.c_str());
        pipe_cache_saves++;
        Log("[vulkan] pipeline cache saved bytes=%zu (#%u)\n", bytes, pipe_cache_saves);
        return true;
    }

    bool Init() {
        VkApplicationInfo app_info{};
        app_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        app_info.pApplicationName = "nx2_gpu_host";
        app_info.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        app_info.pEngineName = "EglantineBridge";
        app_info.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        app_info.apiVersion = VK_API_VERSION_1_2;

        VkInstanceCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ci.pApplicationInfo = &app_info;

        VkResult res = vkCreateInstance(&ci, nullptr, &instance);
        if (res != VK_SUCCESS) {
            Log("[vulkan] vkCreateInstance failed rc=%d\n", static_cast<int>(res));
            return false;
        }

        uint32_t dev_count = 0;
        vkEnumeratePhysicalDevices(instance, &dev_count, nullptr);
        if (dev_count == 0) {
            Log("[vulkan] no physical devices found\n");
            return false;
        }
        std::vector<VkPhysicalDevice> devs(dev_count);
        vkEnumeratePhysicalDevices(instance, &dev_count, devs.data());

        int best_score = -1;
        for (VkPhysicalDevice pd : devs) {
            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(pd, &props);

            uint32_t qf_count = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(pd, &qf_count, nullptr);
            std::vector<VkQueueFamilyProperties> qfs(qf_count);
            vkGetPhysicalDeviceQueueFamilyProperties(pd, &qf_count, qfs.data());

            for (uint32_t i = 0; i < qf_count; ++i) {
                if ((qfs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) {
                    continue;
                }
                int score = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)   ? 100
                          : (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) ? 80
                                                                                         : 10;
                if (score > best_score) {
                    best_score = score;
                    phys_dev = pd;
                    queue_family = i;
                }
            }
        }
        if (phys_dev == VK_NULL_HANDLE) {
            Log("[vulkan] no graphics-capable physical device found\n");
            return false;
        }

        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(phys_dev, &props);
        gpu_name = props.deviceName;
        char vbuf[64];
        std::snprintf(vbuf, sizeof(vbuf), "%u.%u.%u",
                      VK_VERSION_MAJOR(props.apiVersion),
                      VK_VERSION_MINOR(props.apiVersion),
                      VK_VERSION_PATCH(props.apiVersion));
        api_ver = vbuf;

        VkPhysicalDeviceFeatures avail_feats{};
        vkGetPhysicalDeviceFeatures(phys_dev, &avail_feats);
        VkPhysicalDeviceFeatures enabled_feats{};
        if (avail_feats.textureCompressionASTC_LDR) {
            enabled_feats.textureCompressionASTC_LDR = VK_TRUE;
            astc_ldr_supported = true;
        }

        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci{};
        qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        qci.queueFamilyIndex = queue_family;
        qci.queueCount = 1;
        qci.pQueuePriorities = &prio;

        VkDeviceCreateInfo dci{};
        dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dci.queueCreateInfoCount = 1;
        dci.pQueueCreateInfos = &qci;
        dci.pEnabledFeatures = &enabled_feats;

        res = vkCreateDevice(phys_dev, &dci, nullptr, &device);
        if (res != VK_SUCCESS) {
            Log("[vulkan] vkCreateDevice failed rc=%d\n", static_cast<int>(res));
            return false;
        }
        vkGetDeviceQueue(device, queue_family, 0, &queue);
        ready = true;

        if (!pipe_cache_path.empty()) {
            std::vector<uint8_t> blob;
            FILE* in = std::fopen(pipe_cache_path.c_str(), "rb");
            if (in != nullptr) {
                std::fseek(in, 0, SEEK_END);
                const long sz = std::ftell(in);
                std::fseek(in, 0, SEEK_SET);
                if (sz > 0) {
                    blob.resize(static_cast<size_t>(sz));
                    if (std::fread(blob.data(), 1, blob.size(), in) != blob.size()) {
                        blob.clear();
                    }
                }
                std::fclose(in);
            }
            VkPipelineCacheCreateInfo pcci{};
            pcci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
            pcci.initialDataSize = blob.size();
            pcci.pInitialData = blob.empty() ? nullptr : blob.data();
            if (vkCreatePipelineCache(device, &pcci, nullptr, &pipe_cache) == VK_SUCCESS) {
                pipe_cache_loaded_bytes = blob.size();
                Log("[vulkan] pipeline cache path=%s loaded_bytes=%zu\n",
                    pipe_cache_path.c_str(), pipe_cache_loaded_bytes);
            } else {
                Log("[vulkan] vkCreatePipelineCache failed; pipeline cache disabled\n");
            }
        }

        Log("[vulkan] initialized device='%s' vendor=0x%04x dev=0x%04x api=%s qf=%u astc_ldr=%u\n",
            gpu_name.c_str(), props.vendorID, props.deviceID, api_ver.c_str(), queue_family,
            astc_ldr_supported ? 1U : 0U);

        if (!InitOffscreenPipeline()) {
            Log("[vulkan] offscreen pipeline setup failed; falling back to CPU HUD\n");
            return true;
        }
        pipeline_ready = true;
        Log("[vulkan] offscreen render target %ux%u BGRA8 + SPIR-V pipeline READY\n",
            kFbWidth, kFbHeight);
        return true;
    }

    bool InitOffscreenPipeline() {
        VkImageCreateInfo ici{};
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D;
        ici.format = VK_FORMAT_B8G8R8A8_UNORM;
        ici.extent = {kFbWidth, kFbHeight, 1};
        ici.mipLevels = 1;
        ici.arrayLayers = 1;
        ici.samples = VK_SAMPLE_COUNT_1_BIT;
        ici.tiling = VK_IMAGE_TILING_OPTIMAL;
        ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                    VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(device, &ici, nullptr, &color_image) != VK_SUCCESS) {
            return false;
        }

        VkMemoryRequirements mr{};
        vkGetImageMemoryRequirements(device, color_image, &mr);
        uint32_t img_mt = FindMemoryType(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (img_mt == UINT32_MAX) {
            return false;
        }
        VkMemoryAllocateInfo mai{};
        mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        mai.allocationSize = mr.size;
        mai.memoryTypeIndex = img_mt;
        if (vkAllocateMemory(device, &mai, nullptr, &color_mem) != VK_SUCCESS) {
            return false;
        }
        if (vkBindImageMemory(device, color_image, color_mem, 0) != VK_SUCCESS) {
            return false;
        }

        VkImageViewCreateInfo ivci{};
        ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        ivci.image = color_image;
        ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        ivci.format = VK_FORMAT_B8G8R8A8_UNORM;
        ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ivci.subresourceRange.levelCount = 1;
        ivci.subresourceRange.layerCount = 1;
        if (vkCreateImageView(device, &ivci, nullptr, &color_view) != VK_SUCCESS) {
            return false;
        }

        if (!CreateMappedBuffer(static_cast<VkDeviceSize>(kFbWidth) * kFbHeight * 4ULL,
                                VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                staging_buf, staging_mem, mapped_staging)) {
            return false;
        }
        if (!CreateMappedBuffer(static_cast<VkDeviceSize>(kMaxCompiledVerts) * sizeof(CompiledVertex),
                                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                vb_buf, vb_mem, mapped_vb)) {
            return false;
        }
        if (!CreateMappedBuffer(static_cast<VkDeviceSize>(kMaxCompiledIndices) * sizeof(uint32_t),
                                VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                                ib_buf, ib_mem, mapped_ib)) {
            return false;
        }
        if (!CreateMappedBuffer(kCbArrayBytes,
                                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                ubo_buf, ubo_mem, mapped_ubo)) {
            return false;
        }
        if (!CreateMappedBuffer(kLdgBytes,
                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                ubo1_buf, ubo1_mem, mapped_ubo1)) {
            return false;
        }
        if (!CreateMappedBuffer(kCbArrayBytes,
                                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                ubo_fs0_buf, ubo_fs0_mem, mapped_ubo_fs0)) {
            return false;
        }
        if (!CreateMappedBuffer(kLdgBytes,
                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                ubo_fs1_buf, ubo_fs1_mem, mapped_ubo_fs1)) {
            return false;
        }
        if (!CreateMappedBuffer(kMaxTexStagingBytes,
                                VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                tex_staging_buf, tex_staging_mem, mapped_tex_staging)) {
            return false;
        }

        VkCommandPoolCreateInfo cpci{};
        cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cpci.queueFamilyIndex = queue_family;
        if (vkCreateCommandPool(device, &cpci, nullptr, &cmd_pool) != VK_SUCCESS) {
            return false;
        }
        VkCommandBufferAllocateInfo cbai{};
        cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cbai.commandPool = cmd_pool;
        cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cbai.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device, &cbai, &cmd_buf) != VK_SUCCESS) {
            return false;
        }
        VkFenceCreateInfo fci{};
        fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        if (vkCreateFence(device, &fci, nullptr, &fence) != VK_SUCCESS) {
            return false;
        }

        VkAttachmentDescription att{};
        att.format = VK_FORMAT_B8G8R8A8_UNORM;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        att.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkAttachmentReference ref{};
        ref.attachment = 0;
        ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &ref;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        if (vkCreateRenderPass(device, &rpci, nullptr, &render_pass) != VK_SUCCESS) {
            return false;
        }

        VkFramebufferCreateInfo fbci{};
        fbci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbci.renderPass = render_pass;
        fbci.attachmentCount = 1;
        fbci.pAttachments = &color_view;
        fbci.width = kFbWidth;
        fbci.height = kFbHeight;
        fbci.layers = 1;
        if (vkCreateFramebuffer(device, &fbci, nullptr, &framebuffer) != VK_SUCCESS) {
            return false;
        }

        const auto vspv = nx2::spv::BuildVertexSpirv();
        const auto fspv = nx2::spv::BuildFragmentSpirv();

        VkShaderModuleCreateInfo vsmci{};
        vsmci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        vsmci.codeSize = vspv.size() * sizeof(uint32_t);
        vsmci.pCode = vspv.data();
        if (vkCreateShaderModule(device, &vsmci, nullptr, &vert_mod) != VK_SUCCESS) {
            Log("[vulkan] vert vkCreateShaderModule failed\n");
            return false;
        }

        VkShaderModuleCreateInfo fsmci{};
        fsmci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        fsmci.codeSize = fspv.size() * sizeof(uint32_t);
        fsmci.pCode = fspv.data();
        if (vkCreateShaderModule(device, &fsmci, nullptr, &frag_mod) != VK_SUCCESS) {
            Log("[vulkan] frag vkCreateShaderModule failed\n");
            return false;
        }

        VkPushConstantRange pcr{};
        pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pcr.offset = 0;
        pcr.size = sizeof(PushConstData);

        VkPipelineLayoutCreateInfo plci{};
        plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plci.pushConstantRangeCount = 1;
        plci.pPushConstantRanges = &pcr;
        if (vkCreatePipelineLayout(device, &plci, nullptr, &pipe_layout) != VK_SUCCESS) {
            return false;
        }

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vert_mod;
        stages[0].pName = "main";
        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = frag_mod;
        stages[1].pName = "main";

        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo vp{};
        vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vp.viewportCount = 1;
        vp.scissorCount = 1;

        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineColorBlendAttachmentState cba{};
        cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                             VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &cba;

        const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dyn{};
        dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dyn.dynamicStateCount = 2;
        dyn.pDynamicStates = dyn_states;

        VkGraphicsPipelineCreateInfo gpci{};
        gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gpci.stageCount = 2;
        gpci.pStages = stages;
        gpci.pVertexInputState = &vi;
        gpci.pInputAssemblyState = &ia;
        gpci.pViewportState = &vp;
        gpci.pRasterizationState = &rs;
        gpci.pMultisampleState = &ms;
        gpci.pColorBlendState = &cb;
        gpci.pDynamicState = &dyn;
        gpci.layout = pipe_layout;
        gpci.renderPass = render_pass;
        gpci.subpass = 0;

        if (vkCreateGraphicsPipelines(device, pipe_cache, 1, &gpci, nullptr, &pipeline) != VK_SUCCESS) {
            Log("[vulkan] vkCreateGraphicsPipelines failed\n");
            return false;
        }

        // Dynamic compiled pipeline resources (cb0 @0 UBO, cb1 @1 SSBO, tex0 @2, fs_cb0 @3 UBO, fs_cb1 @4 SSBO + 48B VB)
        VkSamplerCreateInfo sci{};
        sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sci.magFilter = VK_FILTER_LINEAR;
        sci.minFilter = VK_FILTER_LINEAR;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.maxLod = 1.0f;
        if (vkCreateSampler(device, &sci, nullptr, &tex_sampler) != VK_SUCCESS) {
            return false;
        }

        const VkDescriptorSetLayoutBinding bindings[5] = {
            {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
            {4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        };

        VkDescriptorSetLayoutCreateInfo dslci{};
        dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        dslci.bindingCount = 5;
        dslci.pBindings = bindings;
        if (vkCreateDescriptorSetLayout(device, &dslci, nullptr, &desc_layout) != VK_SUCCESS) {
            return false;
        }

        const VkDescriptorPoolSize dps[3] = {
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2},
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1},
        };
        VkDescriptorPoolCreateInfo dpci{};
        dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        dpci.maxSets = 1;
        dpci.poolSizeCount = 3;
        dpci.pPoolSizes = dps;
        if (vkCreateDescriptorPool(device, &dpci, nullptr, &desc_pool) != VK_SUCCESS) {
            return false;
        }

        VkDescriptorSetAllocateInfo dsai{};
        dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsai.descriptorPool = desc_pool;
        dsai.descriptorSetCount = 1;
        dsai.pSetLayouts = &desc_layout;
        if (vkAllocateDescriptorSets(device, &dsai, &desc_set) != VK_SUCCESS) {
            return false;
        }

        const VkDescriptorBufferInfo dbi0{ubo_buf, 0, kCbArrayBytes};
        const VkDescriptorBufferInfo dbi1{ubo1_buf, 0, kLdgBytes};
        const VkDescriptorBufferInfo dbi3{ubo_fs0_buf, 0, kCbArrayBytes};
        const VkDescriptorBufferInfo dbi4{ubo_fs1_buf, 0, kLdgBytes};
        VkWriteDescriptorSet wds[4]{};
        const uint32_t dst_bindings[4] = {0U, 1U, 3U, 4U};
        const VkDescriptorBufferInfo* dbis[4] = {&dbi0, &dbi1, &dbi3, &dbi4};
        for (uint32_t i = 0; i < 4U; i++) {
            wds[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            wds[i].dstSet = desc_set;
            wds[i].dstBinding = dst_bindings[i];
            wds[i].descriptorCount = 1;
            wds[i].descriptorType = (dst_bindings[i] == 1U || dst_bindings[i] == 4U)
                ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            wds[i].pBufferInfo = dbis[i];
        }
        vkUpdateDescriptorSets(device, 4, wds, 0, nullptr);

        VkPipelineLayoutCreateInfo cplci{};
        cplci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        cplci.setLayoutCount = 1;
        cplci.pSetLayouts = &desc_layout;
        if (vkCreatePipelineLayout(device, &cplci, nullptr, &compiled_pipe_layout) != VK_SUCCESS) {
            return false;
        }

        const uint8_t white_px[4] = {255, 255, 255, 255};
        if (!UploadTextureLocked(1ULL, 1U, 1U, VK_FORMAT_R8G8B8A8_UNORM, white_px, 4U)) {
            return false;
        }
        vk_tex_uploads = 0;

        // Initial image transition UNDEFINED -> TRANSFER_DST -> clear dark navy -> COLOR_ATTACHMENT_OPTIMAL
        if (!BeginSingleTime()) {
            return false;
        }
        BarrierImage(VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                     0, VK_ACCESS_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkClearColorValue init_col{{0.0627f, 0.0863f, 0.1333f, 1.0f}};
        VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd_buf, color_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             &init_col, 1, &rng);
        BarrierImage(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        return SubmitAndWait();
    }

    bool ClearColor(float r, float g, float b, float a) {
        std::lock_guard<std::mutex> lk(mtx);
        if (!pipeline_ready || !BeginSingleTime()) {
            return false;
        }
        VkRenderPassBeginInfo rpbi{};
        rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpbi.renderPass = render_pass;
        rpbi.framebuffer = framebuffer;
        rpbi.renderArea = {{0, 0}, {kFbWidth, kFbHeight}};
        vkCmdBeginRenderPass(cmd_buf, &rpbi, VK_SUBPASS_CONTENTS_INLINE);

        VkClearAttachment ca{};
        ca.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        ca.colorAttachment = 0;
        ca.clearValue.color.float32[0] = r;
        ca.clearValue.color.float32[1] = g;
        ca.clearValue.color.float32[2] = b;
        ca.clearValue.color.float32[3] = a;

        VkClearRect cr{};
        cr.rect = {{0, 0}, {kFbWidth, kFbHeight}};
        cr.baseArrayLayer = 0;
        cr.layerCount = 1;
        vkCmdClearAttachments(cmd_buf, 1, &ca, 1, &cr);

        vkCmdEndRenderPass(cmd_buf);
        if (!SubmitAndWait()) {
            return false;
        }
        vk_clears++;
        return true;
    }

    bool DrawTriangle(float x0, float y0, float x1, float y1,
                      float r, float g, float b, float a,
                      uint32_t vp_x, uint32_t vp_y, uint32_t vp_w, uint32_t vp_h) {
        std::lock_guard<std::mutex> lk(mtx);
        if (!pipeline_ready || !BeginSingleTime()) {
            return false;
        }
        uint32_t sx = std::min(vp_x, kFbWidth - 1U);
        uint32_t sy = std::min(vp_y, kFbHeight - 1U);
        uint32_t sw = std::clamp(vp_w ? vp_w : kFbWidth, 1U, kFbWidth - sx);
        uint32_t sh = std::clamp(vp_h ? vp_h : kFbHeight, 1U, kFbHeight - sy);

        VkRenderPassBeginInfo rpbi{};
        rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpbi.renderPass = render_pass;
        rpbi.framebuffer = framebuffer;
        rpbi.renderArea = {{0, 0}, {kFbWidth, kFbHeight}};
        vkCmdBeginRenderPass(cmd_buf, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd_buf, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

        VkViewport vpd{static_cast<float>(sx), static_cast<float>(sy),
                       static_cast<float>(sw), static_cast<float>(sh), 0.0f, 1.0f};
        vkCmdSetViewport(cmd_buf, 0, 1, &vpd);
        VkRect2D sci{{static_cast<int32_t>(sx), static_cast<int32_t>(sy)}, {sw, sh}};
        vkCmdSetScissor(cmd_buf, 0, 1, &sci);

        PushConstData pc{{x0, y0, x1, y1}, {r, g, b, a}};
        vkCmdPushConstants(cmd_buf, pipe_layout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(pc), &pc);
        vkCmdDraw(cmd_buf, 3, 1, 0, 0);

        vkCmdEndRenderPass(cmd_buf);
        if (!SubmitAndWait()) {
            return false;
        }
        vk_draws++;
        return true;
    }

    bool DrawCompiled(uint64_t key,
                      const std::vector<uint32_t>& vs_spv,
                      const std::vector<uint32_t>& fs_spv,
                      const CompiledVertex* verts,
                      uint32_t vert_count,
                      const float* cb0,
                      const float* cb1,
                      const uint32_t* indices,
                      uint32_t index_count,
                      bool blend_enable,
                      uint32_t vp_x, uint32_t vp_y, uint32_t vp_w, uint32_t vp_h,
                      uint32_t sci_x, uint32_t sci_y, uint32_t sci_w, uint32_t sci_h,
                      const float* fs_cb0 = nullptr,
                      const float* fs_cb1 = nullptr,
                      bool flip_y = false,
                      size_t vs_ldg_bytes = kLdgBytes,
                      size_t fs_ldg_bytes = kLdgBytes,
                      uint32_t first_instance = 0U) {
        std::lock_guard<std::mutex> lk(mtx);
        if (!pipeline_ready || vs_spv.empty() || fs_spv.empty() || !verts || vert_count == 0) {
            return false;
        }

        const uint64_t cache_key = key ^ (blend_enable ? 0x55AA55AAULL : 0ULL);
        VkPipeline pso = VK_NULL_HANDLE;
        auto it = compiled_pipelines.find(cache_key);
        if (it != compiled_pipelines.end()) {
            pso = it->second;
        } else {
            VkShaderModule vs_mod = VK_NULL_HANDLE;
            VkShaderModule fs_mod = VK_NULL_HANDLE;
            VkShaderModuleCreateInfo vmci{};
            vmci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
            vmci.codeSize = vs_spv.size() * sizeof(uint32_t);
            vmci.pCode = vs_spv.data();
            if (vkCreateShaderModule(device, &vmci, nullptr, &vs_mod) != VK_SUCCESS) {
                Log("[vulkan] compiled vs vkCreateShaderModule failed\n");
                return false;
            }
            VkShaderModuleCreateInfo fmci{};
            fmci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
            fmci.codeSize = fs_spv.size() * sizeof(uint32_t);
            fmci.pCode = fs_spv.data();
            if (vkCreateShaderModule(device, &fmci, nullptr, &fs_mod) != VK_SUCCESS) {
                vkDestroyShaderModule(device, vs_mod, nullptr);
                Log("[vulkan] compiled fs vkCreateShaderModule failed\n");
                return false;
            }

            VkPipelineShaderStageCreateInfo stages[2]{};
            stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
            stages[0].module = vs_mod;
            stages[0].pName = "main";
            stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
            stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
            stages[1].module = fs_mod;
            stages[1].pName = "main";

            VkVertexInputBindingDescription vbd{0, sizeof(CompiledVertex), VK_VERTEX_INPUT_RATE_VERTEX};
            VkVertexInputAttributeDescription vad[3]{
                {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16},
                {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32},
            };
            VkPipelineVertexInputStateCreateInfo vi{};
            vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
            vi.vertexBindingDescriptionCount = 1;
            vi.pVertexBindingDescriptions = &vbd;
            vi.vertexAttributeDescriptionCount = 3;
            vi.pVertexAttributeDescriptions = vad;

            VkPipelineInputAssemblyStateCreateInfo ia{};
            ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
            ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

            VkPipelineViewportStateCreateInfo vp{};
            vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
            vp.viewportCount = 1;
            vp.scissorCount = 1;

            VkPipelineRasterizationStateCreateInfo rs{};
            rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
            rs.polygonMode = VK_POLYGON_MODE_FILL;
            rs.cullMode = VK_CULL_MODE_NONE;
            rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
            rs.lineWidth = 1.0f;

            VkPipelineMultisampleStateCreateInfo ms{};
            ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
            ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

            VkPipelineColorBlendAttachmentState cba{};
            cba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                 VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
            if (blend_enable) {
                cba.blendEnable = VK_TRUE;
                cba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                cba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                cba.colorBlendOp = VK_BLEND_OP_ADD;
                cba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                cba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                cba.alphaBlendOp = VK_BLEND_OP_ADD;
            }
            VkPipelineColorBlendStateCreateInfo cb{};
            cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
            cb.attachmentCount = 1;
            cb.pAttachments = &cba;

            const VkDynamicState dyn_states[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo dyn{};
            dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
            dyn.dynamicStateCount = 2;
            dyn.pDynamicStates = dyn_states;

            VkGraphicsPipelineCreateInfo gpci{};
            gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
            gpci.stageCount = 2;
            gpci.pStages = stages;
            gpci.pVertexInputState = &vi;
            gpci.pInputAssemblyState = &ia;
            gpci.pViewportState = &vp;
            gpci.pRasterizationState = &rs;
            gpci.pMultisampleState = &ms;
            gpci.pColorBlendState = &cb;
            gpci.pDynamicState = &dyn;
            gpci.layout = compiled_pipe_layout;
            gpci.renderPass = render_pass;
            gpci.subpass = 0;

            VkResult rc = vkCreateGraphicsPipelines(device, pipe_cache, 1, &gpci, nullptr, &pso);
            vkDestroyShaderModule(device, fs_mod, nullptr);
            vkDestroyShaderModule(device, vs_mod, nullptr);
            if (rc != VK_SUCCESS) {
                Log("[vulkan] compiled vkCreateGraphicsPipelines failed rc=%d\n", static_cast<int>(rc));
                return false;
            }
            compiled_pipelines[cache_key] = pso;
            Log("[vulkan] created compiled VkPipeline key=0x%llx blend=%u (vs=%zuB fs=%zuB)\n",
                static_cast<unsigned long long>(cache_key), blend_enable ? 1U : 0U,
                vs_spv.size() * 4U, fs_spv.size() * 4U);
        }

        const uint32_t vcnt = std::min<uint32_t>(vert_count, static_cast<uint32_t>(kMaxCompiledVerts));
        std::memcpy(mapped_vb, verts, static_cast<size_t>(vcnt) * sizeof(CompiledVertex));
        auto copy_ubo = [](void* dst, const float* src, VkDeviceSize bytes) {
            if (src) std::memcpy(dst, src, bytes);
            else std::memset(dst, 0, bytes);
        };
        copy_ubo(mapped_ubo, cb0, kCbArrayBytes);
        if (vs_ldg_bytes > 0U) {
            copy_ubo(mapped_ubo1, cb1, std::min<VkDeviceSize>(vs_ldg_bytes, kLdgBytes));
        }
        copy_ubo(mapped_ubo_fs0, fs_cb0 ? fs_cb0 : cb0, kCbArrayBytes);
        if (fs_ldg_bytes > 0U) {
            copy_ubo(mapped_ubo_fs1, fs_cb1 ? fs_cb1 : cb1, std::min<VkDeviceSize>(fs_ldg_bytes, kLdgBytes));
        }

        uint32_t icnt = 0;
        if (indices && index_count > 0U && mapped_ib) {
            icnt = std::min<uint32_t>(index_count, static_cast<uint32_t>(kMaxCompiledIndices));
            std::memcpy(mapped_ib, indices, static_cast<size_t>(icnt) * sizeof(uint32_t));
        }

        if (!BeginSingleTime()) {
            return false;
        }
        uint32_t vx = std::min(vp_x, kFbWidth - 1U);
        uint32_t vy = std::min(vp_y, kFbHeight - 1U);
        uint32_t vw = std::clamp(vp_w ? vp_w : kFbWidth, 1U, kFbWidth - vx);
        uint32_t vh = std::clamp(vp_h ? vp_h : kFbHeight, 1U, kFbHeight - vy);

        uint32_t sx = std::min(sci_x, kFbWidth - 1U);
        uint32_t sy = std::min(sci_y, kFbHeight - 1U);
        uint32_t sw = std::clamp(sci_w ? sci_w : vw, 1U, kFbWidth - sx);
        uint32_t sh = std::clamp(sci_h ? sci_h : vh, 1U, kFbHeight - sy);

        VkRenderPassBeginInfo rpbi{};
        rpbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpbi.renderPass = render_pass;
        rpbi.framebuffer = framebuffer;
        rpbi.renderArea = {{0, 0}, {kFbWidth, kFbHeight}};
        vkCmdBeginRenderPass(cmd_buf, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd_buf, VK_PIPELINE_BIND_POINT_GRAPHICS, pso);
        vkCmdBindDescriptorSets(cmd_buf, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                compiled_pipe_layout, 0, 1, &desc_set, 0, nullptr);
        VkDeviceSize voff = 0;
        vkCmdBindVertexBuffers(cmd_buf, 0, 1, &vb_buf, &voff);

        VkViewport vpd = flip_y
            ? VkViewport{static_cast<float>(vx), static_cast<float>(vy + vh),
                         static_cast<float>(vw), -static_cast<float>(vh), 0.0f, 1.0f}
            : VkViewport{static_cast<float>(vx), static_cast<float>(vy),
                         static_cast<float>(vw), static_cast<float>(vh), 0.0f, 1.0f};
        vkCmdSetViewport(cmd_buf, 0, 1, &vpd);
        VkRect2D sci{{static_cast<int32_t>(sx), static_cast<int32_t>(sy)}, {sw, sh}};
        vkCmdSetScissor(cmd_buf, 0, 1, &sci);

        if (icnt > 0U) {
            vkCmdBindIndexBuffer(cmd_buf, ib_buf, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd_buf, icnt, 1, 0, 0, first_instance);
            vk_indexed_draws++;
        } else {
            vkCmdDraw(cmd_buf, vcnt, 1, 0, first_instance);
        }
        vkCmdEndRenderPass(cmd_buf);
        if (!SubmitAndWait()) {
            return false;
        }
        vk_draws++;
        vk_compiled_draws++;
        return true;
    }

    bool Readback(std::vector<uint32_t>& out_argb) {
        std::lock_guard<std::mutex> lk(mtx);
        if (!pipeline_ready || !mapped_staging || !BeginSingleTime()) {
            return false;
        }
        BarrierImage(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                     VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        VkBufferImageCopy region{};
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.layerCount = 1;
        region.imageExtent = {kFbWidth, kFbHeight, 1};
        vkCmdCopyImageToBuffer(cmd_buf, color_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               staging_buf, 1, &region);
        BarrierImage(VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                     VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
        if (!SubmitAndWait()) {
            return false;
        }
        out_argb.resize(static_cast<size_t>(kFbWidth) * kFbHeight);
        std::memcpy(out_argb.data(), mapped_staging, out_argb.size() * sizeof(uint32_t));
        return true;
    }

    ~VulkanRenderer() {
        SavePipelineCache();
        if (device != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(device);
            for (auto& [k, p] : compiled_pipelines) {
                if (p != VK_NULL_HANDLE) vkDestroyPipeline(device, p, nullptr);
            }
            compiled_pipelines.clear();
            if (compiled_pipe_layout != VK_NULL_HANDLE) vkDestroyPipelineLayout(device, compiled_pipe_layout, nullptr);
            if (desc_pool != VK_NULL_HANDLE) vkDestroyDescriptorPool(device, desc_pool, nullptr);
            if (desc_layout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(device, desc_layout, nullptr);
            if (tex_sampler != VK_NULL_HANDLE) vkDestroySampler(device, tex_sampler, nullptr);
            if (tex_view != VK_NULL_HANDLE) vkDestroyImageView(device, tex_view, nullptr);
            if (tex_image != VK_NULL_HANDLE) vkDestroyImage(device, tex_image, nullptr);
            if (tex_mem != VK_NULL_HANDLE) vkFreeMemory(device, tex_mem, nullptr);
            auto destroy_buf = [&](VkBuffer& buf, VkDeviceMemory& mem, void*& mapped) {
                if (mapped != nullptr && mem != VK_NULL_HANDLE) {
                    vkUnmapMemory(device, mem);
                    mapped = nullptr;
                }
                if (buf != VK_NULL_HANDLE) { vkDestroyBuffer(device, buf, nullptr); buf = VK_NULL_HANDLE; }
                if (mem != VK_NULL_HANDLE) { vkFreeMemory(device, mem, nullptr); mem = VK_NULL_HANDLE; }
            };
            destroy_buf(tex_staging_buf, tex_staging_mem, mapped_tex_staging);
            destroy_buf(ubo_fs1_buf, ubo_fs1_mem, mapped_ubo_fs1);
            destroy_buf(ubo_fs0_buf, ubo_fs0_mem, mapped_ubo_fs0);
            destroy_buf(ubo1_buf, ubo1_mem, mapped_ubo1);
            destroy_buf(ubo_buf, ubo_mem, mapped_ubo);
            destroy_buf(ib_buf, ib_mem, mapped_ib);
            destroy_buf(vb_buf, vb_mem, mapped_vb);
            if (fence != VK_NULL_HANDLE) vkDestroyFence(device, fence, nullptr);
            if (cmd_pool != VK_NULL_HANDLE) vkDestroyCommandPool(device, cmd_pool, nullptr);
            if (pipeline != VK_NULL_HANDLE) vkDestroyPipeline(device, pipeline, nullptr);
            if (pipe_layout != VK_NULL_HANDLE) vkDestroyPipelineLayout(device, pipe_layout, nullptr);
            if (frag_mod != VK_NULL_HANDLE) vkDestroyShaderModule(device, frag_mod, nullptr);
            if (vert_mod != VK_NULL_HANDLE) vkDestroyShaderModule(device, vert_mod, nullptr);
            if (framebuffer != VK_NULL_HANDLE) vkDestroyFramebuffer(device, framebuffer, nullptr);
            if (render_pass != VK_NULL_HANDLE) vkDestroyRenderPass(device, render_pass, nullptr);
            if (mapped_staging != nullptr && staging_mem != VK_NULL_HANDLE) {
                vkUnmapMemory(device, staging_mem);
                mapped_staging = nullptr;
            }
            if (staging_buf != VK_NULL_HANDLE) vkDestroyBuffer(device, staging_buf, nullptr);
            if (staging_mem != VK_NULL_HANDLE) vkFreeMemory(device, staging_mem, nullptr);
            if (color_view != VK_NULL_HANDLE) vkDestroyImageView(device, color_view, nullptr);
            if (color_image != VK_NULL_HANDLE) vkDestroyImage(device, color_image, nullptr);
            if (color_mem != VK_NULL_HANDLE) vkFreeMemory(device, color_mem, nullptr);
            vkDestroyDevice(device, nullptr);
        }
        if (instance != VK_NULL_HANDLE) {
            vkDestroyInstance(instance, nullptr);
        }
    }
};

} // namespace nx2
