// SPDX-License-Identifier: GPL-3.0-or-later
using BloodborneLauncher.Core;

namespace BloodborneLauncher.Views;

/// <summary>The console's trophy notice: BBPC has no windows, so an unlock is one line.</summary>
public static class TrophyToast
{
    public static void Announce(Trophy trophy) =>
        Console.Out.WriteLine($"Trophy unlocked: {trophy.Name} ({Trophy.GradeName(trophy.Grade)})");
}
