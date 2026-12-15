using System.Security.Cryptography;
using System.Text;
using System.Text.Json;

namespace UFC3Launcher;

internal record PluginRow(string Id, string Name, string Version, bool Enabled, string? Problem);

internal sealed class PluginStore(string root, Func<bool> gameRunning)
{
    public static PluginStore Local => new(Paths.Plugins, Updater.GameRunning);
    readonly string folder = Path.GetFullPath(root);

    static void NoLink(string path)
    {
        if ((File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0)
            throw new InvalidDataException("Plugin links are not supported.");
    }

    string DirectoryFor(string id)
    {
        if (!PluginPackage.ValidId(id)) throw new InvalidDataException("Invalid plugin ID.");
        return Path.Combine(folder, id);
    }

    static IEnumerable<string> Files(string dir)
    {
        NoLink(dir);
        foreach (var path in Directory.EnumerateFileSystemEntries(dir))
        {
            NoLink(path);
            if (Directory.Exists(path))
            {
                foreach (var nested in Files(path)) yield return nested;
            }
            else yield return path;
        }
    }

    static PluginManifest Read(string dir, string id)
    {
        NoLink(dir);
        var path = Path.Combine(dir, "plugin.json");
        NoLink(path);
        using var stream = File.OpenRead(path);
        var manifest = PluginPackage.ReadManifest(stream);
        if (manifest.Id != id) throw new InvalidDataException("Plugin ID does not match directory.");
        return manifest;
    }

    void RequireStopped()
    {
        if (gameRunning()) throw new InvalidOperationException("Close the game before changing plugin files.");
    }

    FileStream Lock()
    {
        Directory.CreateDirectory(folder);
        NoLink(folder);
        var path = Path.Combine(folder, ".lock");
        if (File.Exists(path)) NoLink(path);
        return new FileStream(path, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None);
    }

    string Scratch() => Path.Combine(folder, "." + Guid.NewGuid().ToString("N"));

    public PluginManifest Install(string zipPath, bool replace) =>
        Install(zipPath, info => replace ? true : throw new IOException($"Plugin {info.Id} already installed."))!;

    public PluginManifest? Install(string zipPath, Func<PluginManifest,bool> confirmReplacement)
    {
        using var guard = Lock();
        RequireStopped();
        string stage = Scratch(), backup = Scratch();
        Directory.CreateDirectory(stage);
        try
        {
            var manifest = PluginPackage.Read(zipPath, stage);
            string id = manifest.Id, target = DirectoryFor(id);
            var check = Read(stage, id);
            if (!File.Exists(Path.Combine(stage, check.Entry))) throw new InvalidDataException("Missing staged DLL.");
            bool exists = Directory.Exists(target);
            if (exists)
            {
                Read(target, id);
                if (!confirmReplacement(manifest)) return null;
                RequireStopped();
                _ = Files(target).Count();
                Directory.Move(target, backup);
            }
            try
            {
                Directory.Move(stage, target);
                Forget(id);
            }
            catch
            {
                if (Directory.Exists(target)) Directory.Move(target, stage);
                if (exists) Directory.Move(backup, target);
                throw;
            }
            if (exists) Directory.Delete(backup, true);
            return manifest;
        }
        finally
        {
            if (Directory.Exists(stage)) Directory.Delete(stage, true);
        }
    }

    public void Remove(string id)
    {
        using var guard = Lock();
        RequireStopped();
        string target = DirectoryFor(id);
        Read(target, id);
        _ = Files(target).Count();
        var backup = Scratch();
        Directory.Move(target, backup);
        try { Forget(id); }
        catch { Directory.Move(backup, target); throw; }
        Directory.Delete(backup, true);
    }

    string Approvals => Path.Combine(folder, ".enabled.json");

    bool HasApprovals()
    {
        FileAttributes attributes;
        try { attributes = File.GetAttributes(Approvals); }
        catch (FileNotFoundException) { return false; }
        if ((attributes & (FileAttributes.Directory | FileAttributes.ReparsePoint)) != 0)
            throw new InvalidDataException("Move the unexpected .enabled.json directory or link out of the plugins folder.");
        return true;
    }

    Dictionary<string,string> Enabled()
    {
        if (!HasApprovals()) return new();
        try
        {
            using var stream = File.OpenRead(Approvals);
            var enabled = JsonSerializer.Deserialize<Dictionary<string,string>>(stream);
            if (enabled == null || enabled.Values.Any(string.IsNullOrEmpty) || enabled.Keys.Any(id => !PluginPackage.ValidId(id))) throw new JsonException();
            return enabled;
        }
        catch (JsonException e) { throw new InvalidDataException("Invalid plugin approvals. Reset in Settings.", e); }
    }

    void Save(Dictionary<string,string> enabled)
    {
        string tmp = Scratch();
        try
        {
            File.WriteAllBytes(tmp, JsonSerializer.SerializeToUtf8Bytes(enabled));
            File.Move(tmp, Approvals, true);
        }
        finally { File.Delete(tmp); }
    }

    void Forget(string id)
    {
        var enabled = Enabled();
        if (enabled.Remove(id)) Save(enabled);
    }

    public void ResetApprovals()
    {
        using var guard = Lock();
        if (HasApprovals()) Save(new());
    }

    // Length-prefix both names and contents so different file boundaries cannot alias.
    static string Digest(string dir)
    {
        using var hash = SHA256.Create();
        using var sink = new CryptoStream(Stream.Null,hash,CryptoStreamMode.Write);
        using var writer = new BinaryWriter(sink,Encoding.UTF8,true);
        long total = 0;
        var paths = Files(dir).Take(PluginPackage.MaxFiles + 1).Order(StringComparer.Ordinal).ToArray();
        if (paths.Length > PluginPackage.MaxFiles) throw new InvalidDataException("Too many plugin files.");
        foreach (var path in paths)
        {
            using var file = File.OpenRead(path);
            if (file.Length > PluginPackage.MaxBytes - total) throw new InvalidDataException("Plugin too large.");
            total += file.Length;
            var name = Encoding.UTF8.GetBytes(Path.GetRelativePath(dir,path));
            writer.Write(name.Length);
            writer.Write(name);
            writer.Write(file.Length);
            file.CopyTo(sink);
        }
        sink.FlushFinalBlock();
        return Convert.ToHexString(hash.Hash!);
    }

    (PluginManifest Info, string Path) Check(string id, string? approval)
    {
        var dir = DirectoryFor(id);
        var info = Read(dir,id);
        string path = System.IO.Path.Combine(dir,info.Entry);
        NoLink(path);
        if (!File.Exists(path)) throw new InvalidDataException("Missing entry DLL.");
        if (approval != null && approval != Digest(dir))
            throw new InvalidDataException("Package changed. Disable and review before enabling again.");
        return (info,path);
    }

    public IReadOnlyList<PluginRow> List()
    {
        if (!Directory.Exists(folder)) return [];
        using var guard = Lock();
        var enabled = Enabled();
        var ids = Directory.EnumerateDirectories(folder).Select(p => Path.GetFileName(p))
            .Where(PluginPackage.ValidId).Union(enabled.Keys).Order(StringComparer.Ordinal);
        var rows = new List<PluginRow>();
        foreach (string id in ids)
        {
            bool active = enabled.TryGetValue(id,out var digest);
            try
            {
                var (info, _) = Check(id,digest);
                rows.Add(new(id,info.Name,info.Version,active,null));
            }
            catch (Exception ex) when (ex is IOException or InvalidDataException or UnauthorizedAccessException)
            {
                rows.Add(new(id,id,"",active,ex.Message));
            }
        }
        return rows;
    }

    public bool SetEnabled(string id, bool enabled, Func<PluginManifest,bool>? confirm = null)
    {
        using var guard = Lock();
        if (!enabled) { Forget(id); return true; }
        var selection = Enabled();
        selection[id] = Digest(DirectoryFor(id));
        // Bind the prompt to the installed bytes and reject changes during confirmation.
        if (confirm != null && !confirm(Check(id, selection[id]).Info)) return false;
        Resolve(selection);
        Save(selection);
        return true;
    }

    public IReadOnlyList<string> ResolveEnabled() => WithEnabled(paths => paths);

    // Serialize package changes with process creation. Once started, GameRunning blocks swaps.
    public T WithEnabled<T>(Func<IReadOnlyList<string>,T> start)
    {
        if (!Directory.Exists(folder)) return start([]);
        using var guard = Lock();
        return start(Resolve(Enabled()));
    }

    List<string> Resolve(Dictionary<string,string> selection)
    {
        var paths = new List<string>();
        string? ai = null;
        foreach (var (id,digest) in selection.OrderBy(pair => pair.Key,StringComparer.Ordinal))
        {
            try
            {
                var (info,path) = Check(id,digest);
                if (info.Apis.Contains("ai-v2"))
                {
                    if (ai != null) throw new InvalidOperationException($"Only one AI plugin allowed. Disable {ai} or {id}.");
                    ai = id;
                }
                paths.Add(path);
            }
            catch (Exception e) when (e is IOException or InvalidDataException or UnauthorizedAccessException)
            {
                throw new InvalidDataException($"Disable {id} in Settings > Plugins. {e.Message}", e);
            }
        }
        return paths;
    }
}
