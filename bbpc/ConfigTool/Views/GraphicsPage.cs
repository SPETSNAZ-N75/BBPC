// SPDX-License-Identifier: GPL-3.0-or-later
using Avalonia;
using Avalonia.Controls;
using BloodborneLauncher.Core;

namespace BloodborneLauncher.Views
{
    public sealed class GraphicsPage : LauncherPage
    {
        private readonly SettingRow _glowSizeCard;

        public GraphicsPage() : base(L.T("Graphics"), L.T("Stored in BBPC.ini."))
        {
            Add(Card(SymbolRegular.Gauge24, L.T("Best settings for this PC"), Hardware.Detect().Summary,
                SmallButton(L.T("Recommend…"), SymbolRegular.Sparkle24, (_, _) => MainWindow.Instance!.OfferBestSettings(firstRun: false)), out _));

            var windows = OperatingSystem.IsWindows();

            Group(L.T("Picture"));
            var picture = new StackPanel();
            IniToggle(SymbolRegular.Color24, L.T("Picture tuning"), L.T("Turns the settings below on. Changes here apply when the game next starts; in a running game use the game's System menu (PC Graphics, PC Effects, PC Colour) or the Insert menu"), "graphics_controls");
            IniSlider(SymbolRegular.Lightbulb24, L.T("Bloom"), 0, 3, "graphics_bloom", picture);
            IniSlider(SymbolRegular.Color24, L.T("Saturation"), 0, 3, "graphics_saturation", picture);
            IniSlider(SymbolRegular.BrightnessHigh24, L.T("Brightness"), 0, 3, "graphics_brightness", picture);
            IniSlider(SymbolRegular.DarkTheme24, L.T("Contrast"), 0.8, 1.2, "graphics_contrast", picture, step: 0.01);
            IniSlider(SymbolRegular.Color24, L.T("Hue"), -180, 180, "graphics_hue", picture, step: 1, fallback: 0);
            Body.Children.Add(picture);

            Group(L.T("Camera"));
            IniToggle(SymbolRegular.Camera24, L.T("Camera tuning"), L.T("Turns the three settings below on"), "camera_controls");
            IniSlider(SymbolRegular.ZoomOut24, L.T("Field of view"), 1, 1.5, "camera_fov_scale");
            IniSlider(SymbolRegular.ArrowMaximize24, L.T("Distance"), 0.5, 1.5, "camera_distance_scale");
            IniSlider(SymbolRegular.ArrowBidirectionalUpDown24, L.T("Height"), 0.5, 1.5, "camera_height_scale");

            Group(L.T("Game effects"));
            Body.Children.Add(Text(L.T("Patches to the game, applied when it starts."), "Faint"));
            IniCombo(SymbolRegular.Camera24, L.T("Follow camera"), L.T("Original keeps the game's camera distance, angle and follow speed at 60 FPS and above"), Choices.CameraTuning, "camera_tuning");
            EffectToggle("effect_chromatic_aberration");
            EffectToggle("effect_dof");
            EffectToggle("effect_motion_blur");
            IniCombo(SymbolRegular.Lightbulb24, L.T("Motion blur quality"), L.T("Applied when the game starts"), Choices.MotionBlurQuality, "graphics_motion_blur_quality", dropDown: true);
            EffectToggle("effect_ssao");
            IniSlider(SymbolRegular.DarkTheme24, L.T("Ambient occlusion strength"), 0, 3, "graphics_ao_strength");
            if (windows)
            {
                EffectToggle("effect_gtao");
                IniCombo(SymbolRegular.Color24, L.T("Ambient occlusion quality"),
                    L.T("Regular GTAO is unchanged. High traces three visibility-bitmask GTAO directions at the full internal render resolution and applies a depth/normal-aware denoiser for sharper, more stable contact shadows. Higher GPU cost; needs Better ambient occlusion (GTAO) on. Requires restarting Bloodborne."),
                    Choices.AoQualities, "graphics_ao_quality");
            }
            ComboRow(SymbolRegular.TextFont24, L.T("Anti-Aliasing"),
                L.T("Original is the game's own anti-aliasing. FXAA and SMAA are saved for a later update; they do not change the picture yet"),
                Choices.AntiAliasing,
                () => Ini.Get("graphics_antialiasing", "original"),
                v => Ini.Set("graphics_antialiasing", v), dropDown: true);
            IniToggle(SymbolRegular.CircleHalfFill24, L.T("Vignette"), null, "graphics_vignette");
            IniSlider(SymbolRegular.WeatherFog24, L.T("Fog"), 0, 3, "graphics_fog", snapToOne: true);
            if (windows) EffectToggle("effect_gi");

            Group(L.T("Extra"));
            EffectToggle("effect_pom_cavity");
            EffectToggle("skip_intro");
            EffectToggle("debug_camera");
            EffectToggle("debug_menu");

            Group(L.T("Lighting"));
            IniSlider(SymbolRegular.WeatherSunny24, L.T("Shadow distance"), 0.5, 4, "graphics_shadow_scale");
            EffectToggle("effect_dynamic_shadows");
            EffectToggle("effect_contact_shadows");
            if (windows)
                IniSlider(SymbolRegular.Lightbulb24, L.T("Indirect lighting strength"), 0, 12, "graphics_gi_strength", fallback: 6);
            EffectToggle("effect_volumetric_light");
            IniSlider(SymbolRegular.Lightbulb24, L.T("Volumetric sunlight strength"), 0, 3, "graphics_volumetric_intensity");
            EffectToggle("effect_point_fog");
            IniSlider(SymbolRegular.Lightbulb24, L.T("Lamp fog strength"), 0, 3, "graphics_point_fog_intensity");
            ComboRow(SymbolRegular.Lightbulb24, L.T("Lamp fog falloff"), L.T("Classic is the original lamp fog. Inverse-square gives a bright, tight glow at each flame that falls off fast, and costs more GPU time than classic. Needs Fog around lamps."),
                Choices.PointFogFalloff, () => Ini.Get("graphics_point_fog_falloff", "0"), v => Ini.Set("graphics_point_fog_falloff", v),
                changed: UpdateGlowSize, dropDown: true);
            SliderRow(SymbolRegular.Lightbulb24, L.T("Lamp fog glow size"), L.T("Used by the inverse-square falloff"), 0.03, 0.2, 0.01,
                () => ParseDouble(Ini.Get("graphics_point_fog_glow_size", Fmt(0.08)), 0.08), v => Ini.Set("graphics_point_fog_glow_size", Fmt(v)));
            EffectToggle("effect_point_shadows");
            _glowSizeCard = (SettingRow)Body.Children[^1];
            UpdateGlowSize();
        }

        /// <summary>Fog strength 1 is "no fog": values within 0.005 of it are stored as exactly 1.</summary>
        public static double SnapToOne(double value) => Math.Abs(value - 1) < 0.005 ? 1 : value;

        private void IniSlider(SymbolRegular icon, string title, double min, double max, string key, Panel? into = null,
            double step = 0.05, double fallback = 1.0, bool snapToOne = false) =>
            SliderRow(icon, title, null, min, max, step, () => ParseDouble(Ini.Get(key, Fmt(fallback)), fallback), v => Ini.Set(key, Fmt(snapToOne ? SnapToOne(v) : v)), into: into);

        private void EffectToggle(string key)
        {
            var effect = Choices.Effects.First(e => e.Key == key);
            IniToggle(EffectIcon(key), effect.Title, effect.Hint, key);
        }

        private static SymbolRegular EffectIcon(string key) => key switch
        {
            "skip_intro" => SymbolRegular.FastForward24,
            "debug_camera" => SymbolRegular.Camera24,
            "debug_menu" => SymbolRegular.Bug24,
            _ => SymbolRegular.Color24,
        };

        private void UpdateGlowSize() => _glowSizeCard.IsEnabled = Ini.Get("graphics_point_fog_falloff", "0") == "1";
    }
}
