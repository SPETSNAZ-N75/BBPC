// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <chrono>
#include <sstream>
#include <string>
#include "gpu/shim/bbport_settings.h"

static void SaveAndWait() {
    BbSettings::Save();
    if (!BbSettings::FlushSaves(std::chrono::seconds(10))) {
        std::fprintf(stderr, "settings-test: the save worker did not finish\n");
        std::abort();
    }
}

static std::string Read(const char* path) {
    std::ifstream file(path);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

int main() {
    const auto temporary = std::filesystem::temp_directory_path() /
        ("bbport-settings-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::string filename = temporary.string();
    const char* path = filename.c_str();
    const char ini[] = "# launcher\nupscaler=off\nkey.cross=X, Space\npad.circle=a\nshow_fps=0\n"
                       "fullscreen_hint=1\n";
    { std::ofstream file(path); file << ini; assert(file.good()); }
#ifdef _WIN32
    _putenv_s("BB_CONFIG", path);
#else
    setenv("BB_CONFIG", path, 1);
#endif

    BbSettings::Load();
    auto& s = BbSettings::Get();
    assert(s.upscaler == BbSettings::UpscalerOff && !s.show_fps && s.menu_x < 0.0f);
    assert(s.graphics_ao_quality == 0 && s.startup_ao_quality == 0);
    s.graphics_ao_quality = 1;
    assert(s.startup_ao_quality == 0);
    s.show_fps = true;
    s.menu_x = 0.625f;
    s.menu_y = 0.125f;
    s.fullscreen = true;
    SaveAndWait();

    const std::string saved = Read(path);
    assert(saved.find("# launcher\nupscaler=off\nkey.cross=X, Space\npad.circle=a\nshow_fps=1\n"
                      "fullscreen_hint=1\n") == 0);
    assert(saved.find("menu_pos=0.6250,0.1250\n") != std::string::npos);
    assert(saved.find("fullscreen=1\n") != std::string::npos);
    assert(saved.find("graphics_ao_quality=1\n") != std::string::npos);

    s.menu_x = -1.0f;
    s.menu_y = -1.0f;
    BbSettings::Load();
    assert(s.menu_x == 0.625f && s.menu_y == 0.125f && s.upscaler == BbSettings::UpscalerOff);
    assert(s.graphics_ao_quality == 1 && s.startup_ao_quality == 1);
    s.graphics_ao_quality = 0;
    assert(s.startup_ao_quality == 1);
    s.graphics_ao_quality = 1;
    SaveAndWait();
    assert(Read(path).find("key.cross=X, Space\n") != std::string::npos);
    // An old ini's upscaler line (fsr3/dlss/xess) reads as off and saves back off.
    BbSettings::Load();
    assert(s.upscaler == BbSettings::UpscalerOff);
    s.camera_controls = true;
    s.camera_fov_scale = 1.25f;
    s.camera_distance_scale = 0.80f;
    s.camera_height_scale = 1.10f;
    SaveAndWait();
    s.camera_controls = false;
    s.camera_fov_scale = s.camera_distance_scale = s.camera_height_scale = 1.0f;
    BbSettings::Load();
    assert(s.camera_controls && s.camera_fov_scale == 1.25f);
    assert(s.camera_distance_scale == 0.80f && s.camera_height_scale == 1.10f);
    s.change_appearance=true;s.rebirth=true;s.graphics_controls=true;
    s.graphics_bloom=0.7f;s.graphics_shadow_scale=1.4f;
    assert(s.graphics_point_fog_glow_size == 0.08f);
    s.graphics_point_fog_glow_size = 0.15f;
    SaveAndWait();
    assert(Read(path).find("graphics_point_fog_glow_size=0.150\n") != std::string::npos);
    s.rebirth=false;s.graphics_bloom=1.0f;s.graphics_point_fog_glow_size=0.08f;
    BbSettings::Load();
    assert(s.change_appearance && s.rebirth && s.graphics_controls && s.graphics_bloom==0.7f && s.graphics_shadow_scale==1.4f);
    assert(s.graphics_point_fog_glow_size == 0.15f);
    for (const auto& [input, expected] :
         {std::pair{"0", 0}, {"1", 1}, {"-1", 0}, {"2", 0}, {"nan", 0}, {"1bad", 0}}) {
        { std::ofstream file(path); file << "graphics_ao_quality=" << input << "\n"; }
        BbSettings::Load();
        assert(s.graphics_ao_quality == expected && s.startup_ao_quality == expected);
        SaveAndWait();
        assert(Read(path).find("graphics_ao_quality=" + std::to_string(expected) + "\n") !=
               std::string::npos);
    }
    for (int e = BbSettings::EffectFirstLighting; e < BbSettings::EffectCount; ++e) {
        assert(!BbSettings::Effects[e].default_on);
    }
    { std::ofstream file(path); file << "effect_gi=1\ngraphics_gi_strength=99\ngraphics_ssr_intensity=-1\ngraphics_volumetric_intensity=nan\ngraphics_point_fog_glow_size=9\ngraphics_shadow_resolution=9\ngraphics_motion_blur_quality=1\n"; }
    BbSettings::Load();
    assert(s.effects[BbSettings::EffectGi] && s.graphics_gi_strength == 12.0f && s.graphics_ssr_intensity == 0.0f);
    assert(s.graphics_volumetric_intensity == 1.0f && s.graphics_shadow_resolution == 2);
    assert(s.graphics_point_fog_glow_size == 0.20f);
    assert(s.startup_motion_blur_quality == 1 && s.startup_effects[BbSettings::EffectGi]);
    SaveAndWait();
    BbSettings::Load();
    assert(s.effects[BbSettings::EffectGi] && s.graphics_gi_strength == 12.0f && s.graphics_shadow_resolution == 2);
    s.graphics_point_fog_falloff = BbSettings::PointFogFalloffClassic;
    s.graphics_point_fog_glow_size = BbSettings::PointFogGlowSizeDefault;
    { std::ofstream file(path); file << "graphics_bloom=1.00\n"; }
    BbSettings::Load();
    assert(s.graphics_point_fog_falloff == BbSettings::PointFogFalloffClassic);
    SaveAndWait();
    assert(Read(path).find("graphics_point_fog_falloff=0\n") != std::string::npos);
    assert(Read(path).find("graphics_point_fog_glow_size=0.080\n") != std::string::npos);
    s.graphics_point_fog_falloff = BbSettings::PointFogFalloffInverseSquare;
    s.graphics_point_fog_glow_size = 0.12f;
    SaveAndWait();
    assert(Read(path).find("graphics_point_fog_falloff=1\n") != std::string::npos);
    assert(Read(path).find("graphics_point_fog_glow_size=0.120\n") != std::string::npos);
    s.graphics_point_fog_falloff = BbSettings::PointFogFalloffClassic;
    s.graphics_point_fog_glow_size = BbSettings::PointFogGlowSizeDefault;
    BbSettings::Load();
    assert(s.graphics_point_fog_falloff == BbSettings::PointFogFalloffInverseSquare);
    assert(s.graphics_point_fog_glow_size == 0.12f);
    s.graphics_point_fog_falloff = BbSettings::PointFogFalloffClassic;
    SaveAndWait();
    s.graphics_point_fog_falloff = BbSettings::PointFogFalloffInverseSquare;
    BbSettings::Load();
    assert(s.graphics_point_fog_falloff == BbSettings::PointFogFalloffClassic);
    for (const char* input : {"2", "-1", "nan", "1bad", ""}) {
        s.graphics_point_fog_falloff = BbSettings::PointFogFalloffInverseSquare;
        { std::ofstream file(path); file << "graphics_point_fog_falloff=" << input << "\n"; }
        BbSettings::Load();
        assert(s.graphics_point_fog_falloff == BbSettings::PointFogFalloffClassic);
    }
    for (const auto& [input, expected] :
         {std::pair{"nan", 0.08f}, {"inf", 0.20f}, {"-inf", 0.03f}, {"-5", 0.03f}, {"0.1", 0.1f}}) {
        { std::ofstream file(path); file << "graphics_point_fog_glow_size=" << input << "\n"; }
        BbSettings::Load();
        assert(s.graphics_point_fog_glow_size == expected);
    }
    static_assert(BbSettings::PointFogGlowSize(1e30f) == BbSettings::PointFogGlowSizeMax);
    static_assert(BbSettings::PointFogGlowSize(-1e30f) == BbSettings::PointFogGlowSizeMin);
    static_assert(BbSettings::PointFogGlowSize(0.05f) == 0.05f);
    { std::ofstream file(path); file << "camera_fov_scale=nan\ncamera_distance_scale=-10\ncamera_height_scale=inf\n"; }
    BbSettings::Load();
    assert(s.camera_fov_scale == 1.0f && s.camera_distance_scale == 0.5f && s.camera_height_scale == 1.0f);
    { std::ofstream file(path); file << "menu_language=pt_BR\n"; }
    BbSettings::Load();
    assert(s.menu_language == BbSettings::MenuLanguage::PortugueseBrazil);
    assert(std::string(BbSettings::MenuText("Close", "Закрыть")) == "Fechar");
    assert(std::string(BbSettings::MenuText("Not in the tables", "x")) == "Not in the tables");
    SaveAndWait();
    assert(Read(path).find("menu_language=pt_BR\n") != std::string::npos);
    s.menu_language = BbSettings::MenuLanguage::Turkish;
    assert(std::string(BbSettings::MenuText("Close", "Закрыть")) == "Kapat");
    s.menu_language = BbSettings::MenuLanguage::Russian;
    assert(std::string(BbSettings::MenuText("Close", "Закрыть")) == "Закрыть");
    { std::ofstream file(path); file << "cheat_vials=infinite\ncheat_bullets=50\n"; }
    BbSettings::Load();
    assert(s.cheat_vials == BbSettings::CheatInfinite && s.cheat_bullets == 50);
    SaveAndWait();
    assert(Read(path).find("cheat_vials=infinite\n") != std::string::npos);
    assert(Read(path).find("cheat_bullets=50\n") != std::string::npos);
    { std::ofstream file(path); file << "cheat_vials=100\ncheat_bullets=lots\n"; }
    BbSettings::Load();
    assert(s.cheat_vials == BbSettings::CheatOff && s.cheat_bullets == BbSettings::CheatOff);
    SaveAndWait();
    assert(Read(path).find("cheat_vials=off\n") != std::string::npos);
    assert(Read(path).find("cheat_gun_range=off\n") != std::string::npos);
    assert(Read(path).find("cheat_echo_multiplier=1\n") != std::string::npos);
    assert(Read(path).find("cheat_stamina=0\n") != std::string::npos);
    {
        std::ofstream file(path);
        file << "cheat_stamina=1\ncheat_stealth=1\ncheat_gun_range=200\ncheat_keep_echoes=1\n"
                "cheat_echo_multiplier=5\ncheat_no_durability=1\ncheat_consumables=1\n";
    }
    BbSettings::Load();
    assert(s.cheat_stamina && s.cheat_stealth && s.cheat_keep_echoes && s.cheat_no_durability && s.cheat_consumables);
    assert(s.cheat_gun_range == 200 && s.cheat_echo_multiplier == 5);
    SaveAndWait();
    for (const char* line : {"cheat_stamina=1\n", "cheat_stealth=1\n", "cheat_gun_range=200\n", "cheat_keep_echoes=1\n",
                             "cheat_echo_multiplier=5\n", "cheat_no_durability=1\n", "cheat_consumables=1\n"}) {
        assert(Read(path).find(line) != std::string::npos);
    }
    {
        std::ofstream file(path);
        file << "cheat_stamina=0\ncheat_stealth=0\ncheat_gun_range=250\ncheat_keep_echoes=0\n"
                "cheat_echo_multiplier=3\ncheat_no_durability=0\ncheat_consumables=0\n";
    }
    BbSettings::Load();
    assert(!s.cheat_stamina && !s.cheat_stealth && !s.cheat_keep_echoes && !s.cheat_no_durability && !s.cheat_consumables);
    assert(s.cheat_gun_range == 0 && s.cheat_echo_multiplier == 1);
    { std::ofstream file(path); file << "cheat_gun_range=300\ncheat_echo_multiplier=10\n"; }
    BbSettings::Load();
    assert(s.cheat_gun_range == 300 && s.cheat_echo_multiplier == 10);
    { std::ofstream file(path); file << "cheat_gun_range=off\ncheat_echo_multiplier=x2\n"; }
    BbSettings::Load();
    assert(s.cheat_gun_range == 0 && s.cheat_echo_multiplier == 1);
    SaveAndWait();
    assert(Read(path).find("cheat_gun_range=off\n") != std::string::npos);
    assert(Read(path).find("cheat_echo_multiplier=1\n") != std::string::npos);
    assert(Read(path).find("hdr=0\n") != std::string::npos);
    assert(Read(path).find("hdr_paper_white=200\n") != std::string::npos);
    assert(Read(path).find("hdr_peak=1000\n") != std::string::npos);
    assert(Read(path).find("hdr_boost=0.25\n") != std::string::npos);
    assert(s.hdr_mode == BbSettings::HdrModeNative);
    assert(Read(path).find("hdr_mode=native\n") != std::string::npos);
    { std::ofstream file(path); file << "hdr=1\nhdr_paper_white=250\nhdr_peak=20000\nhdr_boost=0.75\n"
                                        "hdr_mode=expand\n"; }
    BbSettings::Load();
    assert(s.hdr && s.startup_hdr && s.hdr_paper_white == 250.0f && s.hdr_peak == 4000.0f &&
           s.hdr_boost == 0.75f && s.hdr_mode == BbSettings::HdrModeExpand);
    SaveAndWait();
    for (const char* line : {"hdr=1\n", "hdr_paper_white=250\n", "hdr_peak=4000\n", "hdr_boost=0.75\n",
                             "hdr_mode=expand\n"}) {
        assert(Read(path).find(line) != std::string::npos);
    }
    assert(Read(path).find("hdr_mode=native\n") == std::string::npos);
    { std::ofstream file(path); file << "hdr=0\nhdr_paper_white=10\nhdr_peak=nan\nhdr_boost=-1\n"
                                        "hdr_mode=bright\n"; }
    BbSettings::Load();
    assert(!s.hdr && !s.startup_hdr && s.hdr_paper_white == 10.0f && s.hdr_peak == 1000.0f &&
           s.hdr_boost == 0.0f && s.hdr_mode == BbSettings::HdrModeNative);
    { std::ofstream file(path); file << "hdr_mode=expand\n"; }
    BbSettings::Load();
    assert(s.hdr_mode == BbSettings::HdrModeExpand);
    { std::ofstream file(path); file << "hdr_mode=native\n"; }
    BbSettings::Load();
    assert(s.hdr_mode == BbSettings::HdrModeNative);
#ifdef _WIN32
    _putenv_s("BB_HDR", "1");
    _putenv_s("BB_HDR_PEAK", "600");
    _putenv_s("BB_HDR_MODE", "expand");
#else
    setenv("BB_HDR", "1", 1);
    setenv("BB_HDR_PEAK", "600", 1);
    setenv("BB_HDR_MODE", "expand", 1);
#endif
    BbSettings::Load();
    assert(s.hdr && s.startup_hdr && s.hdr_peak == 600.0f && s.hdr_paper_white == 10.0f &&
           s.hdr_mode == BbSettings::HdrModeExpand);
#ifdef _WIN32
    _putenv_s("BB_HDR", "");
    _putenv_s("BB_HDR_PEAK", "");
    _putenv_s("BB_HDR_MODE", "");
#else
    unsetenv("BB_HDR");
    unsetenv("BB_HDR_PEAK");
    unsetenv("BB_HDR_MODE");
#endif
    BbSettings::Load();
    assert(s.hdr_mode == BbSettings::HdrModeNative);
    assert(!s.hdr_peak_auto);
    { std::ofstream file(path); file << "hdr_peak=800\nhdr_peak_auto=1\n"; }
    BbSettings::Load();
    assert(s.hdr_peak_auto && s.hdr_peak == 800.0f);
    s.hdr_display_peak = 450.0f;
    assert(BbSettings::HdrPeakNits(s) == 450.0f);
    s.hdr_display_peak = 5.0f;
    assert(BbSettings::HdrPeakNits(s) == 800.0f);
    s.hdr_display_peak = 9000.0f;
    assert(BbSettings::HdrPeakNits(s) == BbSettings::HdrPeakMax);
    s.hdr_peak_auto = false;
    s.hdr_display_peak = 450.0f;
    assert(BbSettings::HdrPeakNits(s) == 800.0f);
    SaveAndWait();
    assert(Read(path).find("hdr_peak_auto=0\n") != std::string::npos);
    { std::ofstream file(path); file << "hdr_peak_auto=1\n"; }
    BbSettings::Load();
    assert(s.hdr_peak_auto);
    SaveAndWait();
    assert(Read(path).find("hdr_peak_auto=1\n") != std::string::npos);
    s.hdr_compare = true;
    SaveAndWait();
    assert(Read(path).find("hdr_compare") == std::string::npos);
    s.hdr_compare = false;
    s.hdr_display_peak = 0.0f;
    // The upscaler and frame-generation keys of an old ini are no longer read: they never
    // come back, and the fields stay at their Off defaults.
    { std::ofstream file(path); file << "frame_gen=fsr4\ndlss_preset=k\nreflex=boost\n"; }
    BbSettings::Load();
    assert(s.upscaler == BbSettings::UpscalerOff && s.reflex == BbSettings::ReflexOff);
    std::filesystem::remove(temporary);
    std::puts("PASS: settings save keeps other keys, menu position");
}
