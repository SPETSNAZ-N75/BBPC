// SPDX-License-Identifier: GPL-2.0-or-later
// bbport: the display/frame plumbing that used to sit around the temporal upscaler. The
// upscaler backends (FSR 3.1/4/4.1.1, DLSS, TAA, XeSS) and frame generation were removed;
// rendering is native (Native AA preset) at all times. See vk_temporal_upscaler.h.

#include "video_core/renderer_vulkan/vk_temporal_upscaler.h"

#include <cstdio>
#include <cstring>
#include <string>

#include <vk_mem_alloc.h>

#include "video_core/renderer_vulkan/vk_frame_capture.h"
#include "video_core/renderer_vulkan/vk_scene_resolution.h"
#include "video_core/renderer_vulkan/scene_resolution.h"
#include "video_core/renderer_vulkan/vk_camera_motion.h"
#include "video_core/renderer_vulkan/vk_gpu_profiler.h"
#include "video_core/renderer_vulkan/ui_composition.h"
#include "video_core/renderer_vulkan/vk_instance.h"
#include "video_core/renderer_vulkan/vk_scheduler.h"
#include "video_core/texture_cache/texture_cache.h"
#include "bbport_settings.h"
#include "lantern_switches.h"
namespace Vulkan {

TemporalUpscaler::TemporalUpscaler(const Instance& instance_, Scheduler& scheduler_,
                                   VideoCore::TextureCache& texture_cache_, Runtime& runtime_,
                                   CameraMotion& camera_motion_, SceneTargets& scene_targets_,
                                   HdrNative& hdr_native_)
    : instance{instance_}, scheduler{scheduler_}, texture_cache{texture_cache_},
      runtime{runtime_}, camera_motion{camera_motion_}, scene_targets{scene_targets_},
      hdr_native{hdr_native_} {
    if (const char* hash = std::getenv("BB_UPSCALE_BEFORE_CS")) {
        trigger_hash = std::strtoull(hash, nullptr, 16);
    }
    if (const char* hash = std::getenv("BB_UI_TRIGGER_VS")) {
        ui_trigger_vs = std::strtoull(hash, nullptr, 16);
    }
    if (const char* res = std::getenv("BB_OUTPUT_RES")) {
        u32 w = 0, h = 0;
        if (std::sscanf(res, "%ux%u", &w, &h) == 2 && w && h) {
            target_width = w;
            target_height = h;
        }
    }
    // Explicit resolution overrides retain the old compatibility path. Normal presets
    // keep guest allocations/UI native and change only host raster targets at frame boundaries.
    scaled_session = std::getenv("BB_RENDER_RES") && std::getenv("BB_RENDER_RES")[0];
    render_width = 1920;
    render_height = 1080;
    if (const char* res = std::getenv("BB_RENDER_RES")) {
        u32 w = 0, h = 0;
        if (std::sscanf(res, "%ux%u", &w, &h) == 2 && w && h) {
            render_width = w;
            render_height = h;
        }
    }
    const char* early_env = std::getenv("BB_UPSCALE_EARLY");
    early_upscale = scaled_session && early_env && early_env[0] == '1' &&
                    render_width == target_width && render_height == target_height;
    if (early_upscale) {
        SceneResolution::Native() = {render_width, render_height};
        scene_targets.SetSize(SceneResolution::Native());
        std::printf("Display: runs on the scene before post-processing, game targets %ux%u\n",
                    render_width, render_height);
    }
    std::printf("Display: native rendering (the upscaler stack was removed)\n");
}

TemporalUpscaler::~TemporalUpscaler() = default;

struct DumpImage {
    vk::Image image; ///< in layout General
    u32 width, height, bytes_per_pixel;
    const char* name;
    const char* format;
    vk::ImageAspectFlagBits aspect = vk::ImageAspectFlagBits::eColor;
};

/// Copies `images` into host buffers after the commands recorded so far and writes them to
/// files once the GPU is done.
void DumpImages(const Instance& instance, Scheduler& scheduler, vk::CommandBuffer cmdbuf,
                int frame, std::initializer_list<DumpImage> images) {
    static const std::string dir = [] {
        const char* env = std::getenv("BB_DUMP_DIR");
        return std::string{env && env[0] ? env : "out/dump"};
    }();
    const vk::MemoryBarrier2 before{
        .srcStageMask = vk::PipelineStageFlagBits2::eAllCommands,
        .srcAccessMask = vk::AccessFlagBits2::eMemoryWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eTransfer,
        .dstAccessMask = vk::AccessFlagBits2::eTransferRead,
    };
    cmdbuf.pipelineBarrier2({.memoryBarrierCount = 1, .pMemoryBarriers = &before});
    for (const auto& image : images) {
        const VkDeviceSize size = VkDeviceSize(image.width) * image.height * image.bytes_per_pixel;
        const VkBufferCreateInfo buffer_ci{
            .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
            .size = size,
            .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        };
        const VmaAllocationCreateInfo alloc_ci{
            .flags = VMA_ALLOCATION_CREATE_MAPPED_BIT |
                     VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT,
            .usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST,
        };
        VkBuffer buffer{};
        VmaAllocation allocation{};
        VmaAllocationInfo info{};
        if (vmaCreateBuffer(instance.GetAllocator(), &buffer_ci, &alloc_ci, &buffer, &allocation,
                            &info) != VK_SUCCESS) {
            std::printf("Dump: no host memory for %s\n", image.name);
            continue;
        }
        const vk::BufferImageCopy region{
            .imageSubresource = {image.aspect, 0, 0, 1},
            .imageExtent = {image.width, image.height, 1},
        };
        cmdbuf.copyImageToBuffer(image.image, vk::ImageLayout::eGeneral, buffer, region);
        char path[512];
        std::snprintf(path, sizeof(path), "%s/f%03d_%s_%ux%u_%s.raw", dir.c_str(), frame,
                      image.name, image.width, image.height, image.format);
        scheduler.DeferPriorityOperation(
            [allocator = instance.GetAllocator(), buffer, allocation, info, size,
             file = std::string{path}] {
                vmaInvalidateAllocation(allocator, allocation, 0, VK_WHOLE_SIZE);
                if (FILE* f = std::fopen(file.c_str(), "wb")) {
                    std::fwrite(info.pMappedData, 1, size, f);
                    std::fclose(f);
                }
                vmaDestroyBuffer(allocator, buffer, allocation);
            });
    }
    const vk::MemoryBarrier2 after{
        .srcStageMask = vk::PipelineStageFlagBits2::eTransfer,
        .srcAccessMask = vk::AccessFlagBits2::eNone,
        .dstStageMask = vk::PipelineStageFlagBits2::eAllCommands,
        .dstAccessMask = vk::AccessFlagBits2::eNone,
    };
    cmdbuf.pipelineBarrier2({.memoryBarrierCount = 1, .pMemoryBarriers = &after});
    std::printf("Dump: frame %d -> %s\n", frame, dir.c_str());
}

void TemporalUpscaler::OnSceneColor(VideoCore::ImageId color) {
    scene_color = color;
}

void TemporalUpscaler::OnBlendedSceneDraw() {
    // Reactive-mask machinery removed with the upscaler.
}

void TemporalUpscaler::OnSceneComposite() {
    // Reactive-mask machinery removed with the upscaler.
}

void TemporalUpscaler::OnDispatch(u64 cs_hash) {
    if (cs_hash != trigger_hash) {
        return;
    }
    if (!done_this_frame && (!Scaled() || early_upscale)) {
        done_this_frame = true;
    }
    // bbport: native HDR output: the scene color the post-processing starts from, at 1080p
    // output; a reduced scene (scaled presets) is resolved into it, as the game's own compute
    // passes reading it would. (scene_color is only set while an upscaler ran: never.)
    if (scene_color && HdrNative::Wanted()) {
        hdr_native.OnSceneColor(scene_color);
    }
}

bool TemporalUpscaler::RasterScaling() const {
    return (!scaled_session || early_upscale) && scene_targets.Reduced() && !done_this_frame;
}

float TemporalUpscaler::SceneMipBias() const {
    return 0.0f;
}

bool TemporalUpscaler::OnFrameStart() {
    // bbport: BB_PRESET_FILE=<file> holding a preset number, read about once a second: switches
    // the preset like the menu does (scripted tests of live preset changes).
    static const char* preset_file = std::getenv("BB_PRESET_FILE");
    static u32 preset_file_frames = 0;
    if (preset_file && ++preset_file_frames % 64 == 0) {
        if (FILE* f = std::fopen(preset_file, "r")) {
            int value = 0;
            int output = -1;
            const int fields = std::fscanf(f, "%d %d", &value, &output);
            if (fields >= 1 && value >= 0 && value < BbSettings::PresetCount) {
                BbSettings::Get().preset.store(value);
            }
            if (fields >= 2 && output >= 0 && output < BbSettings::OutputCount) {
                BbSettings::Get().output_res.store(output);
            }
            std::fclose(f);
        }
    }
    const auto& settings = BbSettings::Get();
    // The guest's startup resolution patch remains in effect until restart.
    const int preset = BbSettings::RenderPreset();
    // bbport: the Custom preset's ratio (render_scale) moves its render size like a preset change.
    const float preset_scale = BbSettings::PresetScale(preset);
    const bool scale_changed = applied_scale != preset_scale;
    const int output = settings.output_res.load();
    const bool output_changed = !scaled_session && applied_output != output;
    if (output_changed) {
        target_width = BbSettings::OutputWidth(output);
        target_height = BbSettings::OutputHeight(output);
        std::printf("Output resolution: %ux%u (live)\n", target_width, target_height);
    }
    const bool changed = output_changed || applied_preset != preset || scale_changed;
    if (!scaled_session || early_upscale) {
        // bbport: live scene sizes reduce the game's 1920x1080 targets only. A third-party
        // resolution patch (3440x1440 with a 1080p output) left none to reduce, and a preset
        // change in the menu crashed the driver (nvoglv64): such a scene stays native.
        // Without an upscaler the scene stays native in every case (ForScale 1.0).
        const auto game_size = camera_motion.RenderSize();
        const bool game_1080p =
            game_size[0] == 0 ||
            (game_size[0] == SceneResolution::Native().width &&
             game_size[1] == SceneResolution::Native().height);
        static bool told = false;
        if (!game_1080p && preset != 0 && !told) {
            told = true;
            std::printf("Display: the game renders %ux%u (a resolution patch): presets stay "
                        "native; set Output resolution in the launcher instead\n",
                        game_size[0], game_size[1]);
        }
        scene_targets.SetSize(SceneResolution::ForScale(1.0, {target_width, target_height}));
        if (!early_upscale) {
            render_width = scene_targets.Size().width;
            render_height = scene_targets.Size().height;
        }
    }
    const bool render_is_scene = Scaled() && !early_upscale;
    BbSettings::Get().active_render_width = render_is_scene ? render_width : scene_targets.Size().width;
    BbSettings::Get().active_render_height =
        render_is_scene ? render_height : scene_targets.Size().height;
    applied_preset = preset;
    applied_scale = preset_scale;
    applied_output = output;

    // The display pass of an upscaled frame read the upscaled UI image (never now).
    display_redirect = ui_phase;
    ui_phase = false;
    ui_read_barrier = false;
    done_this_frame = false;
    scene_color = {};
    return changed;
}

void TemporalUpscaler::OnDisplayPass(VAddr address, VideoCore::ImageId frame) {
    // bbport: native HDR output: the game's tonemapped frame before the display pass.
    HdrNative::Source source{};
    if (HdrNative::Wanted() && !Scaled()) {
        // The game's UI target: the one the UI-free copy came from. Another frame-size RGBA8
        // target there (the display pass could read either) is a mismatch: no gain map.
        if (LdrFrame(frame)) {
            source = hdr_native.Guest(frame, vk::Format::eR8G8B8A8Unorm);
        }
    }
    hdr_native.OnDisplayPass(address, source);
}

void TemporalUpscaler::OnColorTarget(VideoCore::ImageId) {
    // The upscaled-frame tracking removed with the upscaler.
}

void TemporalUpscaler::OnDraw(u64, VideoCore::ImageId, VideoCore::ImageId, bool, bool) {
    // The scaled-presets UI composition removed with the upscaler.
}

vk::ImageView TemporalUpscaler::Mirror(vk::Image image, std::vector<MirrorView>& views,
                                       vk::Format format, vk::ComponentMapping mapping) {
    for (const auto& entry : views) {
        if (entry.format == format && entry.mapping == mapping) {
            return *entry.view;
        }
    }
    const vk::ImageViewUsageCreateInfo usage{
        .usage = vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eColorAttachment,
    };
    auto view = Check(instance.GetDevice().createImageViewUnique({
        .pNext = &usage,
        .image = image,
        .viewType = vk::ImageViewType::e2D,
        .format = format,
        .components = mapping,
        .subresourceRange = {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1},
    }));
    const vk::ImageView handle = *view;
    views.push_back({format, mapping, std::move(view)});
    return handle;
}

bool TemporalUpscaler::RedirectColor(VideoCore::ImageId color,
                                     const VideoCore::ImageViewInfo& view_info, Target& target) {
    if (ui_phase && color == ui_color) {
        target = {Mirror(vk::Image(ui_image), ui_views, view_info.format, {}),
                  vk::ImageLayout::eGeneral, ui_width, ui_height, true};
        return true;
    }
    const auto& image = texture_cache.GetImage(color);
    const VAddr address = image.info.guest_address;
    if (!FrameCapture::IsDisplayBuffer(address)) {
        display_redirect = false;
        return false;
    }
    std::scoped_lock lock{display_mutex};
    auto& display = displays[address];
    if (!display_redirect) {
        display.valid = false; // not upscaled: the presenter shows the guest buffer
        return false;
    }
    return false;
}

bool TemporalUpscaler::RedirectDepth(VideoCore::ImageId depth, Target& target) {
    // The upscaled UI depth image went with the upscaler: never redirected.
    (void)depth;
    (void)target;
    return false;
}

bool TemporalUpscaler::RedirectSampled(VideoCore::ImageId image,
                                       const VideoCore::ImageViewInfo& info, vk::ImageView& view,
                                       vk::ImageLayout& layout) {
    if (!display_redirect || image != ui_color) {
        return false;
    }
    view = Mirror(vk::Image(ui_image), ui_views, info.format, info.mapping);
    layout = vk::ImageLayout::eGeneral;
    return true;
}

bool TemporalUpscaler::DisplayOverride(VAddr address, Display& display) {
    std::scoped_lock lock{display_mutex};
    const auto it = displays.find(address);
    if (it == displays.end() || !it->second.valid) {
        return false;
    }
    display = {vk::Image(it->second.image), it->second.format, it->second.width, it->second.height};
    // Diagnostic capture of the actual completed display buffer, including native UI.
    // BB_PRESENT_DUMP_COUNT=N: the trigger dumps N consecutive frames (temporal stability).
    static const char* dump = std::getenv("BB_PRESENT_DUMP_TRIGGER");
    static const int dump_count = [] {
        const char* env = std::getenv("BB_PRESENT_DUMP_COUNT");
        return env ? std::max(1, std::atoi(env)) : 1;
    }();
    static int dump_index = 0;
    static int dump_remaining = 0;
    if (dump && dump_remaining == 0 && std::remove(dump) == 0) {
        dump_remaining = dump_count;
    }
    if (dump_remaining > 0) {
        --dump_remaining;
        scheduler.EndRendering();
        const bool bgra = display.format == vk::Format::eB8G8R8A8Unorm ||
                          display.format == vk::Format::eB8G8R8A8Srgb;
        DumpImages(instance, scheduler, scheduler.CommandBuffer(), dump_index++,
                   {{display.image, display.width, display.height, 4, "present",
                     bgra ? "bgra" : "rgba"}});
    }
    return true;
}

void DumpFinalFrameIfDue(const Instance& instance, Scheduler& scheduler, vk::CommandBuffer cmdbuf,
                         vk::Image image, u32 width, u32 height, vk::Format format) {
    static const char* trigger = std::getenv("BB_FINAL_DUMP_TRIGGER");
    static int index = 0;
    if (!trigger || std::remove(trigger) != 0) {
        return;
    }
    const bool bgra = format == vk::Format::eB8G8R8A8Unorm || format == vk::Format::eB8G8R8A8Srgb;
    DumpImages(instance, scheduler, cmdbuf, index++,
               {{image, width, height, 4, "final", bgra ? "bgra" : "rgba"}});
}

bool TemporalUpscaler::PresentDumpDue() {
    // Diagnostic capture of the actual completed display buffer, including native UI.
    // BB_PRESENT_DUMP_COUNT=N: the trigger dumps N consecutive frames (temporal stability).
    static const char* dump = std::getenv("BB_PRESENT_DUMP_TRIGGER");
    static const int dump_count = [] {
        const char* env = std::getenv("BB_PRESENT_DUMP_COUNT");
        return env ? std::max(1, std::atoi(env)) : 1;
    }();
    if (dump && present_dump_remaining == 0 && std::remove(dump) == 0) {
        present_dump_remaining = dump_count;
    }
    if (present_dump_remaining == 0) {
        return false;
    }
    --present_dump_remaining;
    return true;
}

void TemporalUpscaler::DumpPresented(vk::Image image, u32 width, u32 height, vk::Format format) {
    scheduler.EndRendering();
    const bool bgra = format == vk::Format::eB8G8R8A8Unorm || format == vk::Format::eB8G8R8A8Srgb;
    DumpImages(instance, scheduler, scheduler.CommandBuffer(), present_dump_index++,
               {{image, width, height, 4, "present", bgra ? "bgra" : "rgba"}});
}

bool TemporalUpscaler::Scaled() const {
    return scaled_session || target_width != 1920 || target_height != 1080;
}

std::array<u32, 2> TemporalUpscaler::SceneSize(u32 w, u32 h) const {
    if (!scaled_session) return {render_width, render_height};
    // The game's own render size (scene constants); BB_RENDER_RES until the first camera.
    auto size = camera_motion.RenderSize();
    if (size[0] == 0 || size[1] == 0) {
        size = {render_width, render_height};
    }
    return {std::min(size[0], w), std::min(size[1], h)};
}

bool TemporalUpscaler::LdrFrame(VideoCore::ImageId id) const {
    if (!id) {
        return false;
    }
    const auto& image = texture_cache.GetImage(id);
    return UiComposition::FrameFormat(image.info.pixel_format) &&
           RenderTarget(image.info.size.width, image.info.size.height) &&
           !FrameCapture::IsDisplayBuffer(image.info.guest_address);
}

} // namespace Vulkan
