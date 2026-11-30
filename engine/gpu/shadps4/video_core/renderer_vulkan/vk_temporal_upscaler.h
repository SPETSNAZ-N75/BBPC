// SPDX-License-Identifier: GPL-2.0-or-later
// bbport: the display/frame plumbing that used to sit around the temporal upscaler. The
// upscaler backends (FSR 3.1/4/4.1.1, DLSS, TAA, XeSS) and frame generation were removed;
// rendering is native (Native AA preset) at all times. What remains:
//  - the live output-size bookkeeping (BB_OUTPUT_RES/BB_RENDER_RES, SceneTargets sizing),
//  - the draw-time hooks the rasterizer and presenter call (no-ops, kept for the call sites),
//  - the diagnostic dumps of display and present buffers (BB_*_DUMP triggers).
//
// BB_RENDER_RES retains the startup-patched guest-resolution path (patches.py).

#pragma once

#include <array>
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "common/types.h"
#include "video_core/renderer_vulkan/vk_common.h"
#include "video_core/renderer_vulkan/upscaler_skips.h"
#include "video_core/renderer_vulkan/vk_hdr_native.h"
#include "video_core/texture_cache/image.h"

namespace VideoCore {
class TextureCache;
}

namespace Vulkan {

class Instance;
class Scheduler;
class Runtime;
class CameraMotion;
class SceneTargets;

/// bbport BB_FINAL_DUMP_TRIGGER: the frame as presented is saved as final_<w>x<h> in
/// BB_DUMP_DIR when the trigger file exists (consumed). `image` in General.
void DumpFinalFrameIfDue(const Instance& instance, Scheduler& scheduler, vk::CommandBuffer cmdbuf,
                         vk::Image image, u32 width, u32 height, vk::Format format);

class TemporalUpscaler {
public:
    TemporalUpscaler(const Instance& instance, Scheduler& scheduler,
                     VideoCore::TextureCache& texture_cache, Runtime& runtime,
                     CameraMotion& camera_motion, SceneTargets& scene_targets,
                     HdrNative& hdr_native);
    ~TemporalUpscaler();

    /// Upscaling is removed: never on.
    [[nodiscard]] bool Enabled() const noexcept {
        return false;
    }

    /// A draw into a full-size RGBA16F target with the scene depth: the scene color.
    void OnSceneColor(VideoCore::ImageId color);

    /// A blended (transparent) draw into the scene color that is not a full-screen pass.
    [[nodiscard]] u64 TriggerHash() const noexcept {
        return trigger_hash;
    }
    [[nodiscard]] VideoCore::ImageId SceneColor() const noexcept {
        return scene_color;
    }
    void OnBlendedSceneDraw();

    /// A full-screen pass into the scene color: after a snapshot, the reactive mask is taken
    /// before it (the fog composite rewrites every pixel).
    void OnSceneComposite();

    /// Before a compute dispatch: the post-processing combine shader triggered the upscale.
    void OnDispatch(u64 cs_hash);

    /// Start of a frame in the command stream (display pass).
    bool OnFrameStart();
    /// bbport: native HDR output (vk_hdr_native.h). Right before OnFrameStart: the display pass
    /// copies the finished frame into the display buffer at `address`; `frame` is the target
    /// the previous draw rendered into.
    void OnDisplayPass(VAddr address, VideoCore::ImageId frame);
    bool RasterScaling() const;
    /// bbport: LOD bias for scene materials while a reduced scene is upscaled; without an
    /// upscaler the scene is never reduced, so there is no bias.
    [[nodiscard]] float SceneMipBias() const;
    /// bbport: the state RedirectColor/RedirectDepth/RasterScaling depend on, for memoizing a
    /// draw's render state (Rasterizer::BeginRendering).
    [[nodiscard]] u64 RedirectState() const noexcept {
        return u64(ui_phase) | u64(display_redirect) << 1 | u64(done_this_frame) << 2 |
               u64(ui_color.index) << 8 | u64(ui_depth.index) << 36;
    }

    /// This frame's sub-pixel jitter in pixels; without an upscaler there is none.
    [[nodiscard]] std::array<float, 2> Jitter() const noexcept {
        return {};
    }

    // Scaled presets (live scene sizes; the copy path ran them without an upscaler too).

    /// After identifying this draw's targets, before drawing any UI pixels.
    void OnDraw(u64 vs_hash, VideoCore::ImageId color, VideoCore::ImageId depth,
                bool native_viewport, bool widened_ui_viewport = false);

