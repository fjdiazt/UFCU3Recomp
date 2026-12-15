using System.IO.Compression;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;

namespace UFC3Launcher;

internal record PluginManifest(int Schema, string Id, string Name, string Version, string Entry, string[] Apis);

internal static class PluginPackage
{
    const int ManifestLimit = 64 * 1024;
    internal const int MaxFiles = 512;
    internal const long MaxBytes = 128L * 1024 * 1024;
    static readonly JsonSerializerOptions Json = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow
    };

    static bool SafeName(string part) =>
        part.Length is > 0 and <= 255 && !part.EndsWith('.') && !part.EndsWith(' ') &&
        part.IndexOfAny(Path.GetInvalidFileNameChars()) < 0 &&
        !Regex.IsMatch(part.Split('.')[0].TrimEnd(), @"\A(CON|PRN|AUX|NUL|COM[0-9¹²³]|LPT[0-9¹²³]|CONIN\$|CONOUT\$)\z",
                       RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);

    internal static bool ValidId(string? id) => id is { Length: > 0 and <= 64 } &&
        Regex.IsMatch(id, @"\A[a-z0-9]+(?:[.-][a-z0-9]+)*\z") && SafeName(id);

    internal static PluginManifest ReadManifest(Stream stream)
    {
        using var data = new MemoryStream();
        Copy(stream, data, ManifestLimit);
        try
        {
            using var json = JsonDocument.Parse(data.ToArray());
            var obj = json.RootElement;
            if (obj.ValueKind != JsonValueKind.Object || obj.EnumerateObject().Count() != 6 ||
                obj.EnumerateObject().Select(p => p.Name).Distinct().Count() != 6)
                throw new InvalidDataException("Expected six unique fields in plugin.json.");
            var m = obj.Deserialize<PluginManifest>(Json);
            if (m == null || m.Schema != 1 || !ValidId(m.Id) || string.IsNullOrWhiteSpace(m.Name) ||
                string.IsNullOrWhiteSpace(m.Version) || string.IsNullOrEmpty(m.Entry) || !SafeName(m.Entry) ||
                Path.GetExtension(m.Entry) != ".dll" || m.Apis is not { Length: > 0 } ||
                m.Apis.Any(a => a is not ("controls-v1" or "ai-v2")) || m.Apis.Distinct().Count() != m.Apis.Length)
                throw new InvalidDataException("Unsupported plugin.json. Check ID, version, entry DLL and APIs.");
            return m;
        }
        catch (JsonException e) { throw new InvalidDataException("Invalid plugin.json.", e); }
    }

    static long Copy(Stream src, Stream dst, long limit)
    {
        var buffer = new byte[32768];
        long n = 0;
        int count;
        while ((count = src.Read(buffer)) != 0)
        {
            n += count;
            if (n > limit) throw new InvalidDataException("Plugin exceeds size limit.");
            dst.Write(buffer, 0, count);
        }
        return n;
    }

    public static PluginManifest Inspect(string zipPath) => Read(zipPath, null);
    internal static PluginManifest Read(string zipPath, string? stage)
    {
        using var zip = ZipFile.OpenRead(zipPath);
        if (zip.Entries.Count > MaxFiles) throw new InvalidDataException("Too many ZIP entries.");
        var files = new Dictionary<string, ZipArchiveEntry>(StringComparer.OrdinalIgnoreCase);
        var dirs = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        long total = 0;
        foreach (var item in zip.Entries)
        {
            var key = item.FullName.Replace('\\','/');
            bool dir = key.EndsWith('/');
            if (dir) key = key[..^1];
            var parts = key.Split('/');
            if (parts.Any(p => !SafeName(p)) || !seen.Add(key) ||
                (item.ExternalAttributes & 0x400) != 0 || ((item.ExternalAttributes >> 16) & 0xf000) == 0xa000 ||
                item.Length < 0 || item.Length > MaxBytes - total || (dir && item.Length != 0))
                throw new InvalidDataException($"Unsafe or duplicate ZIP entry: {key}");
            total += item.Length;
            for (int i = key.IndexOf('/'); i >= 0; i = key.IndexOf('/', i+1)) dirs.Add(key[..i]);
            if (dir) dirs.Add(key);
            else files.Add(key, item);
        }
        if (files.Keys.Any(dirs.Contains) || !files.TryGetValue("plugin.json", out var entry) ||
            entry.FullName != "plugin.json" || entry.Length > ManifestLimit)
            throw new InvalidDataException("Expected root plugin.json and distinct file paths.");
        PluginManifest manifest;
        using (var input = entry.Open()) manifest = ReadManifest(input);
        if (!files.TryGetValue(manifest.Entry, out var dll) || dll.FullName != manifest.Entry)
            throw new InvalidDataException("Entry DLL missing from ZIP root.");
        if (stage == null) return manifest;
        foreach (var (key, item) in files)
        {
            var path = Path.Combine(stage,key);
            Directory.CreateDirectory(Path.GetDirectoryName(path)!);
            using var input = item.Open();
            using var output = new FileStream(path, FileMode.CreateNew, FileAccess.Write);
            if (Copy(input,output,item.Length) != item.Length) throw new InvalidDataException("Truncated ZIP entry.");
        }
        return manifest;
    }
}
