using System.Diagnostics;
using System.IO;
#if !AVALONIA
using System.Windows;
using System.Windows.Controls;
#endif

namespace BloodborneLauncher.Core
{
    /// <summary>
    /// 0.9.34 beta 8 renames the launcher from "Bloodborne Launcher.exe" to "Lantern Engine.exe".
    /// Packages still carry a small "Bloodborne Launcher.exe" forwarder (launcher\LanternForward):
    /// launchers before the rename update by that name and restart it, and it opens Lantern Engine.
    /// Once here: the launcher copied under its new name (when an old launcher updated only itself),
    /// shortcuts on the desktop, in the Start menu and on the taskbar pointed at the new name, and
    /// the old file deleted, so the folder holds only Lantern Engine.exe and Bloodborne.exe. A window
    /// says so while it works; the forwarder an update brings back is deleted quietly.
    /// </summary>
    public static class LegacyLauncherRename
    {
        private const long ForwarderMaxBytes = 1_000_000; // the forwarder is ~170 KB, the launcher ~75 MB

        /// <summary>Returns true when this process should end now (it started the renamed launcher).</summary>
        public static bool Run(string[] args)
        {
#if AVALONIA
            // Only Windows packages ever had the old name.
            if (!OperatingSystem.IsWindows()) return false;
#endif
            try
            {
                var self = Environment.ProcessPath;
                if (self == null) return false;
                var folder = Path.GetDirectoryName(self)!;
                var renamed = Path.Combine(folder, Updater.ExeName);
                var legacy = Updater.LegacyExeNames.Select(name => Path.Combine(folder, name)).Where(File.Exists).ToArray();
                var runningOld = Updater.LegacyExeNames.Contains(Path.GetFileName(self), StringComparer.OrdinalIgnoreCase);
                if (runningOld)
                {
                    // The full launcher under the old name (an old launcher updated only itself): it
                    // becomes BBPC-Config.exe, which finishes the job (this file is in use meanwhile).
                    Show(new() { ("Renaming the launcher to BBPC-Config.exe", () =>
                    {
                        if (!File.Exists(renamed) || new FileInfo(renamed).Length < ForwarderMaxBytes ||
                            File.GetLastWriteTimeUtc(renamed) < File.GetLastWriteTimeUtc(self))
                            Retry(() => File.Copy(self, renamed, overwrite: true));
                    }) });
                    if (!File.Exists(renamed)) return false;
                    Process.Start(new ProcessStartInfo(renamed, args) { UseShellExecute = false, WorkingDirectory = folder });
                    return true;
                }
                if (legacy.Length == 0) return false;
                var oldIsFull = legacy.Any(path => new FileInfo(path).Length > ForwarderMaxBytes);
                var shortcuts = legacy.SelectMany(Shortcuts.Pointing).Distinct(StringComparer.OrdinalIgnoreCase).ToList();
                var steps = new List<(string Text, Action Work)>();
#if AVALONIA
#pragma warning disable CA1416 // Windows only: Run returned at its start elsewhere
#endif
                if (shortcuts.Count > 0)
                    steps.Add(($"Pointing {shortcuts.Count} shortcut(s) at BBPC-Config.exe", () => Shortcuts.Retarget(shortcuts, renamed)));
#if AVALONIA
#pragma warning restore CA1416
#endif
                // The old launcher or the forwarder that started this one may still be closing.
                foreach (var path in legacy)
                    steps.Add(($"Removing old launcher {Path.GetFileName(path)}", () => Retry(() => File.Delete(path), attempts: 40)));
                if (oldIsFull || shortcuts.Count > 0)
                    Show(steps);
                else
                    _ = Task.Run(() => { try { steps[^1].Work(); } catch (Exception) { } });
            }
            catch (Exception)
            {
                // Never stop the launcher from starting.
            }
            return false;
        }

        private static void Retry(Action action, int attempts = 10)
        {
            for (var attempt = 1; ; attempt++)
            {
                try { action(); return; }
                catch (Exception e) when (attempt < attempts && e is IOException or UnauthorizedAccessException)
                {
                    Thread.Sleep(250);
                }
            }
        }

