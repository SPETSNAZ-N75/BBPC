// SPDX-License-Identifier: GPL-3.0-or-later
using Avalonia;
using Avalonia.Controls;
using BloodborneLauncher.Core;

namespace BloodborneLauncher.Views
{
    public sealed class GraphicsPage : LauncherPage
    {
        private readonly SettingRow _glowSizeCard;

        public GraphicsPage() : base(L.T("Graphics"), L.T("Stored in lantern.ini."))
        {
            Add(Card(SymbolRegular.Gauge24, L.T("Best settings for this PC"), Hardware.Detect().Summary,
                SmallButton(L.T("Recommend…"), SymbolRegular.Sparkle24, (_, _) => MainWindow.Instance!.OfferBestSettings(firstRun: false)), out _));

            var windows = OperatingSystem.IsWindows();

            Group(L.T("Sharpening"));
            IniToggle(SymbolRegular.Eyedropper24, L.T("Sharpening (RCAS)"), L.T("Turn it up if the picture looks soft"), "sharpen");
            SliderRow(SymbolRegular.SlideSize24, L.T("Sharpening strength"), L.T("Up to 1: an extra sharpening pass; 0.5 is the default"), 0, 2, 0.05,
                () => ParseDouble(Ini.Get("sharpness"), 0.5), v => Ini.Set("sharpness", Fmt(v)));

            Group(L.T("Picture"));
            var picture = new StackPanel();
            IniToggle(SymbolRegular.Color24, L.T("Picture tuning"), L.T("Turns the settings below on. Changes here apply when the game next starts; in a running game use the game's System menu (PC Graphics, PC Effects, PC Colour) or the Insert menu"), "graphics_controls");
            IniToggle(SymbolRegular.CircleHalfFill24, L.T("Vignette"), null, "graphics_vignette", picture);
            IniSlider(SymbolRegular.DarkTheme24, L.T("Ambient occlusion strength"), 0, 3, "graphics_ao_strength", picture);
            IniSlider(SymbolRegular.WeatherSunny24, L.T("Shadow distance"), 0.5, 4, "graphics_shadow_scale", picture);
            IniSlider(SymbolRegular.Lightbulb24, L.T("Bloom"), 0, 3, "graphics_bloom", picture);
            IniSlider(SymbolRegular.Color24, L.T("Saturation"), 0, 3, "graphics_saturation", picture);
            IniSlider(SymbolRegular.BrightnessHigh24, L.T("Brightness"), 0, 3, "graphics_brightness", picture);
            IniSlider(SymbolRegular.DarkTheme24, L.T("Contrast"), 0.8, 1.2, "graphics_contrast", picture, step: 0.01);
            IniSlider(SymbolRegular.Color24, L.T("Hue"), -180, 180, "graphics_hue", picture, step: 1, fallback: 0);
            IniSlider(SymbolRegular.WeatherFog24, L.T("Fog"), 0, 3, "graphics_fog", picture, snapToOne: true);
            Body.Children.Add(picture);

            if (windows)
            {
                Group(L.T("Menus"));
                _ui4k = ToggleRow(SymbolRegular.ZoomIn24, L.T("4K menus"),
                    L.T("Menus, icons and item pictures upscaled 4x on your PC from your own game files. Nothing is downloaded but the scaling tool"),
                    () => UiUpscale.Ready && Ini.Get("ui_4k", "1") != "0", v =>
                    {
                        Ini.Set("ui_4k", v ? "1" : "0");
                        if (v && !UiUpscale.Ready) _ = BuildUi4kAsync();
                    });
                ToggleRow(SymbolRegular.Image24, L.T("2K menu detail"),
                    L.T("Draws the upscaled menus at half their built size. They use a quarter of the video memory and stay as sharp as a 1440p or smaller screen can show. Turn it on before Build and the built textures take a quarter of the disk space too"),
                    () => Ini.Get("ui_2k", "0") == "1", v => Ini.Set("ui_2k", v ? "1" : "0"));
                _ui4kButton = SmallButton(L.T("Build"), SymbolRegular.ArrowDownload24, async (_, _) => await BuildUi4kAsync());
                _ui4kRemove = SmallButton(L.T("Remove"), SymbolRegular.Delete24, (_, _) => RemoveUi4k());
                var ui4kButtons = new StackPanel { Orientation = Avalonia.Layout.Orientation.Horizontal };
                ui4kButtons.Children.Add(_ui4kButton);
                ui4kButtons.Children.Add(_ui4kRemove);
                Add(Card(SymbolRegular.Image24, L.T("4K menu textures"), null, ui4kButtons, out var ui4kHint));
                _ui4kHint = ui4kHint;
                _ui4kBar = new ProgressBar { Height = 4, Minimum = 0, Maximum = 1, Margin = new Thickness(24, 0, 24, 8), IsVisible = false };
                Body.Children.Add(_ui4kBar);
                Body.Children.Add(Text(L.F($"Upscaled with {UiUpscale.Credit}, downloaded once from its official release ({UiUpscale.Project}). It takes a while and uses the GPU; about 3.5 GB on disk."), "Faint"));
                ShowUi4k();
            }

            Group(L.T("Camera"));
            IniToggle(SymbolRegular.Camera24, L.T("Camera tuning"), L.T("Turns the three settings below on"), "camera_controls");
            IniSlider(SymbolRegular.ZoomOut24, L.T("Field of view"), 1, 1.5, "camera_fov_scale");
            IniSlider(SymbolRegular.ArrowMaximize24, L.T("Distance"), 0.5, 1.5, "camera_distance_scale");
            IniSlider(SymbolRegular.ArrowBidirectionalUpDown24, L.T("Height"), 0.5, 1.5, "camera_height_scale");

            Group(L.T("Game effects"));
            Body.Children.Add(Text(L.T("Patches to the game, applied when it starts."), "Faint"));
            IniCombo(SymbolRegular.Cube24, L.T("Model detail"), null, Choices.ModelLod, "model_lod");
            IniCombo(SymbolRegular.Camera24, L.T("Follow camera"), L.T("Original keeps the game's camera distance, angle and follow speed at 60 FPS and above"), Choices.CameraTuning, "camera_tuning");
            foreach (var effect in Choices.Effects)
            {
                // The Linux build ships without these: no GTAO or GI.
                if (!windows && effect.Key is "effect_gtao" or "effect_gi") continue;
                IniToggle(EffectIcon(effect.Key), effect.Title, effect.Hint, effect.Key);
                if (effect.Key == "effect_gtao")
                    IniCombo(SymbolRegular.Color24, L.T("Ambient occlusion quality"),
                        L.T("Regular GTAO is unchanged. High traces three visibility-bitmask GTAO directions at the full internal render resolution and applies a depth/normal-aware denoiser for sharper, more stable contact shadows. Higher GPU cost; needs Better ambient occlusion (GTAO) on. Requires restarting Bloodborne."),
                        Choices.AoQualities, "graphics_ao_quality");
            }

            Group(L.T("Lighting"));
            IniCombo(SymbolRegular.Lightbulb24, L.T("Sun shadow resolution"), L.T("Applied when the game starts"), Choices.ShadowResolution, "graphics_shadow_resolution");
            IniCombo(SymbolRegular.Lightbulb24, L.T("Lamp shadow resolution"), L.T("Applied when the game starts"), Choices.LocalShadowResolution, "graphics_local_shadow_resolution");
            IniCombo(SymbolRegular.Lightbulb24, L.T("Motion blur quality"), L.T("Applied when the game starts"), Choices.MotionBlurQuality, "graphics_motion_blur_quality");
            if (windows)
                IniSlider(SymbolRegular.Lightbulb24, L.T("Indirect lighting strength"), 0, 12, "graphics_gi_strength", fallback: 6);
            IniSlider(SymbolRegular.Lightbulb24, L.T("Reflection strength"), 0, 3, "graphics_ssr_intensity");
            IniSlider(SymbolRegular.Lightbulb24, L.T("Volumetric sunlight strength"), 0, 3, "graphics_volumetric_intensity");
            IniSlider(SymbolRegular.Lightbulb24, L.T("Lamp fog strength"), 0, 3, "graphics_point_fog_intensity");
            ComboRow(SymbolRegular.Lightbulb24, L.T("Lamp fog falloff"), L.T("Classic is the original lamp fog. Inverse-square gives a bright, tight glow at each flame that falls off fast, and costs more GPU time than classic. Needs Fog around lamps."),
                Choices.PointFogFalloff, () => Ini.Get("graphics_point_fog_falloff", "0"), v => Ini.Set("graphics_point_fog_falloff", v),
                changed: UpdateGlowSize);
            SliderRow(SymbolRegular.Lightbulb24, L.T("Lamp fog glow size"), L.T("Used by the inverse-square falloff"), 0.03, 0.2, 0.01,
                () => ParseDouble(Ini.Get("graphics_point_fog_glow_size", Fmt(0.08)), 0.08), v => Ini.Set("graphics_point_fog_glow_size", Fmt(v)));
            _glowSizeCard = (SettingRow)Body.Children[^1];
            UpdateGlowSize();
        }