    /// A pass's first color target: the last render-size RGBA8 target before the UI is the
    /// game's finished frame.
    void OnColorTarget(VideoCore::ImageId color);

    struct Target {
        vk::ImageView view;
        vk::ImageLayout layout;
        u32 width, height;
        bool native_ui = false;
    };
    /// Render target redirection (UI passes, display pass): false when not redirected.
    /// `view` is the game's view of the image: redirected views mirror its format (sRGB) and,
    /// for sampling, its channel swizzle.
    bool RedirectColor(VideoCore::ImageId color, const VideoCore::ImageViewInfo& view,
                       Target& target);
    bool RedirectDepth(VideoCore::ImageId depth, Target& target);
    /// A sampled image replaced by the upscaled frame (the display pass).
    bool RedirectSampled(VideoCore::ImageId image, const VideoCore::ImageViewInfo& info,
                         vk::ImageView& view, vk::ImageLayout& layout);
    /// Whether RedirectSampled would replace `image` (it may record a barrier then).
    [[nodiscard]] bool RedirectsSampled(VideoCore::ImageId image) const {
        return display_redirect && image == ui_color;
    }

    /// Presenter: the output-size display buffer standing in for the guest one at `address`.
    struct Display {
        vk::Image image;
        vk::Format format;
        u32 width, height;
    };
    bool DisplayOverride(VAddr address, Display& display);
    /// BB_PRESENT_DUMP_TRIGGER: whether this presented frame is to be saved (consumes the trigger).
    bool PresentDumpDue();
    /// Saves `image` (General layout, 4 bytes a pixel) as present_<w>x<h> in BB_DUMP_DIR.
    void DumpPresented(vk::Image image, u32 width, u32 height, vk::Format format);

private:
    /// Render size below the scaled-preset output size (the resolution patch is on).
    [[nodiscard]] bool Scaled() const;
    /// A target of the patched render size: the game allocates it with aligned dimensions
    /// (a 1916x1078 scene in 1916x1080 targets).
    [[nodiscard]] bool RenderTarget(u32 w, u32 h) const {
        if (!scaled_session) return w == 1920 && h == 1080;
        return w >= render_width && h >= render_height && w < render_width + 8 &&
               h < render_height + 8;
    }
    /// bbport: native HDR output: the game's tonemapped frame (the UI target): RGBA8 of the
    /// render size, not a display buffer.
    [[nodiscard]] bool LdrFrame(VideoCore::ImageId id) const;
    /// The scene's size inside a `w` x `h` render target: the game's viewport.
    [[nodiscard]] std::array<u32, 2> SceneSize(u32 w, u32 h) const;

    const Instance& instance;
    Scheduler& scheduler;
    VideoCore::TextureCache& texture_cache;
    Runtime& runtime;
    CameraMotion& camera_motion;
    SceneTargets& scene_targets;
    HdrNative& hdr_native;
    int applied_preset = -1;
    float applied_scale = 0.0f; ///< bbport: PresetScale of applied_preset (the Custom ratio moves)
    u64 trigger_hash = 0x9a9cf8a9;
    VideoCore::ImageId scene_color{};
    bool done_this_frame = false;
    int applied_output = -1;
    u32 target_width = 1920, target_height = 1080; ///< output size of scaled presets
    u64 ui_trigger_vs = 0x34e8a281;
    /// Views of the port's images in the formats/swizzles the game's views use.
    struct MirrorView {
        vk::Format format;
        vk::ComponentMapping mapping;
        vk::UniqueImageView view;
    };
    VideoCore::ImageId ui_color{}, ui_depth{};
    bool ui_phase = false;         ///< from the upscale to the next display pass (unused: never set)
    bool display_redirect = false; ///< the display pass of an upscaled frame (never set now)
    bool ui_read_barrier = false;
    VideoCore::UniqueImage ui_image; ///< the output-size UI image (never created now)
    std::vector<MirrorView> ui_views;
    u32 ui_width = 0, ui_height = 0;
    bool scaled_session = false;
    bool early_upscale = false;
    u32 render_width = 0, render_height = 0;
    vk::ImageView Mirror(vk::Image image, std::vector<MirrorView>& views, vk::Format format,
                         vk::ComponentMapping mapping);
    struct DisplayImage {
        VideoCore::UniqueImage image;
        std::vector<MirrorView> views;
        vk::Format format{};
        u32 width = 0, height = 0;
        bool valid = false;
    };
    std::mutex display_mutex;
    int present_dump_remaining = 0, present_dump_index = 0;
    std::unordered_map<VAddr, DisplayImage> displays;
};

} // namespace Vulkan