        private static void Show(List<(string Text, Action Work)> steps)
        {
#if AVALONIA
            Views.WorkWindow.Run("Updating to BBPC",
                "The launcher has a new name. Renaming files and fixing shortcuts; your game, saves, " +
                "settings and mods stay as they are. Don't close this window: it takes a few seconds.", steps, showSteps: true);
            return;
#else
            if (steps.Count == 0) return;
            var status = new TextBlock { Margin = new Thickness(0, 10, 0, 0), Opacity = 0.8 };
            var bar = new ProgressBar { Height = 6, Minimum = 0, Maximum = steps.Count, Margin = new Thickness(0, 12, 0, 0) };
            var window = new Window
            {
                Title = "BBPC",
                Width = 440,
                SizeToContent = SizeToContent.Height,
                ResizeMode = ResizeMode.NoResize,
                WindowStartupLocation = WindowStartupLocation.CenterScreen,
                WindowStyle = WindowStyle.ToolWindow,
                Topmost = true,
                Content = new StackPanel
                {
                    Margin = new Thickness(22),
                    Children =
                    {
                        new TextBlock { Text = "Updating to BBPC", FontSize = 16, FontWeight = FontWeights.SemiBold },
                        new TextBlock
                        {
                            Text = "The launcher has a new name. Renaming files and fixing shortcuts; your game, saves, " +
                                   "settings and mods stay as they are. Don't close this window: it takes a few seconds.",
                            TextWrapping = TextWrapping.Wrap,
                            Margin = new Thickness(0, 8, 0, 0),
                        },
                        status,
                        bar,
                    },
                },
            };
            window.Closing += (_, e) => e.Cancel = bar.Value < steps.Count; // only the work closes it
            window.Loaded += async (_, _) =>
            {
                for (var i = 0; i < steps.Count; ++i)
                {
                    status.Text = steps[i].Text + "…";
                    var work = steps[i].Work;
                    try { await Task.Run(work); } catch (Exception) { /* the next step still runs */ }
                    bar.Value = i + 1;
                }
                status.Text = "Done.";
                await Task.Delay(400);
                window.Close();
            };
            var mode = Application.Current.ShutdownMode;
            Application.Current.ShutdownMode = ShutdownMode.OnExplicitShutdown;
            window.ShowDialog();
            Application.Current.ShutdownMode = mode;
#endif
        }

        /// <summary>Shortcuts (.lnk) on the desktop, in the Start menu and pinned to the taskbar.</summary>
#if AVALONIA
        [System.Runtime.Versioning.SupportedOSPlatform("windows")]
#endif
        internal static class Shortcuts
        {
            private static IEnumerable<string> Folders()
            {
                yield return Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
                yield return Environment.GetFolderPath(Environment.SpecialFolder.CommonDesktopDirectory);
                yield return Environment.GetFolderPath(Environment.SpecialFolder.Programs);
                yield return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
                    "Microsoft", "Internet Explorer", "Quick Launch", "User Pinned", "TaskBar");
            }

            public static List<string> Pointing(string target)
            {
                var found = new List<string>();
                var wanted = Path.GetFullPath(target);
                foreach (var folder in Folders().Where(Directory.Exists))
                {
                    IEnumerable<string> links;
                    try { links = Directory.EnumerateFiles(folder, "*.lnk", SearchOption.AllDirectories).ToList(); }
                    catch (Exception) { continue; }
                    foreach (var link in links)
                    {
                        if (string.Equals(ShellLinks.TargetOf(link), wanted, StringComparison.OrdinalIgnoreCase))
                            found.Add(link);
                    }
                }
                return found;
            }

            public static void Retarget(List<string> links, string target)
            {
                foreach (var link in links)
                {
                    try
                    {
                        ShellLinks.Change(link, shortcut =>
                        {
                            shortcut.SetPath(target);
                            shortcut.SetWorkingDirectory(Path.GetDirectoryName(target) ?? "");
                            shortcut.SetIconLocation(target, 0);
                        });
                    }
                    catch (Exception) { }
                }
            }

            public static void Restyle(IEnumerable<string> links, string icon)
            {
                foreach (var link in links)
                {
                    try
                    {
                        if (ShellLinks.Read(link) is { IconIndex: 0 } current &&
                            string.Equals(current.IconPath, icon, StringComparison.OrdinalIgnoreCase)) continue;
                        ShellLinks.Change(link, shortcut => shortcut.SetIconLocation(icon, 0));
                    }
                    catch (Exception) { }
                }
            }
        }
    }
}