        private readonly ToggleSwitch? _ui4k;
        private readonly AppButton? _ui4kButton, _ui4kRemove;
        private readonly TextBlock? _ui4kHint;
        private readonly ProgressBar? _ui4kBar;
        private CancellationTokenSource? _ui4kBuild;

        private void ShowUi4k(string? status = null)
        {
            if (_ui4k is not { } ui4k || _ui4kButton is not { } button || _ui4kRemove is not { } remove ||
                _ui4kHint is not { } hintBlock || _ui4kBar is not { } bar)
                return;
            var building = _ui4kBuild != null;
            button.Text = building ? L.T("Cancel") : UiUpscale.Ready ? L.T("Rebuild") : L.T("Build");
            remove.IsVisible = !building && (UiUpscale.Ready || Directory.Exists(UiUpscale.PackDir));
            bar.IsVisible = building;
            ui4k.IsChecked = UiUpscale.Ready && Ini.Get("ui_4k", "1") != "0";
            SetHint(hintBlock, status ?? (UiUpscale.Ready
                ? L.F($"Ready ({UiUpscale.PackBytes() / 1073741824.0:0.0} GB). Turn 4K menus off above to use the game's own")
                : L.T("Not built yet. Build makes them from your game files")));
        }

        private async Task BuildUi4kAsync()
        {
            if (_ui4kBar is not { } bar || _ui4kHint is not { } hintBlock) return;
            if (_ui4kBuild is { } running)
            {
                running.Cancel();
                return;
            }
            if (Ws.Game.Running)
            {
                Prompt.Tell(L.T("4K menus"), L.T("Close the game first: the scaling tool needs the GPU."));
                return;
            }
            _ui4kBuild = new CancellationTokenSource();
            ShowUi4k(L.T("Starting…"));
            var progress = new Progress<UiUpscale.Step>(step =>
            {
                bar.Value = step.Fraction;
                SetHint(hintBlock, step.Text);
            });
            try
            {
                await UiUpscale.BuildAsync(GameEnvironment.GameDir(S), progress, _ui4kBuild.Token, Ini.Get("ui_2k", "0") == "1");
                Ini.Set("ui_4k", "1");
                Ws.SaveSoon();
                Ws.Log(L.T("4K menus are ready: they show the next time the game starts"), LogLevel.Good);
            }
            catch (OperationCanceledException)
            {
                Ws.Log(L.T("4K menus: stopped. Build again to continue where it stopped"), LogLevel.Step);
            }
            catch (Exception e)
            {
                Ws.Log(L.F($"4K menus: {e.Message}"), LogLevel.Warn);
                Prompt.Tell(L.T("4K menus"), e.Message);
            }
            finally
            {
                _ui4kBuild.Dispose();
                _ui4kBuild = null;
                ShowUi4k();
            }
        }

        private void RemoveUi4k()
        {
            try
            {
                UiUpscale.Remove();
                Ini.Set("ui_4k", "0");
                Ws.SaveSoon();
            }
            catch (IOException e)
            {
                Prompt.Tell(L.T("4K menus"), e.Message);
            }
            ShowUi4k();
        }

        /// <summary>Fog strength 1 is "no fog": values within 0.005 of it are stored as exactly 1.</summary>
        public static double SnapToOne(double value) => Math.Abs(value - 1) < 0.005 ? 1 : value;

        private void IniSlider(SymbolRegular icon, string title, double min, double max, string key, Panel? into = null,
            double step = 0.05, double fallback = 1.0, bool snapToOne = false) =>
            SliderRow(icon, title, null, min, max, step, () => ParseDouble(Ini.Get(key, Fmt(fallback)), fallback), v => Ini.Set(key, Fmt(snapToOne ? SnapToOne(v) : v)), into: into);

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
