// SPDX-License-Identifier: GPL-3.0-or-later
using System.Text;
using BloodborneLauncher.Core;

namespace BloodborneLauncher;

/// <summary>
/// BBPC: starts the game with the settings BBPC-Config saved, without opening a window. The
/// Linux package's start binary, for Steam, desktop shortcuts and terminals. Everything it uses
/// (engine folder, launch method, engine options) comes from the configuration tool, so a start
/// here is the Play button without the window.
/// </summary>
internal static class Program
{
    private static int Main(string[] args)
    {
        if (args.Length > 0 && args[0] is "--help" or "-h" or "/?")
        {
            Console.WriteLine(
                "BBPC: starts Bloodborne with the settings saved in BBPC-Config, without a window.\n" +
                "\n" +
                "Usage: BBPC\n" +
                "\n" +
                "The engine folder, launch method and every engine option come from the configuration\n" +
                "tool (its settings and lantern.ini): change them there. The game's output is printed\n" +
                "here, its exit code is returned, and Ctrl+C stops the game.\n");
            return 0;
        }
        if (args.Length > 0 && args[0] is "--version" or "-v")
        {
            Console.WriteLine($"BBPC {Updater.CurrentLabel}");
            return 0;
        }

        Console.OutputEncoding = new UTF8Encoding(false);
        L.Initialize();

        var workspace = Workspace.Current;
        try
        {
            workspace.Initialise();
        }
        catch (Exception e)
        {
            Error("Could not read the settings: " + e.GetBaseException().Message);
            return 1;
        }

        using var exited = new ManualResetEventSlim();
        var stopped = 0;
        var code = -1;
        workspace.Game.Output += line => Console.Out.WriteLine(line);
        workspace.Game.Exited += exitCode => { code = exitCode; exited.Set(); };
        Console.CancelKeyPress += (_, e) =>
        {
            // The game's own close (SIGTERM, its 4 s watchdog) rather than a kill: StopAsync
            // does the same as the launcher's Stop button, cache and save included.
            e.Cancel = true;
            if (Interlocked.Exchange(ref stopped, 1) == 0)
                _ = workspace.Game.StopAsync();
        };

        var error = workspace.StartGame();
        if (error != null)
        {
            Error(error);
            return 1;
        }
        // The window saves these on a timer (safe_mode_next, section_stats, the saves folder):
        // with no window pumping it, they are written here at once.
        workspace.SaveNow();

        exited.Wait();
        workspace.SaveNow();
        return Volatile.Read(ref stopped) != 0 ? 130 : code;
    }

    private static void Error(string message) => Console.Error.WriteLine("BBPC: " + message);
}
