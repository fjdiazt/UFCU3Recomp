using Xunit;

namespace UFC3Launcher.Tests;

public class LaunchTests : PluginFixture
{
    [Fact]
    public void BrokenApprovalPathBlocksLaunch()
    {
        Store.Install(Pack("a"),false);
        Directory.CreateDirectory(Path.Combine(Plugins,".enabled.json"));
        Assert.Throws<InvalidDataException>(() => Store.ResolveEnabled());
        Assert.Throws<InvalidDataException>(() => Store.ResetApprovals());
    }

    [Fact]
    public void StagedReplacementKeepsItsId()
    {
        Store.Install(Pack("a"),false);
        Store.Install(Pack("b"),false);
        var a2 = Pack("a", Manifest("a").Replace("1.0.0","2.0.0"));
        var b2 = Pack("b", Manifest("b").Replace("1.0.0","2.0.0"));
        Store.Install(a2, info =>
        {
            Assert.Equal("a",info.Id);
            File.Copy(b2,a2,true);
            return true;
        });
        Assert.Equal("2.0.0",Store.List().First().Version);
        Assert.Equal("1.0.0",Store.List().Last().Version);
    }

    [Fact]
    public void LaunchPinsSelectionUntilStart()
    {
        var zip = Pack("a");
        Store.Install(zip,false);
        Store.SetEnabled("a",true);
        var selected = PluginLaunch.WithStartInfo("game",Root,Store,true,psi =>
        {
            Assert.Throws<IOException>(() => Store.Install(zip,true));
            return psi.ArgumentList.Single();
        });
        Assert.Equal("--ufc3_mod_plugin="+FileIn("a"),selected);
        Assert.Throws<InvalidOperationException>(() => NativeRenderer.RequireNative(false));
        NativeRenderer.RequireNative(true);
    }

    [Fact]
    public void RejectionExplainsRecovery()
    {
        var error = new Dictionary<string,string> { ["what"] = "bad.dll: invalid AI v2 interface" };
        Assert.Null(PluginLaunch.Rejection(0,error));
        Assert.Null(PluginLaunch.Rejection(NativeRenderer.DeviceFailedExitCode,error));
        Assert.Contains("bad.dll", PluginLaunch.Rejection(5,error));
        Assert.Contains("Settings", PluginLaunch.Rejection(5,new()));
    }

    [Fact]
    public void ZipToArgv()
    {
        var script = Path.Combine(Root,"echo.ps1");
        File.WriteAllText(script, "[Console]::OutputEncoding=[Text.Encoding]::UTF8; ConvertTo-Json -Compress -InputObject $args");
        string[] Echo()
        {
            var psi = PluginLaunch.Create("powershell.exe",Root,Store,true);
            psi.ArgumentList.Insert(0,script);
            psi.ArgumentList.Insert(0,"-File");
            psi.ArgumentList.Insert(0,"-NoProfile");
            psi.RedirectStandardOutput = true;
            psi.StandardOutputEncoding = System.Text.Encoding.UTF8;
            psi.CreateNoWindow = true;
            using var process = System.Diagnostics.Process.Start(psi)!;
            var text = process.StandardOutput.ReadToEnd();
            process.WaitForExit();
            Assert.Equal(0,process.ExitCode);
            return System.Text.Json.JsonSerializer.Deserialize<string[]>(text)!;
        }
        foreach (string id in new[] { "b", "a" })
        {
            Store.Install(Pack(id),false);
            Store.SetEnabled(id,true);
        }
        Assert.Equal(new[] { "--ufc3_mod_plugin="+FileIn("a"), "--ufc3_mod_plugin="+FileIn("b") }, Echo());
        Store.SetEnabled("b",false);
        Assert.Equal(new[] { "--ufc3_mod_plugin="+FileIn("a") }, Echo());
    }

    [Fact]
    public void BothLaunchPaths()
    {
        Store.Install(Pack("b"),false);
        Store.Install(Pack("a"),false);
        var basic = PluginLaunch.Create("game",Root,Store,false);
        Assert.Empty(basic.ArgumentList);
        Store.SetEnabled("b",true);
        Store.SetEnabled("a",true);
        var psi = PluginLaunch.Create("game",Root,Store,true);
        Assert.False(psi.UseShellExecute);
        Assert.Equal(Root,psi.WorkingDirectory);
        Assert.Equal(new[] { "--ufc3_mod_plugin="+FileIn("a"), "--ufc3_mod_plugin="+FileIn("b") }, psi.ArgumentList.ToArray());
        Assert.Equal("1",psi.Environment["UFC3_LAUNCHER"]);
        Assert.Empty(psi.Arguments);
        Assert.Throws<InvalidOperationException>(() => PluginLaunch.Create("game",Root,Store,false));
    }

    [Fact]
    public void ExplicitConsentOnly()
    {
        var pack = Pack("a",Manifest("a","ai-v2"));
        Store.Install(pack,false);
        Store.Install(Pack("b",Manifest("b","ai-v2")),false);
        Assert.Empty(Store.ResolveEnabled());
        Store.SetEnabled("a",true);
        Assert.Throws<InvalidOperationException>(() => Store.SetEnabled("b", true));
        Assert.Single(Store.ResolveEnabled());
        Store.Install(pack,true);
        Assert.Empty(Store.ResolveEnabled());
        Store.SetEnabled("b",true);
        Store.Remove("b");
        Assert.Empty(Store.ResolveEnabled());
    }

    [Fact]
    public void ApprovalTracksBytes()
    {
        Store.Install(Pack("a"),false);
        Store.SetEnabled("a",true);
        File.WriteAllText(FileIn("a","data/info"),"changed");
        Assert.Throws<InvalidDataException>(() => Store.ResolveEnabled());
        Assert.NotNull(Store.List().Single().Problem);
        Store.SetEnabled("a",false);
        File.Delete(FileIn("a"));
        Assert.Empty(Store.ResolveEnabled());
    }

    [Fact]
    public void RetryIsFresh()
    {
        Store.Install(Pack("a"),false);
        Store.SetEnabled("a", true);
        Assert.Single(PluginLaunch.Create("game",Root,Store,true).ArgumentList);
        Directory.Move(Path.Combine(Plugins,"a"),Path.Combine(Root,"moved"));
        Assert.Throws<InvalidDataException>(() => PluginLaunch.Create("game",Root,Store,true));
        Assert.True(Store.List().Single().Enabled);
        Store.SetEnabled("a",false);
        Assert.Empty(PluginLaunch.Create("game",Root,Store,true).ArgumentList);
    }

    [Fact]
    public void LockedApprovalsRollBackReplacement()
    {
        Store.Install(Pack("a"),false);
        Store.SetEnabled("a",true);
        using (File.Open(Path.Combine(Plugins,".enabled.json"),FileMode.Open,FileAccess.Read,FileShare.Read))
            Assert.Throws<UnauthorizedAccessException>(() => Store.Install(Pack("a",Manifest("a").Replace("1.0.0","2.0.0")),true));
        Assert.Equal("1.0.0",Store.List().Single().Version);
        Assert.Single(Store.ResolveEnabled());
    }
}
