using System.Runtime.ExceptionServices;
using UFC3Launcher.Tabs;
using Xunit;

namespace UFC3Launcher.Tests;

public class SettingsTests : PluginFixture
{
    [Fact]
    public void RefreshDoesNotApprove()
    {
        Exception? failure = null;
        var thread = new Thread(() =>
        {
            try { ExerciseSettings(); }
            catch (Exception ex) { failure = ex; }
        });
        thread.SetApartmentState(ApartmentState.STA);
        thread.Start();
        thread.Join();
        if (failure != null) ExceptionDispatchInfo.Capture(failure).Throw();
    }

    void ExerciseSettings()
    {
        Theme.Init(100);
        using var column = Ui.Column();
        bool consent = true;
        Action? duringPrompt = null;
        var section = new PluginsSection(Store, _ => { duringPrompt?.Invoke(); return consent; });
        section.Attach(column);
        string toml = Path.Combine(Root,"ufc3.toml");
        File.WriteAllText(toml,"unchanged");
        var mods = Directory.CreateDirectory(Path.Combine(Root,"mods"));
        section.Install(Pack("a"));
        section.Install(Pack("b"));
        section.RefreshRows();
        section.RefreshRows();
        Assert.Empty(Store.ResolveEnabled());
        T ActionFor<T>(string id) where T : Control =>
            column.Controls.Find(id,true).OfType<T>().Single();

        // A different package cannot inherit consent while a prompt is open.
        duringPrompt = () => File.WriteAllText(FileIn("a"),"different build");
        ActionFor<DarkCheck>("a").Checked = true;
        Assert.Empty(Store.ResolveEnabled());
        var replaceA = Pack("a");
        var replaceB = Pack("b", Manifest("b").Replace("1.0.0","2.0.0"));
        duringPrompt = () => File.Copy(replaceB,replaceA,true);
        section.Install(replaceA);
        Assert.Equal("1.0.0",Store.List().Single(r=>r.Id=="b").Version);
        duringPrompt = null;
        ActionFor<DarkCheck>("a").Checked = true;
        ActionFor<DarkCheck>("b").Checked = true;
        Assert.Equal(2, Store.ResolveEnabled().Count);
        consent = false;
        section.Install(Pack("a"));
        Assert.Equal(2, Store.ResolveEnabled().Count);
        consent = true;
        File.Delete(FileIn("a"));
        section.RefreshRows();
        ActionFor<DarkCheck>("a").Checked = false;
        Assert.Single(Store.ResolveEnabled());
        ActionFor<Button>("b").PerformClick();
        Assert.Empty(Store.ResolveEnabled());
        Assert.False(File.Exists(FileIn("b")));
        File.WriteAllText(Path.Combine(Plugins,".enabled.json"),"bad");
        section.RefreshRows();
        ActionFor<Button>("reset").PerformClick();
        Assert.Empty(Store.ResolveEnabled());
        Assert.Equal("unchanged", File.ReadAllText(toml));
        Assert.Empty(mods.GetFiles());
    }
}
