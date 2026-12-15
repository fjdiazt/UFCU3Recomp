using System.Diagnostics;

namespace UFC3Launcher;

internal static class PluginLaunch
{
    // kPluginFailed in renderer_fail.h. A plugin failure never needs a shader rebuild.
    public static string? Rejection(int code, Dictionary<string,string> error) => code == 5
        ? error.GetValueOrDefault("what", "Plugin loading failed.") + "\nDisable the affected plugin in Settings > Plugins."
        : null;

    public static ProcessStartInfo Create(string exe, string cwd, PluginStore store, bool native) =>
        WithStartInfo(exe, cwd, store, native, psi => psi);

    public static Process Start(string exe, string cwd, PluginStore store, bool native) =>
        WithStartInfo(exe, cwd, store, native, psi =>
            Process.Start(psi) ?? throw new InvalidOperationException("ufc3.exe did not start"));

    internal static T WithStartInfo<T>(string exe, string cwd, PluginStore store, bool native,
                                       Func<ProcessStartInfo,T> start) => store.WithEnabled(paths =>
    {
        if (!native && paths.Count != 0)
            throw new InvalidOperationException("This build lacks native support. Disable plugins in Settings > Plugins.");
        var psi = new ProcessStartInfo(exe) { WorkingDirectory = cwd, UseShellExecute = false };
        if (native) psi.Environment["UFC3_LAUNCHER"] = "1";
        foreach (var path in paths) psi.ArgumentList.Add("--ufc3_mod_plugin=" + path);
        return start(psi);
    });
}
