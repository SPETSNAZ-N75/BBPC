// SPDX-License-Identifier: GPL-3.0-or-later
namespace BloodborneLauncher.Views;

/// <summary>The console's stand-in for the progress window: the steps run in order, printed.</summary>
public static class WorkWindow
{
    public static void Run(string title, string text, IReadOnlyList<(string Text, Action Work)> steps, bool showSteps)
    {
        Console.Out.WriteLine(title);
        if (text.Length > 0) Console.Out.WriteLine(text);
        foreach (var (label, work) in steps)
        {
            if (showSteps) Console.Out.WriteLine(label);
            work();
        }
    }
}
