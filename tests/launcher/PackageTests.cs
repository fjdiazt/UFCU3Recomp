using System.IO.Compression;
using Xunit;

namespace UFC3Launcher.Tests;

public abstract class PluginFixture : IDisposable
{
    protected readonly string Root = Directory.CreateTempSubdirectory("plugins ü,;= ").FullName;
    protected string Plugins => Path.Combine(Root, "plugins");
    protected bool Running;
    private protected PluginStore Store => new(Plugins, () => Running);
    protected string FileIn(string id, string file = "cheats.dll") => Path.Combine(Plugins, id, file);

    protected static string Manifest(string id, string api = "controls-v1") =>
        $$"""{"schema":1,"id":"{{id}}","name":"F4 Cheats","version":"1.0.0","entry":"cheats.dll","apis":["{{api}}"]}""";

    protected string Pack(string id, string? json = null, string extra = "data/info", string entry = "cheats.dll",
                        string manifest = "plugin.json", int attributes = 0)
    {
        var file = Path.Combine(Root, Guid.NewGuid() + ".zip");
        using var zip = ZipFile.Open(file, ZipArchiveMode.Create);
        void Add(string path, string text, int attr = 0)
        {
            var item = zip.CreateEntry(path);
            item.ExternalAttributes = attr;
            using var writer = new StreamWriter(item.Open());
            writer.Write(text);
        }
        Add(manifest, json ?? Manifest(id));
        Add(entry, "inert");
        Add(extra, "helper", attributes);
        return file;
    }

    public void Dispose() => Directory.Delete(Root, true);
}

public class PackageTests : PluginFixture
{
    [Fact]
    public void LimitExpandedPackage()
    {
        var pack = Pack("big");
        using (var zip = ZipFile.Open(pack, ZipArchiveMode.Update))
        {
            using var stream = zip.CreateEntry("payload").Open();
            var bytes = new byte[1024*1024];
            for (int i = 0; i < 128; i++) stream.Write(bytes);
        }
        Assert.Throws<InvalidDataException>(() => Store.Install(pack,false));
        Assert.False(Directory.Exists(Path.Combine(Plugins,"big")));
    }

    [Fact]
    public void InstallIsContained()
    {
        var pack = Pack("studio.cheats");
        Assert.Equal("studio.cheats", PluginPackage.Inspect(pack).Id);
        Store.Install(pack, false);
        Assert.Equal("inert", File.ReadAllText(FileIn("studio.cheats")));
        foreach (var bad in new[] { "../outside", @"..\outside", "C:/x", @"\\server\x", "x:y", "con.txt",
                     "a./b", "bad ", "CHEATS.dll", "cheats.dll/x", "plugin.json", "a//b" })
            Assert.Throws<InvalidDataException>(() => Store.Install(Pack("evil", extra:bad), false));
        Assert.Throws<InvalidDataException>(() => Store.Install(Pack("evil", attributes:0x400), false));
        Assert.Throws<InvalidDataException>(() => Store.Install(Pack("evil", attributes:unchecked((int)0xa0000000)), false));
        Assert.False(File.Exists(Path.Combine(Plugins, "outside")));
        Assert.Single(Directory.GetDirectories(Plugins));
    }

    [Fact]
    public void InvalidZipLeavesOldVersion()
    {
        var pack = Pack("a");
        Store.Install(pack, false);
        File.WriteAllText(FileIn("a"), "old");
        var good = Manifest("a");
        foreach (var bad in new[]{ "{}", Manifest("../bad"), Manifest("con"), Manifest("a","ai-v1"),
                     good.Replace("1,", "2,"), good.Replace("1,", "1,\"schema\":1,"),
                     good.Replace("controls-v1", "controls-v1\",\"controls-v1"), new string(' ',65537) })
            Assert.Throws<InvalidDataException>(() => Store.Install(Pack("a", bad), true));
        Assert.Throws<InvalidDataException>(() => Store.Install(Pack("a", manifest:"nested/plugin.json"),true));
        Assert.Throws<InvalidDataException>(() => Store.Install(Pack("a", entry:"other.dll"),true));
        Assert.Throws<IOException>(() => Store.Install(pack,false));
        Running = true;
        Assert.Throws<InvalidOperationException>(() => Store.Install(pack,true));
        Assert.Throws<InvalidOperationException>(() => Store.Remove("a"));
        Assert.Equal("old", File.ReadAllText(FileIn("a")));
        Running = false;
        Store.Install(pack,true);
        Assert.Equal("inert", File.ReadAllText(FileIn("a")));
    }

    [Fact]
    public void RemovePreservesSiblings()
    {
        var mods = Directory.CreateDirectory(Path.Combine(Root,"mods")).FullName;
        File.WriteAllText(Path.Combine(mods,"marker"), "ok");
        Store.Install(Pack("a"), false);
        Store.Install(Pack("b"), false);
        Assert.Throws<InvalidDataException>(() => Store.Remove("../mods"));
        Store.Remove("a");
        Assert.False(File.Exists(FileIn("a")));
        Assert.True(File.Exists(FileIn("b")));
        Assert.Equal("ok",File.ReadAllText(Path.Combine(mods,"marker")));
    }
}
