namespace UFC3Launcher.Tabs;

internal sealed class PluginsSection(PluginStore store, Func<string,bool> confirm)
{
    readonly Label status = Ui.Text("");
    readonly FlowLayoutPanel rows = new()
    {
        AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink,
        FlowDirection = FlowDirection.TopDown, WrapContents = false, Margin = Padding.Empty
    };

    public void Attach(FlowLayoutPanel column)
    {
        column.Controls.Add(Ui.Head("Plugins"));
        column.Controls.Add(Ui.Text("Plugins run native code. Enable only plugins you trust."));
        var actions = new FlowLayoutPanel { AutoSize = true, WrapContents = false, Margin = Padding.Empty };
        actions.Controls.Add(Ui.AutoBtn("Install plugin ZIP…", (_, _) =>
        {
            using var dialog = new OpenFileDialog { Title = "Install plugin", Filter = "Plugin ZIP (*.zip)|*.zip" };
            if (dialog.ShowDialog(column) == DialogResult.OK) Install(dialog.FileName);
        }));
        actions.Controls.Add(Ui.AutoBtn("Open plugins folder", (_, _) =>
        {
            try { Ui.OpenFolder(Paths.Plugins); }
            catch (Exception ex) { status.Text = ex.Message; }
        }));
        column.Controls.Add(actions);
        column.Controls.Add(status);
        column.Controls.Add(rows);
    }

    public void Install(string path) => Change(() =>
    {
        var installed = store.Install(path, info =>
            confirm($"Replace {info.Id} with version {info.Version}? You will need to enable it again."));
        if (installed != null) status.Text = $"Installed {installed.Name}. Disabled until you enable it.";
    });

    void Change(Action update)
    {
        status.Text = "";
        try { update(); }
        catch (Exception ex) { status.Text = ex.Message; }
        RefreshRows();
    }

    public void RefreshRows()
    {
        rows.SuspendLayout();
        try
        {
            while (rows.Controls.Count > 0) rows.Controls[0].Dispose();
            var list = store.List();
            if (list.Count == 0) rows.Controls.Add(Ui.Text("No plugins installed."));
            foreach (var item in list) AddRow(item);
        }
        catch (Exception ex)
        {
            rows.Controls.Add(Ui.Text(ex.Message));
            var reset = Ui.AutoBtn("Reset plugin approvals", (_, _) =>
            {
                if (confirm("Disable all plugins and clear approvals?")) Change(store.ResetApprovals);
            });
            reset.Name = "reset";
            rows.Controls.Add(reset);
        }
        finally { rows.ResumeLayout(true); }
    }

    void AddRow(PluginRow item)
    {
        string label = $"{item.Name}  {item.Version}";
        var line = new FlowLayoutPanel { AutoSize = true, WrapContents = false, Margin = Padding.Empty };
        var toggle = new DarkCheck {
            Name = item.Id, Text = label, AutoSize = true, Checked = item.Enabled,
            Font = Theme.Body, ForeColor = Theme.Ink,
            Enabled = item.Enabled || item.Problem == null, UseMnemonic = false,
            Margin = new Padding(0,Theme.S(7),Theme.S(12),0)
        };
        toggle.CheckedChanged += (_, _) =>
        {
            bool focused = toggle.Focused;
            Change(() =>
            {
                if (store.SetEnabled(item.Id, toggle.Checked, info =>
                    confirm($"Enable {info.Name} {info.Version} ({info.Id})? Only allow native code you trust.")))
                    status.Text = "Changes apply on the next launch.";
            });
            if (focused) rows.Controls.Find(item.Id, true).OfType<DarkCheck>().FirstOrDefault()?.Focus();
        };
        var remove = Ui.AutoBtn("Remove", (_, _) =>
        {
            if (confirm($"Remove {item.Id} and all files in its plugin folder?")) Change(() => store.Remove(item.Id));
        });
        remove.Name = item.Id;
        line.Controls.Add(toggle);
        line.Controls.Add(remove);
        rows.Controls.Add(line);
        if (item.Problem != null) rows.Controls.Add(Ui.Text(item.Problem));
    }
}
