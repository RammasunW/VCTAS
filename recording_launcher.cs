using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;

[assembly: System.Runtime.Versioning.TargetFramework(".NETFramework,Version=v4.8")]

internal sealed class Recording
{
    public string MoviePath { get; private set; }
    public string Folder { get { return Path.GetDirectoryName(MoviePath); } }
    public string FileName { get { return Path.GetFileName(MoviePath); } }
    public bool IsAlternate { get { return FileName == "branch.vctas"; } }
    public string Name { get; private set; }
    public int Frames { get; private set; }
    public long MovieBytes { get; private set; }
    public DateTime Modified { get; private set; }
    public bool HasClock { get; private set; }
    public bool CanRetake { get; private set; }
    public bool HideFade { get; private set; }
    public string GameVersion { get; private set; }
    public bool IsIntl { get { return GameVersion == "INTL 1.0"; } }

    private string NamePath { get { return Path.ChangeExtension(MoviePath, ".name.txt"); } }
    private string NotesPath { get { return Path.ChangeExtension(MoviePath, ".notes.txt"); } }

    private static string DetectManifestVersion(string manifestPath)
    {
        try
        {
            var info = new JavaScriptSerializer().Deserialize<Dictionary<string, object>>(File.ReadAllText(manifestPath));
            object ver;
            if (info != null && info.TryGetValue("GameVersion", out ver) && ver is string && !String.IsNullOrWhiteSpace((string)ver))
                return (string)ver;
            object files;
            var gameFiles = info != null && info.TryGetValue("GameFiles", out files) ? files as Dictionary<string, object> : null;
            object exeHash;
            if (gameFiles != null && gameFiles.TryGetValue("gta-vc.exe", out exeHash) && exeHash is string)
            {
                string hash = (string)exeHash;
                if (String.Equals(hash, "04E4DB72629EAA786FDD182AC224F4FD6D68806F5F4FE5C1FB5F756DC4DA11D7", StringComparison.OrdinalIgnoreCase) ||
                    String.Equals(hash, "80F9E0D9C0E4925D63F25FE07382A2AAC508E804E0C96F9051459B2103CCD27A", StringComparison.OrdinalIgnoreCase))
                    return "INTL 1.0";
                if (String.Equals(hash, "D3415027499D15589A33FEF4ACDE90B940D17FD6D47A5B617D791CC361E5AAF8", StringComparison.OrdinalIgnoreCase) ||
                    String.Equals(hash, "969114CCD4BF08D23E1D45608F4AA12ED850C450D55754B8F6E986F48924B122", StringComparison.OrdinalIgnoreCase))
                    return "JP 2004";
            }
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
        catch (ArgumentException) { }
        catch (InvalidOperationException) { }
        return "Unknown";
    }

    public static IEnumerable<Recording> ReadFolder(string folder)
    {
        var recordings = new List<Recording>();
        foreach (var required in new[] { "manifest.json", "movie-configuration.json", "checkpoint.v1", @"savestates\slot01.sast" })
            if (!File.Exists(Path.Combine(folder, required)))
                return recordings;

        foreach (var file in new[] { "movie.vctas", "branch.vctas" })
        {
            string path = Path.Combine(folder, file);
            if (!File.Exists(path))
                continue;
            try
            {
                using (var reader = new BinaryReader(File.Open(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)))
                {
                    // Read only the VCTAS001 header. The controller verifies the full movie on launch.
                    if (Encoding.ASCII.GetString(reader.ReadBytes(8)) != "VCTAS001")
                        continue;
                    reader.BaseStream.Seek(3 * 32, SeekOrigin.Current); // Executable, configuration and snapshot hashes.
                    ulong schema = reader.ReadUInt64() & ~0x00070000UL;
                    reader.ReadUInt64(); // Rerecord count.
                    ulong frames = reader.ReadUInt64();
                    if (frames == 0 || frames > 100000 || schema < 0x4A500001 || schema > 0x4A500005)
                        continue;
                    var recording = new Recording {
                        MoviePath = path, Frames = (int)frames, MovieBytes = reader.BaseStream.Length,
                        Modified = File.GetLastWriteTime(path),
                        HasClock = schema >= 0x4A500003, CanRetake = schema >= 0x4A500004,
                        HideFade = File.Exists(Path.Combine(folder, "preview-without-fade.v1")),
                        GameVersion = DetectManifestVersion(Path.Combine(folder, "manifest.json"))
                    };
                    var folderName = new DirectoryInfo(folder).Name;
                    Guid runId;
                    if (folderName.StartsWith("jp-", StringComparison.OrdinalIgnoreCase) &&
                        Guid.TryParseExact(folderName.Substring(3), "N", out runId))
                        recording.Name = "JP " + folderName.Substring(3, 8);
                    else if (folderName.StartsWith("intl-", StringComparison.OrdinalIgnoreCase) &&
                        Guid.TryParseExact(folderName.Substring(5), "N", out runId))
                        recording.Name = "INTL " + folderName.Substring(5, 8);
                    else
                        recording.Name = folderName;
                    if (File.Exists(recording.NamePath))
                    {
                        var name = File.ReadLines(recording.NamePath).FirstOrDefault();
                        if (!String.IsNullOrWhiteSpace(name))
                            recording.Name = name;
                    }
                    else
                    {
                        try
                        {
                            var info = new JavaScriptSerializer().Deserialize<Dictionary<string, object>>(
                                File.ReadAllText(Path.Combine(folder, "manifest.json")));
                            object recName;
                            if (info != null && info.TryGetValue("RecordingName", out recName) &&
                                recName is string && !String.IsNullOrWhiteSpace((string)recName))
                                recording.Name = (string)recName;
                        }
                        catch (IOException) { }
                        catch (ArgumentException) { }
                    }
                    recordings.Add(recording);
                }
            }
            catch (IOException) { } // The next refresh can pick up an export still being published or moved.
            catch (UnauthorizedAccessException) { }
        }
        return recordings;
    }

    public void Rename(string name)
    {
        WriteText(NamePath, name + Environment.NewLine);
        Name = name;
    }

    public string ReadNotes()
    {
        return File.Exists(NotesPath) ? File.ReadAllText(NotesPath, Encoding.UTF8) : "";
    }

    public void SaveNotes(string notes)
    {
        WriteText(NotesPath, notes);
    }

    private static void WriteText(string path, string content)
    {
        string temporary = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            File.WriteAllText(temporary, content, new UTF8Encoding(false));
            if (File.Exists(path))
                File.Replace(temporary, path, null);
            else
                File.Move(temporary, path);
        }
        finally
        {
            if (File.Exists(temporary))
                File.Delete(temporary);
        }
    }
}

internal sealed class LaunchResult
{
    public bool ControlReady { get; set; }
    public bool SettingsChanged { get; set; }
    public bool PluginsChanged { get; set; }
    public string RunDirectory { get; set; }
}

internal sealed class InstallFolders
{
    public string GameDirectory { get; set; }
    public string IntlGameDirectory { get; set; }
    public string SavestateDirectory { get; set; }
    public string IntlSavestateDirectory { get; set; }
    public string DefaultGameVersion { get; set; }
    public string Language { get; set; }
    public string GameWindowStyle { get; set; }
    public bool SetGameWindowPosition { get; set; }
    public int GameWindowX { get; set; }
    public int GameWindowY { get; set; }

    public bool PreferIntl()
    {
        if (String.Equals(DefaultGameVersion, "INTL 1.0", StringComparison.OrdinalIgnoreCase) &&
            !String.IsNullOrWhiteSpace(IntlGameDirectory))
            return true;
        if (String.Equals(DefaultGameVersion, "JP 2004", StringComparison.OrdinalIgnoreCase) &&
            !String.IsNullOrWhiteSpace(GameDirectory))
            return false;
        return !String.IsNullOrWhiteSpace(IntlGameDirectory) && String.IsNullOrWhiteSpace(GameDirectory);
    }

    public string GameDirectoryFor(bool intl)
    {
        return intl ? IntlGameDirectory : GameDirectory;
    }

    public string SavestateDirectoryFor(bool intl)
    {
        if (intl)
            return !String.IsNullOrWhiteSpace(IntlSavestateDirectory) ? IntlSavestateDirectory : SavestateDirectory;
        return !String.IsNullOrWhiteSpace(SavestateDirectory) ? SavestateDirectory : IntlSavestateDirectory;
    }

    private static string CheckGameFolder(string folder, string label, Func<string, string, string> text, bool optionalPatches)
    {
        var gameFiles = new[] { "gta-vc.exe", "Mss32.dll", @"data\main.scm" };
        if (!optionalPatches)
            gameFiles = gameFiles.Concat(RecordingLauncher.PatchFiles.Where(name => name != "d3d8.dll")).ToArray();
        foreach (string file in gameFiles)
            if (!File.Exists(Path.Combine(folder, file)))
                return String.Format(text("The {0} folder needs {1}.", "{0}文件夹中缺少 {1}。"), label, file);
        return null;
    }

    private static string CheckSavestateFolder(string folder, string label, Func<string, string, string> text)
    {
        foreach (string file in new[] { "GTAVC-Savestates.exe", "savestate.dll", "savestate.ini" })
            if (!File.Exists(Path.Combine(folder, file)))
                return String.Format(text("The {0} folder needs {1}.", "{0}文件夹中缺少 {1}。"), label, file);
        return null;
    }

    public string MissingGameFile(bool intl, Func<string, string, string> text, bool optionalPatches)
    {
        string folder = GameDirectoryFor(intl);
        string label = intl ? text("Vice City INTL", "国际版《罪恶都市》") : text("Vice City JP", "日版《罪恶都市》");
        if (String.IsNullOrWhiteSpace(folder))
            return String.Format(text("Set the {0} game folder in Setup.", "请在“设置”中指定{0}游戏文件夹。"), label);
        return CheckGameFolder(folder, label, text, optionalPatches);
    }

    public string MissingSavestateFile(bool intl, Func<string, string, string> text)
    {
        string folder = SavestateDirectoryFor(intl);
        string label = intl ? text("INTL savestate provider", "国际版即时存档工具") : text("JP savestate provider", "日版即时存档工具");
        if (String.IsNullOrWhiteSpace(folder))
            return String.Format(text("Set the {0} folder in Setup.", "请在“设置”中指定{0}文件夹。"), label);
        return CheckSavestateFolder(folder, label, text);
    }

    public string MissingFile(Func<string, string, string> text, bool optionalPatches)
    {
        bool hasJp = !String.IsNullOrWhiteSpace(GameDirectory);
        bool hasIntl = !String.IsNullOrWhiteSpace(IntlGameDirectory);
        bool hasJpProvider = !String.IsNullOrWhiteSpace(SavestateDirectory);
        bool hasIntlProvider = !String.IsNullOrWhiteSpace(IntlSavestateDirectory);
        if ((!hasJp && !hasIntl) || (!hasJpProvider && !hasIntlProvider))
            return text("Choose a Vice City game folder (JP or INTL) and a savestate provider folder (JP or INTL).",
                        "请选择《罪恶都市》游戏文件夹（日版或国际版）和即时存档工具文件夹（日版或国际版）。");
        if (hasJp)
        {
            string problem = CheckGameFolder(GameDirectory, text("Vice City JP", "日版《罪恶都市》"), text, optionalPatches);
            if (problem != null) return problem;
        }
        if (hasIntl)
        {
            string problem = CheckGameFolder(IntlGameDirectory, text("Vice City INTL", "国际版《罪恶都市》"), text, optionalPatches);
            if (problem != null) return problem;
        }
        if (hasJpProvider)
        {
            string problem = CheckSavestateFolder(SavestateDirectory, text("JP savestate provider", "日版即时存档工具"), text);
            if (problem != null) return problem;
        }
        if (hasIntlProvider)
        {
            string problem = CheckSavestateFolder(IntlSavestateDirectory, text("INTL savestate provider", "国际版即时存档工具"), text);
            if (problem != null) return problem;
        }
        return null;
    }
}

internal sealed partial class RecordingLauncher : Form
{
    private static readonly Color Background = Color.FromArgb(18, 24, 33);
    private static readonly Color Surface = Color.FromArgb(28, 38, 51);
    private static readonly Color Outline = Color.FromArgb(57, 74, 93);
    private static readonly Color Ink = Color.FromArgb(239, 245, 250);
    private static readonly Color Muted = Color.FromArgb(166, 186, 205);
    private static readonly Color Accent = Color.FromArgb(119, 231, 204);
    private enum LaunchMode { Replay, Retake, Preview, Verify }
    private static readonly string[] LanguageCodes = { "auto", "en", "zh-CN" };
    private static readonly string[] WindowStyles = { "Default", "Framed", "Borderless" };
    internal static readonly string[] PatchFiles = { "d3d8.dll", "ddraw.dll", "SpeedrunSilentPatchVC.asi", "SpeedrunSilentPatchVC.ini" };

    private readonly string build = AppDomain.CurrentDomain.BaseDirectory;
    private readonly List<string> extraFolders = new List<string>();
    private List<Recording> recordings = new List<Recording>();
    private readonly ListView library = new ListView();
    private readonly TextBox filter = new TextBox();
    private readonly ComboBox mode = new ComboBox();
    private readonly ComboBox checkpointPicker = new ComboBox();
    private List<PointChoice> points = new List<PointChoice>();
    private bool changingPoint;
    private readonly NumericUpDown frame = new NumericUpDown();
    private readonly NumericUpDown batch = new NumericUpDown();
    private readonly CheckBox assistedReplay = new CheckBox();
    private readonly CheckBox roadView = new CheckBox();
    private readonly CheckBox replayPanels = new CheckBox();
    private readonly CheckBox hideFade = new CheckBox();
    private readonly CheckBox lockStepCursor = new CheckBox();
    private readonly ComboBox loader = new ComboBox();
    private bool previousDiskChoice;
    private readonly CheckBox diskCheckpointLoads = new CheckBox();
    private readonly CheckBox traffic = new CheckBox();
    private readonly CheckBox traceMission = new CheckBox();
    private readonly CheckBox traceScriptCommands = new CheckBox();
    private readonly CheckBox recordedActions = new CheckBox();
    private readonly CheckBox allowSettings = new CheckBox();
    private readonly CheckBox expanded = new CheckBox();
    private readonly CheckBox d3d9 = new CheckBox();
    private readonly CheckBox allowPlugins = new CheckBox();
    private readonly CheckBox dialogue = new CheckBox();
    private readonly Label recordingName = new Label();
    private readonly Label details = new Label();
    private readonly Label help = new Label();
    private readonly Label status = new Label();
    private readonly Button launch = new Button();
    private readonly Button rename = new Button();
    private readonly Button notes = new Button();
    private readonly Button inspect = new Button();
    private readonly Button folder = new Button();
    private readonly Button runFolder = new Button();
    private readonly Button newRecording = new Button();
    private readonly Button opening = new Button();
    private readonly Button setup = new Button();
    private InstallFolders installs = new InstallFolders {
        GameDirectory = "", SavestateDirectory = ""
    };
    private Recording selected;
    private string lastRun;
    private bool launching;
    private bool populating;
    private bool fadePreferenceEdited;
    private readonly bool chinese;
    private bool reopenForLanguage;

    [STAThread]
    public static void Main()
    {
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        bool reopen;
        do
        {
            using (var view = new RecordingLauncher())
            {
                Application.Run(view);
                reopen = view.reopenForLanguage;
            }
        } while (reopen);
    }

    private static bool UsesChinese(string language)
    {
        if (language == "zh-CN")
            return true;
        if (language == "en")
            return false;
        for (var culture = CultureInfo.CurrentUICulture; culture.Name.Length != 0; culture = culture.Parent)
            if (culture.Name == "zh-Hans" || culture.Name == "zh-CN" || culture.Name == "zh-SG")
                return true;
        return false;
    }

    private string L(string english, string simplified) { return chinese ? simplified : english; }
    private string TakeText(Recording item) { return item.IsAlternate ? L("Alternate", "分支") : L("Original", "原版"); }
    private string NativeLanguage { get { return chinese ? "zh-CN" : "en"; } }
    private LaunchMode Mode { get { return (LaunchMode)mode.SelectedIndex; } }
    private bool OptionalPatches { get { return File.Exists(Path.Combine(build, "experimental-optional-patches.v1")); } }
    private bool CrossPluginReplay { get { return File.Exists(Path.Combine(build, "experimental-cross-plugin-replay.v1")); } }

    private RecordingLauncher()
    {
        var settingsError = ReadInstalls();
        chinese = UsesChinese(installs.Language);
        SuspendLayout();
        Text = L("Vice City TAS — Traffic Lab", "《罪恶都市》TAS — 车流实验版") +
            (CrossPluginReplay ? L(" — Cross-plugin replay", " — 跨插件回放") :
                OptionalPatches ? L(" — Experimental", " — 实验版") : "");
        StartPosition = FormStartPosition.CenterScreen;
        Font = new Font(L("Segoe UI", "Microsoft YaHei UI"), 10);
        ClientSize = new Size(1010, 642);
        BackColor = Background;
        ForeColor = Ink;

        var page = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(24, 16, 24, 14), RowCount = 3 };
        page.RowStyles.Add(new RowStyle(SizeType.Absolute, 65));
        page.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        page.RowStyles.Add(new RowStyle(SizeType.Absolute, 50));
        Controls.Add(page);

        var header = Columns(0);
        var title = new Label { Text = L("Vice City TAS Launcher", "《罪恶都市》TAS 启动器"), AutoSize = true,
            Font = new Font(L("Segoe UI", "Microsoft YaHei UI"), 22, FontStyle.Bold), Margin = new Padding(0, 2, 0, 0) };
        header.Controls.Add(title, 0, 0);
        var starts = Buttons();
        ConfigureButton(newRecording, L("New recording", "新建录像"), 128, delegate { StartNewRecording(); });
        ConfigureButton(opening, L("NoSSU opening", "NoSSU 开局"), 128, delegate { StartOpening(); });
        ConfigureButton(setup, L("Setup\u2026", "设置…"), 78, delegate { ConfigureInstalls(); });
        starts.Controls.Add(newRecording);
        starts.Controls.Add(opening);
        starts.Controls.Add(setup);
        header.Controls.Add(starts, 1, 0);
        page.Controls.Add(header, 0, 0);

        var body = Columns(350);
        body.Controls.Add(BuildLibrary(), 0, 0);
        body.Controls.Add(BuildOptions(), 1, 0);
        page.Controls.Add(body, 0, 1);

        var footer = Columns(0);
        status.Dock = DockStyle.Fill;
        status.TextAlign = ContentAlignment.MiddleLeft;
        status.ForeColor = Muted;
        status.AutoEllipsis = true;
        footer.Controls.Add(status, 0, 0);
        ConfigureButton(runFolder, L("Last run folder", "上次运行文件夹"), 132, delegate { OpenPath(lastRun); });
        runFolder.Anchor = AnchorStyles.Right;
        footer.Controls.Add(runFolder, 1, 0);
        page.Controls.Add(footer, 0, 2);

        AutoScaleDimensions = new SizeF(96, 96);
        AutoScaleMode = AutoScaleMode.Dpi;
        ResumeLayout(true);
        Shown += delegate {
            FitWorkArea();
            RefreshLibrary();
            ResizeLibraryColumns();
            if (settingsError != null)
                ShowProblem(L("Could not read launcher setup.", "无法读取启动器设置。") + Environment.NewLine + settingsError);
        };
        DpiChanged += delegate { BeginInvoke((MethodInvoker)delegate { FitWorkArea(); ResizeLibraryColumns(); }); };
    }

    private int DpiPixels(int pixels)
    {
        return (pixels * DeviceDpi + 48) / 96;
    }

    private void FitWorkArea()
    {
        var area = Screen.FromControl(this).WorkingArea;
        MinimumSize = new Size(Math.Min(DpiPixels(810), area.Width), Math.Min(DpiPixels(440), area.Height));
        if (WindowState != FormWindowState.Normal)
            return;
        int width = Math.Min(Width, area.Width), height = Math.Min(Height, area.Height);
        int left = Math.Max(area.Left, Math.Min(Left, area.Right - width));
        int top = Math.Max(area.Top, Math.Min(Top, area.Bottom - height));
        var fitted = new Rectangle(left, top, width, height);
        if (fitted != Bounds)
            Bounds = fitted;
    }

    private static TableLayoutPanel Columns(int rightWidth)
    {
        var panel = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 1, Margin = Padding.Empty };
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        panel.ColumnStyles.Add(new ColumnStyle(rightWidth == 0 ? SizeType.AutoSize : SizeType.Absolute, rightWidth));
        panel.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        return panel;
    }

    private static FlowLayoutPanel Buttons()
    {
        return new FlowLayoutPanel { AutoSize = true, WrapContents = false, Anchor = AnchorStyles.Left };
    }

    private static void ConfigureButton(Button button, string label, int width, EventHandler onClick, bool primary = false)
    {
        button.Text = label;
        button.Size = new Size(width, 34);
        button.MinimumSize = button.Size;
        button.AutoSize = true;
        button.AutoSizeMode = AutoSizeMode.GrowOnly;
        button.FlatStyle = FlatStyle.Flat;
        button.FlatAppearance.BorderColor = primary ? Accent : Outline;
        button.BackColor = primary ? Accent : Surface;
        button.ForeColor = primary ? Background : Ink;
        button.Click += onClick;
    }

    private Control BuildLibrary()
    {
        var area = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 3, Margin = new Padding(0, 0, 18, 0) };
        area.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        area.RowStyles.Add(new RowStyle(SizeType.Absolute, 45));
        area.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        area.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        var navigation = Columns(0);
        filter.Dock = DockStyle.Fill;
        filter.Margin = new Padding(0, 7, 8, 0);
        filter.AccessibleName = L("Filter recordings", "筛选录像");
        filter.BackColor = Surface;
        filter.ForeColor = Ink;
        filter.TextChanged += delegate { FillList(); };
        var search = new TableLayoutPanel { Dock = DockStyle.Fill, Margin = Padding.Empty, ColumnCount = 2 };
        search.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        search.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        var caption = new Label { Text = L("Filter", "筛选"), ForeColor = Muted, AutoSize = true, Anchor = AnchorStyles.Left,
            Margin = new Padding(0, 0, 10, 0) };
        search.Controls.Add(caption, 0, 0);
        search.Controls.Add(filter, 1, 0);
        navigation.Controls.Add(search, 0, 0);
        var refresh = new Button();
        ConfigureButton(refresh, L("Refresh", "刷新"), 78, delegate { RefreshLibrary(); });
        navigation.Controls.Add(refresh, 1, 0);
        area.Controls.Add(navigation);

        library.Dock = DockStyle.Fill;
        library.View = View.Details;
        library.FullRowSelect = true;
        library.MultiSelect = false;
        library.HideSelection = false;
        library.ShowItemToolTips = true;
        library.BackColor = Surface;
        library.ForeColor = Ink;
        library.Columns.Add(L("Recording", "录像"));
        library.Columns.Add(L("Game", "游戏版本"));
        library.Columns.Add(L("Take", "类型"));
        library.Columns.Add(L("Frames", "帧数"), 73, HorizontalAlignment.Right);
        library.Columns.Add(L("Movie size", "录像大小"), 85, HorizontalAlignment.Right);
        library.Columns.Add(L("Exported", "导出时间"));
        library.SizeChanged += delegate { ResizeLibraryColumns(); };
        library.SelectedIndexChanged += delegate { if (!populating) ReadSelection(); };
        library.KeyDown += delegate(object sender, KeyEventArgs e) { if (e.KeyCode == Keys.F2) RenameSelected(); };
        area.Controls.Add(library);

        var actions = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true,
            AutoSizeMode = AutoSizeMode.GrowAndShrink, WrapContents = true, Margin = new Padding(0, 4, 0, 0) };
        ConfigureButton(rename, L("Rename", "重命名"), 76, delegate { RenameSelected(); });
        ConfigureButton(notes, L("Notes\u2026", "备注…"), 76, delegate { EditNotes(); });
        ConfigureButton(inspect, L("Inspect inputs", "查看输入"), 104, delegate { InspectSelected(); });
        ConfigureButton(folder, L("Open folder", "打开文件夹"), 94, delegate { if (selected != null) OpenPath(selected.Folder); });
        var add = new Button();
        ConfigureButton(add, L("Add run folder", "添加录像文件夹"), 109, delegate { AddFolder(); });
        ConfigureButton(findVehicle, L("Find vehicle", "搜索载具"), 112, delegate { VehicleSearch(); });
        findVehicle.Visible = File.Exists(Path.Combine(build,"vehicle-lab","savestate.dll")) &&
            File.Exists(Path.Combine(build,"..","virtualized","savestate.dll"));
        actions.Controls.AddRange(new Control[] { findVehicle, rename, notes, inspect, folder, add });
        area.Controls.Add(actions);
        return area;
    }

    private void ResizeLibraryColumns()
    {
        var columns = library.Columns;
        columns[1].Width = Math.Max(MeasureColumn("INTL 1.0"), MeasureColumn(columns[1].Text));
        columns[2].Width = Math.Max(MeasureColumn(L("Alternate", "分支")), MeasureColumn(columns[2].Text));
        columns[3].Width = MeasureColumn("100,000");
        columns[4].Width = Math.Max(MeasureColumn("192.0 MiB"), MeasureColumn(columns[4].Text));
        string date = new DateTime(2000, 12, 31, 23, 59, 0).ToString("MMM d, HH:mm");
        int dateWidth = MeasureColumn(date);
        int available = library.ClientSize.Width - DpiPixels(18) -
            columns[1].Width - columns[2].Width - columns[3].Width - columns[4].Width;
        columns[5].Width = available >= DpiPixels(100) + dateWidth ? dateWidth : 0;
        columns[0].Width = Math.Max(DpiPixels(70), available - columns[5].Width);
    }

    private int MeasureColumn(string sample)
    {
        return TextRenderer.MeasureText(sample, library.Font).Width + DpiPixels(15);
    }

    private Control BuildOptions()
    {
        var options = new TableLayoutPanel { Dock = DockStyle.Fill, ColumnCount = 1, RowCount = 2, BackColor = Surface,
            Padding = new Padding(14, 12, 12, 8), Margin = Padding.Empty };
        options.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        options.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        options.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        var pane = new FlowLayoutPanel { Dock = DockStyle.Fill, FlowDirection = FlowDirection.TopDown, WrapContents = false,
            AutoScroll = true, Margin = Padding.Empty };
        recordingName.Font = new Font(L("Segoe UI", "Microsoft YaHei UI"), 15, FontStyle.Bold);
        recordingName.Size = new Size(294, 32);
        recordingName.AutoEllipsis = true;
        details.Size = new Size(294, 29);
        details.ForeColor = Muted;
        pane.Controls.Add(recordingName);
        pane.Controls.Add(details);
        loader.DropDownStyle = ComboBoxStyle.DropDownList;
        bool hasVirtual = File.Exists(Path.Combine(build, "..", "virtualized", "savestate.dll"));
        if (hasVirtual) loader.Items.Add(L("Virtualized (test)", "虚拟化（实验版）"));
        loader.Items.Add(L("Original provider", "原版加载器"));
        pane.Controls.Add(Field(L("Loader", "加载器"), loader));

        mode.DropDownStyle = ComboBoxStyle.DropDownList;
        mode.Items.AddRange(new object[] { L("Replay", "回放"), L("Retake from frame", "从指定帧续录"), L("Preview frame", "预览指定帧") });
        mode.Items.Add(L("Verify in background", "后台校验"));
        mode.SelectedIndex = 0;
        mode.SelectedIndexChanged += delegate {
            UpdateActions();
            if (Mode == LaunchMode.Replay) frame.Value = 0;
            if (Mode == LaunchMode.Retake) frame.Value = frame.Maximum;
            FillPoints();
            if (Mode == LaunchMode.Verify)
                frame.Value = Math.Min(frame.Maximum, 300M);
        };
        pane.Controls.Add(Field(L("Launch mode", "启动模式"), mode));
        ConfigureNumber(frame, 1, 100000, 1);
        checkpointPicker.DropDownStyle = ComboBoxStyle.DropDownList;
        checkpointPicker.DropDownWidth = 535;
        checkpointPicker.MaxDropDownItems = 14;
        checkpointPicker.SelectedIndexChanged += delegate {
            if (changingPoint || checkpointPicker.SelectedIndex < 0) return;
            var choice = checkpointPicker.SelectedItem as PointChoice;
            if (choice != null) frame.Value = choice.Frame;
            else if (Mode == LaunchMode.Replay) frame.Value = 0;
            UpdateActions();
        };
        frame.ValueChanged += delegate {
            if (changingPoint || Mode != LaunchMode.Retake || checkpointPicker.Items.Count == 0) return;
            changingPoint = true;
            checkpointPicker.SelectedIndex = Math.Max(0, checkpointPicker.Items.Cast<object>().ToList().FindIndex(
                x => x is PointChoice && ((PointChoice)x).Frame == frame.Value));
            changingPoint = false;
        };
        pane.Controls.Add(Field(L("Checkpoint", "检查点"), checkpointPicker));
        pane.Controls.Add(Field(L("Frame", "帧"), frame));
        ConfigureNumber(batch, 1, 1000, 1000);
        pane.Controls.Add(Field(L("Batch frames", "每批帧数"), batch));

        AddCheckBox(pane, traffic, L("Traffic and RNG monitor", "车流与随机数监视器"));
        traffic.Checked = true;
        AddCheckBox(pane, traceMission, L("Log mission activity", "记录任务活动"));
        AddCheckBox(pane, traceScriptCommands, L("Show script commands", "显示脚本指令"));
        traceScriptCommands.Checked = true;
        AddCheckBox(pane, dialogue, L("Use timed dialogue for new inputs", "续录时按游戏帧计时对白"));
        dialogue.Checked = true;
        AddCheckBox(pane, recordedActions, L("Recorded actions (bindings only)", "按录像动作回放（仅允许改键）"));
        recordedActions.CheckedChanged += delegate { UpdateActions(); };
        AddCheckBox(pane, allowSettings, L("Allow changed game settings", "允许游戏设置不同"));
        AddCheckBox(pane, assistedReplay, L("Use recording RNG recovery", "使用录像的随机数恢复"));
        AddCheckBox(pane, d3d9, L("Use d3d8to9 (OBS)", "使用 d3d8to9（OBS）"));
        AddCheckBox(pane, expanded, L("Expanded address space (LAA)", "扩展地址空间（LAA）"));
        expanded.CheckedChanged += delegate { UpdateActions(); };
        expanded.MouseUp += delegate(object sender, MouseEventArgs e) {
            if (e.Button == MouseButtons.Right) ExpandedFolder(true, selected != null ? selected.IsIntl : installs.PreferIntl());
        };
        d3d9.CheckedChanged += delegate { UpdateActions(); };
        d3d9.MouseUp += delegate(object sender, MouseEventArgs e) {
            if (e.Button == MouseButtons.Right) ChooseD3D9Folder();
        };
        AddCheckBox(pane, replayPanels, L("Show panels during replay", "回放时显示面板"));
        AddCheckBox(pane, roadView, L("Show Road View", "显示道路视角（Road View）"));
        string preference = Path.Combine(build, "road-view.enabled");
        roadView.Checked = File.Exists(preference);
        roadView.CheckedChanged += delegate {
            try {
                if (roadView.Checked) File.WriteAllText(preference, "1");
                else if (File.Exists(preference)) File.Delete(preference);
            } catch (Exception ex) {
                status.Text = L("Road View preference could not be saved. ", "未能保存道路视角设置。") + ex.Message;
            }
        };
        AddCheckBox(pane, hideFade, L("See through fades", "透过淡入淡出显示画面"));
        AddCheckBox(pane, lockStepCursor, L("Lock mouse during frame stepping", "逐帧操作时锁定鼠标"));
        AddCheckBox(pane, diskCheckpointLoads, L("Load checkpoints from disk", "从磁盘读取即时存档"));
        loader.SelectedIndexChanged += delegate {
            bool useVirtual = hasVirtual && loader.SelectedIndex == 0;
            if (useVirtual && diskCheckpointLoads.Enabled) previousDiskChoice = diskCheckpointLoads.Checked;
            diskCheckpointLoads.Checked = useVirtual || previousDiskChoice;
            diskCheckpointLoads.Enabled = !useVirtual;
        };
        diskCheckpointLoads.Checked = previousDiskChoice = true;
        loader.SelectedIndex = 0;
        if (CrossPluginReplay)
            AddCheckBox(pane, allowPlugins, L("Try with different plugins", "尝试使用不同插件回放"));
        hideFade.Click += delegate { fadePreferenceEdited = true; };

        help.Width = 294;
        help.Height = 59;
        help.ForeColor = Muted;
        help.Margin = new Padding(3, 8, 3, 0);
        pane.Controls.Add(help);
        ConfigureButton(launch, L("Launch recording", "启动录像"), 304, delegate { StartSelected(); }, true);
        launch.Dock = DockStyle.Fill;
        options.Controls.Add(pane, 0, 0);
        options.Controls.Add(launch, 0, 1);
        return options;
    }

    private static Control Field(string label, Control input)
    {
        var line = new Panel { Size = new Size(294, 34), Margin = Padding.Empty };
        line.Controls.Add(new Label { Text = label, Location = new Point(3, 2), Size = new Size(112, 27),
            ForeColor = Muted, TextAlign = ContentAlignment.MiddleLeft });
        input.SetBounds(116, 3, 175, 27);
        input.AccessibleName = label;
        line.Controls.Add(input);
        return line;
    }

    private static void ConfigureNumber(NumericUpDown number, int minimum, int maximum, int value)
    {
        number.Minimum = minimum;
        number.Maximum = maximum;
        number.Value = value;
        number.ThousandsSeparator = true;
    }

    private static void AddCheckBox(Control panel, CheckBox check, string text)
    {
        check.Text = text;
        check.Margin = new Padding(3, 3, 3, 0);
        check.Size = new Size(292, 26);
        check.FlatStyle = FlatStyle.Flat;
        panel.Controls.Add(check);
    }

    private void RefreshLibrary()
    {
        try { Directory.CreateDirectory(Path.Combine(build, "build")); }
        catch (IOException) { } // Keep legacy and external recordings readable on read-only media.
        catch (UnauthorizedAccessException) { }
        var folders = RecordingFolders(build).Concat(extraFolders)
            .Select(Path.GetFullPath).Distinct(StringComparer.OrdinalIgnoreCase);
        recordings = folders.SelectMany(Recording.ReadFolder).OrderByDescending(item => item.Modified).ToList();
        FillList();
        if (!launching && lastRun == null)
            status.Text = String.Format(L("{0:N0} recordings found", "找到 {0:N0} 条录像"), recordings.Count);
    }

    private static IEnumerable<string> RecordingFolders(string launcherBuild)
    {
        var roots = new List<string> { launcherBuild };
        var release = Directory.GetParent(launcherBuild.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar));
        if (release != null && release.Parent != null && release.Parent.Name.Equals("release", StringComparison.OrdinalIgnoreCase))
        {
            var releases = release.Parent;
            if (releases.Parent != null && releases.Parent.Name.Equals("build", StringComparison.OrdinalIgnoreCase))
                roots.Add(releases.Parent.FullName);
            foreach (string version in LocalDirectories(releases.FullName, "ViceCity-TAS-JP-*"))
                roots.Add(Path.Combine(version, "build"));
        }

        // New run directories live in build beside the launcher. Keep legacy exports visible.
        foreach (string root in roots.SelectMany(path => new[] { Path.Combine(path, "build"), path })
                                     .Distinct(StringComparer.OrdinalIgnoreCase))
        {
            yield return root;
            foreach (string folder in LocalDirectories(root, "*"))
                yield return folder;
        }
    }

    private static string[] LocalDirectories(string root, string pattern)
    {
        try { return Directory.GetDirectories(root, pattern); }
        catch (IOException) { return new string[0]; }
        catch (UnauthorizedAccessException) { return new string[0]; }
    }

    private void FillList()
    {
        string currentPath = selected == null ? null : selected.MoviePath;
        string query = filter.Text.Trim();
        populating = true;
        library.BeginUpdate();
        try
        {
            library.Items.Clear();
            foreach (var item in recordings)
            {
                if (item.Name.IndexOf(query, StringComparison.CurrentCultureIgnoreCase) < 0 &&
                    Path.GetFileName(item.Folder).IndexOf(query, StringComparison.OrdinalIgnoreCase) < 0)
                    continue;
                var row = new ListViewItem(new[] { item.Name, item.GameVersion, TakeText(item), item.Frames.ToString("N0"), FormatSize(item.MovieBytes),
                    item.Modified.ToString("MMM d, HH:mm") }) {
                    Tag = item, ToolTipText = item.Name + " (" + item.GameVersion + ")" + Environment.NewLine + L("Exported ", "导出时间 ") + item.Modified.ToString("g")
                };
                library.Items.Add(row);
                if (String.Equals(currentPath, item.MoviePath, StringComparison.OrdinalIgnoreCase))
                    row.Selected = true;
            }
            if (library.SelectedItems.Count == 0 && library.Items.Count != 0)
                library.Items[0].Selected = true;
        }
        finally
        {
            library.EndUpdate();
            populating = false;
        }
        ReadSelection();
    }

    private static string FormatSize(long bytes)
    {
        if (bytes >= 1024 * 1024)
            return (bytes / (1024.0 * 1024)).ToString("N1") + " MiB";
        if (bytes >= 1024)
            return (bytes / 1024.0).ToString("N1") + " KiB";
        return bytes.ToString("N0") + " B";
    }

    internal sealed class PointChoice {
        public int Frame;
        public string Name;
        public bool Snapshot;
        public override string ToString() {
            return Frame.ToString(CultureInfo.InvariantCulture) + (String.IsNullOrEmpty(Name) ? "" : " · " + Name);
        }
    }

    internal static List<PointChoice> LoadPoints(string movie, int length) {
        var rows = new SortedDictionary<int,PointChoice>();
        rows[0] = new PointChoice { Frame = 0, Snapshot = true };
        if (!new[]{".names.v1",".snapshots.v1",".checkpoints.v1"}.Any(s => File.Exists(movie+s)))
            return rows.Values.ToList();
        string hash;
        using (var sha = SHA256.Create())
        using (var stream = File.OpenRead(movie))
            hash = BitConverter.ToString(sha.ComputeHash(stream)).Replace("-", "");
        foreach (var kind in new[]{"checkpoints","snapshots","names"}) {
            var path = movie + "." + kind + ".v1";
            var limit = kind == "names" ? 20000096 : kind == "snapshots" ? 7400096 : 800096;
            if (!File.Exists(path) || new FileInfo(path).Length > limit) continue;
            using (var reader = File.OpenText(path)) {
                var magic = kind == "checkpoints" ? "POINTS" : kind.ToUpperInvariant();
                if (!String.Equals(reader.ReadLine(), "VCTASJP-" + magic + "1 " + hash, StringComparison.OrdinalIgnoreCase)) continue;
                string line;
                while ((line = reader.ReadLine()) != null) {
                    var parts = line.Split(new[]{kind == "names" ? '\t' : ' '}, 2);
                    int f;
                    if (!Int32.TryParse(parts[0], NumberStyles.None, CultureInfo.InvariantCulture, out f) || f > length) continue;
                    PointChoice row;
                    if (kind == "names") {
                        if (rows.TryGetValue(f,out row) && parts.Length == 2 && parts[1].Length <= 48 && !parts[1].Any(Char.IsControl))
                            row.Name = parts[1];
                        continue;
                    }
                    if (f == 0) continue;
                    if (kind == "snapshots") {
                        if (parts.Length != 2 || parts[1].Length != 64 || !parts[1].All(Uri.IsHexDigit)) continue;
                        var root = Path.Combine(Path.GetDirectoryName(movie),"checkpoint-snapshots",parts[1]);
                        if (!File.Exists(root+".sast") || !File.Exists(root+".v1")) continue;
                    } else if (parts.Length != 1) continue;
                    rows[f] = new PointChoice { Frame = f, Snapshot = kind == "snapshots" };
                }
            }
        }
        return rows.Values.ToList();
    }

    private async void ReadPoints(Recording source) {
        points = new List<PointChoice>();
        FillPoints();
        if (source == null) return;
        try {
            var loaded = await Task.Run(() => LoadPoints(source.MoviePath, source.Frames));
            if (IsDisposed || selected != source) return;
            points = loaded;
            FillPoints();
        } catch (IOException) { }
          catch (UnauthorizedAccessException) { }
    }

    private void FillPoints() {
        changingPoint = true;
        checkpointPicker.BeginUpdate();
        checkpointPicker.Items.Clear();
        bool replay = Mode == LaunchMode.Replay;
        var start = points.FirstOrDefault(x => x.Frame == 0);
        checkpointPicker.Items.Add(replay ? "0 · " + (start == null || String.IsNullOrEmpty(start.Name) ?
            L("Start", "起点") : start.Name) : L("Custom frame", "自定义帧"));
        int index = 0;
        foreach (var point in points) {
            if (point.Frame == 0 || point.Frame > frame.Maximum ||
                (replay && (!point.Snapshot || point.Frame >= selected.Frames))) continue;
            var item = new PointChoice { Frame = point.Frame, Snapshot = point.Snapshot,
                Name = point.Name + (point.Snapshot ? "" : L(" [marker]", " [标记]")) };
            int id = checkpointPicker.Items.Add(item);
            if (!replay && frame.Value == point.Frame) index = id;
        }
        checkpointPicker.SelectedIndex = index;
        checkpointPicker.EndUpdate();
        changingPoint = false;
    }

    private void ReadSelection()
    {
        var next = library.SelectedItems.Count == 0 ? null : (Recording)library.SelectedItems[0].Tag;
        if (next != selected)
        {
            selected = next;
            points.Clear();
            if (!fadePreferenceEdited)
                hideFade.Checked = selected != null && selected.HideFade;
            allowSettings.Checked = false;
            allowPlugins.Checked = false;
            UpdateActions();
            frame.Value = Mode == LaunchMode.Replay ? 0 : Mode == LaunchMode.Verify ? Math.Min(frame.Maximum, 300M) : frame.Maximum;
            ReadPoints(next);
        }
        UpdateActions();
    }

    private void UpdateActions()
    {
        bool available = selected != null && !launching;
        var action = Mode;
        bool canLaunch = available && (action == LaunchMode.Replay || (action == LaunchMode.Preview ? selected.HasClock : selected.CanRetake));
        recordingName.Text = selected == null ? L("No recording selected", "未选择录像") : selected.Name;
        details.Text = selected == null ? "" : String.Format(L("{0}  \u00b7  {1}  \u00b7  {2:N0} frames  \u00b7  {3:mm\\:ss}",
            "{0}  \u00b7  {1}  \u00b7  {2:N0} 帧  \u00b7  {3:mm\\:ss}"), selected.GameVersion, TakeText(selected), selected.Frames, TimeSpan.FromSeconds(selected.Frames / 30.0));
        frame.Minimum = action == LaunchMode.Replay ? 0 : 1;
        checkpointPicker.Enabled = canLaunch && (action == LaunchMode.Replay || action == LaunchMode.Retake);
        frame.Maximum = selected == null ? 1 : Math.Min(action == LaunchMode.Preview ? 1000 : 99999, selected.Frames);
        frame.Enabled = available && action != LaunchMode.Replay;
        batch.Enabled = available && action != LaunchMode.Preview;
        mode.Enabled = available;
        hideFade.Enabled = traceMission.Enabled = traceScriptCommands.Enabled = !launching;
        roadView.Enabled = lockStepCursor.Enabled = !launching;
        findVehicle.Enabled = available && selected.CanRetake && selected.Frames>=3;
        rename.Enabled = notes.Enabled = folder.Enabled = inspect.Enabled = available;
        d3d9.Visible = action == LaunchMode.Replay || action == LaunchMode.Verify;
        d3d9.Enabled = canLaunch;
        expanded.Visible = action == LaunchMode.Verify;
        expanded.Enabled = canLaunch && Environment.Is64BitOperatingSystem;
        bool useWrapper = d3d9.Checked && (action == LaunchMode.Replay || action == LaunchMode.Verify);
        recordedActions.Enabled = available && (action == LaunchMode.Replay || action == LaunchMode.Verify || action == LaunchMode.Retake);
        recordedActions.Text = action == LaunchMode.Retake ? L("Use my bindings at retake", "续录时切换为我的按键") : L("Recorded actions (bindings only)", "按录像动作回放（仅允许改键）");
        allowSettings.Enabled = available && !useWrapper && !(recordedActions.Enabled && recordedActions.Checked);
        allowPlugins.Visible = CrossPluginReplay && (action == LaunchMode.Replay || action == LaunchMode.Verify);
        assistedReplay.Enabled = canLaunch && Mode == LaunchMode.Verify;
        allowPlugins.Enabled = canLaunch && !useWrapper;
        dialogue.Visible = action == LaunchMode.Retake;
        dialogue.Enabled = available;
        newRecording.Enabled = opening.Enabled = setup.Enabled = !launching;
        launch.Enabled = canLaunch;
        runFolder.Enabled = lastRun != null;
        help.Text = useWrapper && available ?
            L("Allows different settings and plugins. Right-click d3d8to9 to change its game folder.", "允许不同的设置和插件。右键点击 d3d8to9 可更改游戏目录。") :
            selected == null ? L("Export a take from the timeline, then click Refresh.", "在时间轴导出版本，然后点击“刷新”。") :
            action == LaunchMode.Verify ? L("Checks from frame 0. Wait for readiness before switching apps. Game closes automatically.", "从第 0 帧开始校验。请等待就绪提示再切换窗口。结束后游戏自动关闭。") :
            action == LaunchMode.Retake && !selected.CanRetake ? L("Retakes require a recording with timing and mission audio.", "续录需要包含计时和任务音频数据的录像。") :
            action == LaunchMode.Preview && !selected.HasClock ? L("This recording has no embedded timing for a frame preview.", "此录像缺少预览所需的计时数据。") :
            action == LaunchMode.Replay && checkpointPicker.SelectedItem is PointChoice ?
            L("Press Insert in gameplay to replay from this checkpoint. Earlier frames are skipped.", "进入游戏后按 Insert 从该检查点回放。跳过之前的帧。") :
            L("Once in gameplay, press Insert to freeze, then F8 and F9 to load slot 1.", "进入游戏后，按 Insert 冻结，再按 F8、F9 读取存档槽 1。");
    }

    private void AddFolder()
    {
        using (var dialog = new Form { Text = L("Add recording folder", "添加录像文件夹"), Font = Font,
            BackColor = Surface, ForeColor = Ink, FormBorderStyle = FormBorderStyle.FixedDialog,
            StartPosition = FormStartPosition.CenterParent, ClientSize = new Size(610, 145),
            MinimizeBox = false, MaximizeBox = false, ShowInTaskbar = false })
        using (var fields = new TableLayoutPanel { Location = new Point(12, 10), Size = new Size(586, 76),
            ColumnCount = 2, RowCount = 2 })
        {
            fields.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            fields.ColumnStyles.Add(new ColumnStyle(SizeType.Absolute, 105));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 26));
            var input = AddInstallField(fields, dialog, 0,
                L("Paste a run folder or its parent folder", "粘贴录像文件夹或其上级文件夹路径"), "");
            var add = new Button { Location = new Point(390, 94) };
            var cancel = new Button { Location = new Point(496, 94), DialogResult = DialogResult.Cancel };
            string root = null;
            ConfigureButton(add, L("Add", "添加"), 98, delegate {
                root = Environment.ExpandEnvironmentVariables(input.Text.Trim().Trim('"').Trim());
                if (!Directory.Exists(root)) {
                    MessageBox.Show(dialog, L("Choose an existing folder.", "请选择存在的文件夹。"), dialog.Text);
                    input.Focus();
                    return;
                }
                root = Path.GetFullPath(root);
                dialog.DialogResult = DialogResult.OK;
            });
            ConfigureButton(cancel, L("Cancel", "取消"), 98, delegate { dialog.Close(); });
            dialog.Controls.AddRange(new Control[] { fields, add, cancel });
            dialog.AcceptButton = add;
            dialog.CancelButton = cancel;
            dialog.AutoScaleDimensions = new SizeF(96, 96);
            dialog.AutoScaleMode = AutoScaleMode.Dpi;
            dialog.Shown += delegate { input.Focus(); };
            if (dialog.ShowDialog(this) != DialogResult.OK) return;
            var folders = new[] { root }.Concat(LocalDirectories(root, "*")).ToList();
            var nestedBuild = Path.Combine(root, "build");
            if (Directory.Exists(nestedBuild))
            {
                folders.AddRange(LocalDirectories(nestedBuild, "*"));
                folders.AddRange(LocalDirectories(Path.Combine(nestedBuild, "build"), "*"));
            }
            var complete = folders.Where(folder => Recording.ReadFolder(folder).Any()).ToArray();
            if (complete.Length == 0)
            {
                ShowProblem(L("No complete recording was found. A run folder needs an exported movie.vctas or branch.vctas, manifest.json, movie-configuration.json, checkpoint.v1, and savestates\\slot01.sast.",
                    "未找到完整录像。运行文件夹中需要已导出的 movie.vctas 或 branch.vctas，以及 manifest.json、movie-configuration.json、checkpoint.v1 和 savestates\\slot01.sast。"));
                return;
            }
            extraFolders.AddRange(complete);
            RefreshLibrary();
        }
    }

    private void RenameSelected()
    {
        if (selected == null || launching)
            return;
        using (var dialog = new Form { Text = L("Rename recording", "重命名录像"), Font = Font, FormBorderStyle = FormBorderStyle.FixedDialog,
            StartPosition = FormStartPosition.CenterParent, ClientSize = new Size(420, 113), MinimizeBox = false, MaximizeBox = false, ShowInTaskbar = false })
        using (var name = new TextBox { Text = selected.Name, MaxLength = 100, Location = new Point(14, 14), Width = 392, AccessibleName = L("Recording name", "录像名称") })
        using (var save = new Button { Text = L("Save name", "保存名称"), Location = new Point(205, 60), Width = 94, DialogResult = DialogResult.OK })
        using (var cancel = new Button { Text = L("Cancel", "取消"), Location = new Point(312, 60), Width = 94, DialogResult = DialogResult.Cancel })
        {
            dialog.Controls.AddRange(new Control[] { name, save, cancel });
            dialog.AcceptButton = save;
            dialog.CancelButton = cancel;
            dialog.AutoScaleDimensions = new SizeF(96, 96);
            dialog.AutoScaleMode = AutoScaleMode.Dpi;
            name.SelectAll();
            if (dialog.ShowDialog(this) != DialogResult.OK || String.IsNullOrWhiteSpace(name.Text))
                return;
            try
            {
                selected.Rename(name.Text.Trim());
                filter.Clear();
                FillList();
            }
            catch (IOException error) { ShowProblem(error.Message); }
            catch (UnauthorizedAccessException error) { ShowProblem(error.Message); }
        }
    }

    private void EditNotes()
    {
        var recording = selected;
        if (recording == null || launching)
            return;

        string original;
        try { original = recording.ReadNotes(); }
        catch (IOException error) { ShowProblem(error.Message); return; }
        catch (UnauthorizedAccessException error) { ShowProblem(error.Message); return; }

        var area = Screen.FromControl(this).WorkingArea;
        using (var dialog = new Form {
            Text = L("Notes \u2014 ", "备注 — ") + recording.Name + " (" + TakeText(recording) + ")",
            Font = Font,
            StartPosition = FormStartPosition.CenterParent, BackColor = Background, ForeColor = Ink,
            MinimizeBox = false, ShowInTaskbar = false,
            ClientSize = new Size(Math.Min(720, area.Width * 96 / DeviceDpi - 40),
                                  Math.Min(480, area.Height * 96 / DeviceDpi - 72))
        })
        {
            var layout = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(12), ColumnCount = 1, RowCount = 2 };
            layout.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            layout.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            layout.RowStyles.Add(new RowStyle(SizeType.AutoSize));
            var text = new TextBox {
                Text = original, AccessibleName = L("Recording notes", "录像备注"), Dock = DockStyle.Fill,
                Multiline = true, AcceptsReturn = true, AcceptsTab = true, WordWrap = true,
                ScrollBars = ScrollBars.Vertical, MaxLength = Int32.MaxValue, BackColor = Surface, ForeColor = Ink
            };
            var buttons = Buttons();
            buttons.Anchor = AnchorStyles.Right;
            var save = new Button();
            ConfigureButton(save, L("Save notes", "保存备注"), 110, delegate {
                try
                {
                    recording.SaveNotes(text.Text);
                    dialog.DialogResult = DialogResult.OK;
                }
                catch (IOException error) { MessageBox.Show(dialog, error.Message, dialog.Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
                catch (UnauthorizedAccessException error) { MessageBox.Show(dialog, error.Message, dialog.Text, MessageBoxButtons.OK, MessageBoxIcon.Warning); }
            }, true);
            var cancel = new Button { DialogResult = DialogResult.Cancel };
            ConfigureButton(cancel, L("Cancel", "取消"), 84, null);
            buttons.Controls.AddRange(new Control[] { save, cancel });
            layout.Controls.Add(text, 0, 0);
            layout.Controls.Add(buttons, 0, 1);
            dialog.Controls.Add(layout);
            dialog.AutoScaleDimensions = new SizeF(96, 96);
            dialog.AutoScaleMode = AutoScaleMode.Dpi;
            dialog.CancelButton = cancel;
            dialog.Shown += delegate { text.Focus(); };
            dialog.FormClosing += delegate(object sender, FormClosingEventArgs e) {
                if (dialog.DialogResult != DialogResult.OK && text.Modified)
                    e.Cancel = MessageBox.Show(dialog, L("Discard your unsaved notes?", "放弃未保存的备注？"), dialog.Text,
                        MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes;
            };
            dialog.ShowDialog(this);
        }
    }

    private void InspectSelected()
    {
        if (selected == null)
            return;
        try
        {
            var start = new ProcessStartInfo(Path.Combine(build, "tas-inspect.exe"), Quote(selected.MoviePath)) {
                UseShellExecute = false
            };
            start.EnvironmentVariables["VCTAS_UI_LANGUAGE"] = NativeLanguage;
            Process.Start(start);
        }
        catch (System.ComponentModel.Win32Exception error) { ShowProblem(error.Message); }
    }

    private void OpenPath(string path)
    {
        if (path == null)
            return;
        try { Process.Start(new ProcessStartInfo(path) { UseShellExecute = true }); }
        catch (System.ComponentModel.Win32Exception error) { ShowProblem(error.Message); }
    }

    private string InstallsPath { get { return Path.Combine(build, "launcher-paths.json"); } }

    private string ReadInstalls()
    {
        if (!File.Exists(InstallsPath))
            return null;
        try
        {
            installs = new JavaScriptSerializer().Deserialize<InstallFolders>(File.ReadAllText(InstallsPath)) ?? installs;
        }
        catch (IOException error) { return error.Message; }
        catch (UnauthorizedAccessException error) { return error.Message; }
        catch (ArgumentException error) { return error.Message; }
        catch (InvalidOperationException error) { return error.Message; }
        return null;
    }

    private sealed class KeyPicker : Form {
        public int Value;
        protected override bool ProcessCmdKey(ref Message msg, Keys keys){
            int k=(int)(keys & Keys.KeyCode);
            if(k==27){DialogResult=DialogResult.Cancel;return true;}
            if(k<8 || (k>=16&&k<=18)||k==91||k==92||(k>=160&&k<=165))return true;
            int m=((keys&Keys.Control)!=0?2:0)|((keys&Keys.Alt)!=0?1:0)|((keys&Keys.Shift)!=0?4:0);
            Value=k+256*m;
            DialogResult=DialogResult.OK;
            return true;
        }
    }
    private static string KeyLabel(int value){
        int k=value%256;
        string s=k==111?"Num/":k==106?"Num*":k==107?"Num+":k==109?"Num-":
            k==34?"PgDn":k==33?"PgUp":k>=96&&k<=105?"Num"+(k-96):((Keys)k).ToString();
        return ((value&512)!=0?"Ctrl+":"")+((value&256)!=0?"Alt+":"")+((value&1024)!=0?"Shift+":"")+s;
    }
    private void EditKeys(Form parent){
        var spec=@"17 111 0 Show aim overlay|显示瞄准标记
18 106 0 Next target|下一个目标
19 107 0 Queue aim|排入瞄准
20 109 0 Manual scout or reset|手动侦察或重置
21 96 0 Auto Scout|自动侦察
1 45 0 Freeze or run|暂停或运行
2 34 0 Advance one frame|推进一帧
6 33 0 Replay one frame|回放一帧
13 36 0 Record at 30 FPS|连续录制
15 36 4 Record at 30 FPS (alternate)|连续录制（备用）
3 115 0 Arm save|准备保存
4 119 0 Arm load|准备读取
5 121 0 Export|导出
7 122 0 Step back|后退一帧
8 45 2 Mouse mode|鼠标模式
9 115 2 Save retry checkpoint|保存重试检查点
10 122 2 Restore retry checkpoint|读取重试检查点
11 119 2 Seek|跳转
12 121 2 Toggle panels|显示或隐藏面板
14 35 0 Cursor lock|锁定鼠标
16 90 2 Undo|撤销
272 101 0 Clear mouse|清除鼠标移动
273 100 0 Mouse left|鼠标左移
274 102 0 Mouse right|鼠标右移
275 104 0 Mouse up|鼠标上移
276 98 0 Mouse down|鼠标下移
289 100 2 Mouse left ×16|鼠标左移 ×16
290 102 2 Mouse right ×16|鼠标右移 ×16
291 104 2 Mouse up ×16|鼠标上移 ×16
292 98 2 Mouse down ×16|鼠标下移 ×16
301 37 2 Timeline previous|时间轴上一个
302 39 2 Timeline next|时间轴下一个
303 13 2 Timeline seek|时间轴跳转".Split('\n').Select(line=>line.Trim().Split(new[]{' '},4)).ToArray();
        var defaults=spec.ToDictionary(a=>int.Parse(a[0]),a=>int.Parse(a[1])+256*int.Parse(a[2]));
        var keys=new Dictionary<int,int>(defaults);
        var path=Path.Combine(build,"tas-keys.txt");
        try{
            if(File.Exists(path))foreach(string line in File.ReadAllLines(path)){
                string[] a=line.Split(' ');
                int id=int.Parse(a[0]);
                if(defaults.ContainsKey(id))keys[id]=int.Parse(a[1])+256*int.Parse(a[2]);
            }
        }catch(Exception e){MessageBox.Show(parent,e.Message);keys=new Dictionary<int,int>(defaults);}
        using(var f=new Form{Text=L("TAS shortcuts","TAS 快捷键"),Font=Font,StartPosition=FormStartPosition.CenterParent,
            ClientSize=new Size(560,530),MinimumSize=new Size(420,360)}){
            var list=new ListView{Dock=DockStyle.Fill,View=View.Details,FullRowSelect=true,MultiSelect=false,HideSelection=false};
            list.Columns.Add(L("Action","操作"),300);
            list.Columns.Add(L("Shortcut","快捷键"),205);
            foreach(var a in spec){
                int id=int.Parse(a[0]);
                list.Items.Add(new ListViewItem(new[]{a[3].Split('|')[chinese?1:0],KeyLabel(keys[id])}){Tag=id});
            }
            list.Items[0].Selected=true;
            var bar=Buttons();
            bar.Dock=DockStyle.Bottom;
            var edit=new Button();var reset=new Button();var save=new Button();
            ConfigureButton(edit,L("Change…","修改…"),110,delegate{
                if(list.SelectedItems.Count==0)return;
                var row=list.SelectedItems[0];
                using(var p=new KeyPicker{Text=row.Text,Font=Font,StartPosition=FormStartPosition.CenterParent,ClientSize=new Size(400,85)}){
                    p.Controls.Add(new Label{Dock=DockStyle.Fill,TextAlign=ContentAlignment.MiddleCenter,
                        Text=L("Press a shortcut. Esc cancels.","按下快捷键，Esc 取消。")});
                    if(p.ShowDialog(f)!=DialogResult.OK)return;
                    int k=p.Value%256;
                    if(new[]{116,117,118,120,123}.Contains(k)||p.Value==371){
                        MessageBox.Show(f,L("Reserved shortcut. Choose another.","快捷键已保留，请选择其他按键。"));return;
                    }
                    keys[(int)row.Tag]=p.Value;row.SubItems[1].Text=KeyLabel(p.Value);
                }
            });
            list.DoubleClick+=delegate{edit.PerformClick();};
            ConfigureButton(reset,L("Defaults","恢复默认"),110,delegate{
                keys=new Dictionary<int,int>(defaults);
                foreach(ListViewItem row in list.Items)row.SubItems[1].Text=KeyLabel(keys[(int)row.Tag]);
            });
            ConfigureButton(save,L("Save keys","保存快捷键"),115,delegate{
                var dup=keys.Values.GroupBy(v=>v).FirstOrDefault(g=>g.Count()>1);
                if(dup!=null){MessageBox.Show(f,L("Duplicate shortcut ","快捷键重复 ")+KeyLabel(dup.Key));return;}
                try{
                    string tmp=path+"."+Guid.NewGuid().ToString("N");
                    File.WriteAllLines(tmp,keys.Select(x=>x.Key+" "+(x.Value%256)+" "+(x.Value/256)+" "+KeyLabel(x.Value)),Encoding.ASCII);
                    if(File.Exists(path))File.Replace(tmp,path,null);else File.Move(tmp,path);
                    f.Close();
                }catch(Exception e){MessageBox.Show(f,e.Message);}
            },true);
            bar.Controls.AddRange(new Control[]{edit,reset,save});
            f.Controls.Add(list);f.Controls.Add(bar);
            f.Controls.Add(new Label{Dock=DockStyle.Top,Height=52,Text=L(
                "Double-click an action. Ctrl, Alt and Shift can be combined. Changes apply next launch. F5–F7 and F9 belong to the savestate tool.",
                "双击操作，可组合 Ctrl、Alt 和 Shift。下次启动游戏生效。F5–F7 和 F9 由存档工具使用。")});
            f.AutoScaleDimensions=new SizeF(96,96);f.AutoScaleMode=AutoScaleMode.Dpi;
            f.ShowDialog(parent);
        }
    }


    private bool ConfigureInstalls(bool requireFolders = false)
    {
        using (var dialog = new Form {
            Text = L("Set up Vice City (JP / INTL)", "设置《罪恶都市》（日版 / 国际版）"), Font = Font, ClientSize = new Size(550, 496),
            StartPosition = FormStartPosition.CenterParent, FormBorderStyle = FormBorderStyle.FixedDialog,
            BackColor = Background, ForeColor = Ink, MinimizeBox = false, MaximizeBox = false, ShowInTaskbar = false
        })
        {
            var fields = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(14), ColumnCount = 2, RowCount = 13 };
            fields.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
            fields.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 25));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 43));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 25));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 43));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 25));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 43));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 25));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 43));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 34));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 34));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 34));
            fields.RowStyles.Add(new RowStyle(SizeType.Absolute, 40));
            fields.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
            var game = AddInstallField(fields, dialog, 0, L("Vice City JP game folder", "《罪恶都市》日版游戏文件夹"), installs.GameDirectory);
            var intlGame = AddInstallField(fields, dialog, 2, L("Vice City INTL game folder", "《罪恶都市》国际版游戏文件夹"), installs.IntlGameDirectory);
            var provider = AddInstallField(fields, dialog, 4, L("JP savestate provider folder", "日版即时存档工具文件夹"), installs.SavestateDirectory);
            var intlProvider = AddInstallField(fields, dialog, 6, L("INTL savestate provider folder", "国际版即时存档工具文件夹"), installs.IntlSavestateDirectory);
            var defaultVersion = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList };
            defaultVersion.Items.AddRange(new object[] { "JP 2004", "INTL 1.0" });
            defaultVersion.SelectedIndex = installs.PreferIntl() ? 1 : 0;
            var defaultVersionField = Field(L("New recording version", "新建录像默认版本"), defaultVersion);
            fields.Controls.Add(defaultVersionField, 0, 8);
            fields.SetColumnSpan(defaultVersionField, 2);
            var language = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList };
            language.Items.AddRange(new object[] { L("Auto (Windows)", "自动（跟随 Windows）"), "English", "简体中文" });
            language.SelectedIndex = Math.Max(0, Array.IndexOf(LanguageCodes, installs.Language));
            var languages = Field(L("Language", "语言"), language);
            fields.Controls.Add(languages, 0, 9);
            fields.SetColumnSpan(languages, 2);
            var windowStyle = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList };
            windowStyle.Items.AddRange(new object[] {
                L("Automatic", "自动"), L("Show title bar", "显示标题栏"), L("Borderless", "无边框")
            });
            windowStyle.SelectedIndex = Math.Max(0, Array.IndexOf(WindowStyles, installs.GameWindowStyle));
            var window = Field(L("Game window", "游戏窗口"), windowStyle);
            fields.Controls.Add(window, 0, 10);
            fields.SetColumnSpan(window, 2);

            var position = new CheckBox {
                Text = L("Set starting position (px)", "指定启动位置（像素）"), AutoSize = true,
                Checked = installs.SetGameWindowPosition, Margin = new Padding(3, 5, 8, 0)
            };
            var x = new NumericUpDown { Width = 78, AccessibleName = L("Game window X", "游戏窗口 X 坐标") };
            var y = new NumericUpDown { Width = 78, AccessibleName = L("Game window Y", "游戏窗口 Y 坐标") };
            ConfigureNumber(x, short.MinValue, short.MaxValue, Math.Max(short.MinValue, Math.Min(short.MaxValue, installs.GameWindowX)));
            ConfigureNumber(y, short.MinValue, short.MaxValue, Math.Max(short.MinValue, Math.Min(short.MaxValue, installs.GameWindowY)));
            x.Enabled = y.Enabled = position.Checked;
            position.CheckedChanged += delegate { x.Enabled = y.Enabled = position.Checked; };
            var coordinates = new FlowLayoutPanel { Dock = DockStyle.Fill, WrapContents = false, Margin = Padding.Empty };
            coordinates.Controls.AddRange(new Control[] {
                position, new Label { Text = "X", AutoSize = true, Margin = new Padding(3, 6, 1, 0) }, x,
                new Label { Text = "Y", AutoSize = true, Margin = new Padding(3, 6, 1, 0) }, y
            });
            fields.Controls.Add(coordinates, 0, 11);
            fields.SetColumnSpan(coordinates, 2);
            var buttons = Buttons();
            buttons.Anchor = AnchorStyles.Right;
            var save = new Button();
            ConfigureButton(save, L("Save setup", "保存设置"), 106, delegate {
                try
                {
                    var selection = new InstallFolders {
                        GameDirectory = String.IsNullOrWhiteSpace(game.Text) ? "" : Path.GetFullPath(game.Text.Trim()),
                        IntlGameDirectory = String.IsNullOrWhiteSpace(intlGame.Text) ? "" : Path.GetFullPath(intlGame.Text.Trim()),
                        SavestateDirectory = String.IsNullOrWhiteSpace(provider.Text) ? "" : Path.GetFullPath(provider.Text.Trim()),
                        IntlSavestateDirectory = String.IsNullOrWhiteSpace(intlProvider.Text) ? "" : Path.GetFullPath(intlProvider.Text.Trim()),
                        DefaultGameVersion = defaultVersion.SelectedIndex == 1 ? "INTL 1.0" : "JP 2004",
                        Language = LanguageCodes[language.SelectedIndex],
                        GameWindowStyle = WindowStyles[windowStyle.SelectedIndex],
                        SetGameWindowPosition = position.Checked,
                        GameWindowX = (int)x.Value, GameWindowY = (int)y.Value
                    };
                    var problem = requireFolders || selection.GameDirectory != (installs.GameDirectory ?? "") ||
                        selection.IntlGameDirectory != (installs.IntlGameDirectory ?? "") ||
                        selection.SavestateDirectory != (installs.SavestateDirectory ?? "") ||
                        selection.IntlSavestateDirectory != (installs.IntlSavestateDirectory ?? "") ?
                        selection.MissingFile(L, OptionalPatches) : null;
                    if (problem != null)
                    {
                        MessageBox.Show(dialog, problem, dialog.Text);
                        return;
                    }
                    File.WriteAllText(InstallsPath, new JavaScriptSerializer().Serialize(selection), new UTF8Encoding(false));
                    installs = selection;
                    dialog.DialogResult = DialogResult.OK;
                }
                catch (IOException error) { MessageBox.Show(dialog, error.Message, dialog.Text); }
                catch (UnauthorizedAccessException error) { MessageBox.Show(dialog, error.Message, dialog.Text); }
                catch (ArgumentException error) { MessageBox.Show(dialog, error.Message, dialog.Text); }
                catch (NotSupportedException error) { MessageBox.Show(dialog, error.Message, dialog.Text); }
            }, true);
            var cancel = new Button { DialogResult = DialogResult.Cancel };
            ConfigureButton(cancel, L("Cancel", "取消"), 82, null);
            var hotkeys = new Button();
            ConfigureButton(hotkeys,L("Hotkeys…","快捷键…"),108,delegate{ EditKeys(dialog); });
            buttons.Controls.AddRange(new Control[] { hotkeys, save, cancel });
            fields.Controls.Add(buttons, 0, 12);
            fields.SetColumnSpan(buttons, 2);
            dialog.Controls.Add(fields);
            dialog.AcceptButton = save;
            dialog.CancelButton = cancel;
            dialog.AutoScaleDimensions = new SizeF(96, 96);
            dialog.AutoScaleMode = AutoScaleMode.Dpi;
            if (dialog.ShowDialog(this) != DialogResult.OK)
                return false;
            if (UsesChinese(installs.Language) != chinese)
            {
                reopenForLanguage = true;
                BeginInvoke((MethodInvoker)Close);
                return false;
            }
            return true;
        }
    }

    private TextBox AddInstallField(TableLayoutPanel fields, Form dialog, int row, string label, string location)
    {
        var caption = new Label { Text = label, AutoSize = true, ForeColor = Muted };
        var path = new TextBox { Text = location, AccessibleName = label, Dock = DockStyle.Fill, Margin = new Padding(3, 9, 6, 0) };
        var browse = new Button();
        ConfigureButton(browse, L("Browse\u2026", "浏览…"), 90, delegate {
            using (var picker = new FolderBrowserDialog { Description = label, SelectedPath = path.Text, ShowNewFolderButton = false })
                if (picker.ShowDialog(dialog) == DialogResult.OK)
                    path.Text = picker.SelectedPath;
        });
        fields.Controls.Add(caption, 0, row);
        fields.SetColumnSpan(caption, 2);
        fields.Controls.Add(path, 0, row + 1);
        fields.Controls.Add(browse, 1, row + 1);
        return path;
    }

    private string D3D9Path { get { return Path.Combine(build, "launcher-d3d9.txt"); } }

    internal static bool HasWrapper(string path)
    {
        return !String.IsNullOrWhiteSpace(path) && File.Exists(Path.Combine(path, "gta-vc.exe")) &&
            File.Exists(Path.Combine(path, "d3d8.dll")) && File.Exists(Path.Combine(path, "Mss32.dll")) &&
            File.Exists(Path.Combine(path, @"data\main.scm"));
    }

    private string ChooseD3D9Folder()
    {
        using (var picker = new FolderBrowserDialog {
            Description = L("Select a trusted JP game folder with d3d8to9 (d3d8.dll).", "请选择含 d3d8to9（d3d8.dll）的可信日版游戏目录。"),
            ShowNewFolderButton = false })
        {
            if (picker.ShowDialog(this) != DialogResult.OK) return null;
            if (!HasWrapper(picker.SelectedPath))
            {
                ShowProblem(L("Choose a complete JP game folder containing d3d8.dll.", "请选择含 d3d8.dll 的完整日版游戏目录。"));
                return null;
            }
            try { File.WriteAllText(D3D9Path, picker.SelectedPath); }
            catch (Exception ex) { ShowProblem(ex.Message); return null; }
            return picker.SelectedPath;
        }
    }

    private string ResolveD3D9Folder()
    {
        try {
            if (File.Exists(D3D9Path)) {
                string path = File.ReadAllText(D3D9Path).Trim();
                if (HasWrapper(path)) return path;
            }
        } catch (Exception ex) { ShowProblem(ex.Message); return null; }
        return ChooseD3D9Folder();
    }

    private string ExpandedFolder(bool choose, bool intl)
    {
        bool wrapper = d3d9.Checked;
        string prefix = intl ? "launcher-laa-intl-" : "launcher-laa-";
        string label = intl ? L("INTL", "国际版") : L("JP", "日版");
        string preference = Path.Combine(build, prefix + (wrapper ? "d3d9.txt" : "native.txt"));
        try {
            string folder = !choose && File.Exists(preference) ? File.ReadAllText(preference).Trim() : null;
            if (folder == null || !File.Exists(Path.Combine(folder, "gta-vc.exe"))) {
                using (var picker = new FolderBrowserDialog {
                    Description = String.Format(L("Choose a separate {0} LAA game folder", "请选择单独的{0} LAA 游戏目录"), label) +
                        (wrapper ? " (d3d8to9)" : " (D3D8)"), ShowNewFolderButton = false }) {
                    if (picker.ShowDialog(this) != DialogResult.OK) return null;
                    folder = picker.SelectedPath;
                }
            }
            if (!File.Exists(Path.Combine(folder, "gta-vc.exe")) ||
                File.Exists(Path.Combine(folder, "d3d8.dll")) != wrapper) {
                ShowProblem(L("Check the LAA folder and d3d8to9 option.", "请检查 LAA 目录和 d3d8to9 选项。"));
                return null;
            }
            File.WriteAllText(preference, folder);
            return folder;
        } catch (Exception ex) { ShowProblem(ex.Message); return null; }
    }

    private void StartSelected()
    {
        if (!launch.Enabled || selected == null)
            return;
        var action = Mode;
        var args = new List<string> { "-FromRun", selected.Folder, "-Movie", selected.FileName };
        if (recordedActions.Enabled && recordedActions.Checked) args.Add("-RecordedActions");
        if (action == LaunchMode.Verify)
            args.AddRange(new[] { "-PrepareOnly", "-FromFrameZero", "-Retake", "-MissionAudioClock" });
        if (action == LaunchMode.Verify && assistedReplay.Checked)
            args.Add("-AssistedReplay");
        if (action != LaunchMode.Replay)
            args.AddRange(new[] { "-PreviewFrame", ((int)frame.Value).ToString(CultureInfo.InvariantCulture) });
        if (action == LaunchMode.Retake)
        {
            args.Add("-Retake");
            if (dialogue.Checked)
                args.Add("-MissionAudioClock");
        }
        bool fromPoint = action == LaunchMode.Replay && checkpointPicker.SelectedItem is PointChoice;
        if (fromPoint) args.AddRange(new[] { "-ReplayCheckpoint", ((PointChoice)checkpointPicker.SelectedItem).Frame.ToString(CultureInfo.InvariantCulture) });
        int length = action == LaunchMode.Replay ? selected.Frames : (int)frame.Value;
        if (action != LaunchMode.Preview && (fromPoint || action == LaunchMode.Verify || length > 1000 || batch.Value < 1000))
            args.AddRange(new[] { "-BatchFrames", ((int)batch.Value).ToString(CultureInfo.InvariantCulture) });
        bool useExpanded = action == LaunchMode.Verify && expanded.Checked;
        if (useExpanded) args.Add("-ExpandedAddressSpace");
        if (d3d9.Checked && (action == LaunchMode.Replay || action == LaunchMode.Verify))
        {
            var folder = useExpanded ? ExpandedFolder(false, selected.IsIntl) : ResolveD3D9Folder();
            if (folder == null) return;
            args.AddRange(new[] { "-GameDirectory", folder, "-AllowUserSettingsChange" });
            if (CrossPluginReplay) args.Add("-AllowPluginChanges");
        }
        else
        {
            if (useExpanded) {
                var folder = ExpandedFolder(false, selected.IsIntl);
                if (folder == null) return;
                args.AddRange(new[] { "-GameDirectory", folder });
            }
            else if (selected.GameVersion == "INTL 1.0" || selected.GameVersion == "JP 2004")
            {
                string targetMissing = installs.MissingGameFile(selected.IsIntl, L, OptionalPatches);
                if (targetMissing != null)
                {
                    ShowProblem(targetMissing);
                    return;
                }
                args.AddRange(new[] { "-GameDirectory", installs.GameDirectoryFor(selected.IsIntl) });
            }
            if (allowSettings.Checked && !(recordedActions.Enabled && recordedActions.Checked))
                args.Add("-AllowUserSettingsChange");
            if (CrossPluginReplay && (action == LaunchMode.Replay || action == LaunchMode.Verify) && allowPlugins.Checked)
                args.Add("-AllowPluginChanges");
        }
        if (traceMission.Checked)
            args.Add("-TraceMission");
        StartGame(args, fromPoint ?
            L("In gameplay, press Insert. The selected checkpoint loads automatically.", "进入游戏后按 Insert，自动读取所选检查点。") :
            action == LaunchMode.Retake ?
            L("In gameplay, press Insert. If the retake stays waiting, press F8 and F9.", "进入游戏后按 Insert 冻结。若仍在等待续录，请按 F8、F9。") :
            L("In gameplay, freeze with Insert, then press F8 and F9 to start playback.", "进入游戏后，按 Insert 冻结，再按 F8、F9 开始回放。"));
    }

    private string PromptRecordingName(string title, string defaultName)
    {
        using (var dialog = new Form { Text = title, Font = Font, FormBorderStyle = FormBorderStyle.FixedDialog,
            StartPosition = FormStartPosition.CenterParent, ClientSize = new Size(420, 113), MinimizeBox = false, MaximizeBox = false, ShowInTaskbar = false })
        using (var name = new TextBox { Text = defaultName, MaxLength = 100, Location = new Point(14, 14), Width = 392, AccessibleName = L("Recording name", "录像名称") })
        using (var ok = new Button { Text = L("Start", "开始"), Location = new Point(205, 60), Width = 94, DialogResult = DialogResult.OK })
        using (var cancel = new Button { Text = L("Cancel", "取消"), Location = new Point(312, 60), Width = 94, DialogResult = DialogResult.Cancel })
        {
            dialog.Controls.AddRange(new Control[] { name, ok, cancel });
            dialog.AcceptButton = ok;
            dialog.CancelButton = cancel;
            dialog.AutoScaleDimensions = new SizeF(96, 96);
            dialog.AutoScaleMode = AutoScaleMode.Dpi;
            name.SelectAll();
            if (dialog.ShowDialog(this) != DialogResult.OK)
                return null;
            return String.IsNullOrWhiteSpace(name.Text) ? defaultName : name.Text.Trim();
        }
    }

    private void StartNewRecording()
    {
        bool useIntl = installs.PreferIntl();
        string defaultName = (useIntl ? "INTL " : "JP ") + DateTime.Now.ToString("yyyy-MM-dd HH:mm");
        string recName = PromptRecordingName(L("New recording name", "新建录像名称"), defaultName);
        if (recName == null)
            return;
        string missing = installs.MissingGameFile(useIntl, L, OptionalPatches);
        var args = new List<string> { "-RecordMovie", "-RecordingName", recName };
        if (missing == null)
            args.AddRange(new[] { "-GameDirectory", installs.GameDirectoryFor(useIntl) });
        if (traceMission.Checked)
            args.Add("-TraceMission");
        StartGame(args, L("In gameplay, freeze with Insert, then click Record from here in the timeline.", "进入游戏后，按 Insert 冻结，再点击时间轴中的“从此处录制”。"));
    }

    private static bool? DetectExeIsIntl(string gameFolder)
    {
        try
        {
            string exePath = Path.Combine(gameFolder, "gta-vc.exe");
            if (!File.Exists(exePath)) return null;
            using (var stream = File.OpenRead(exePath))
            using (var reader = new BinaryReader(stream))
            {
                if (stream.Length < 64 || reader.ReadUInt16() != 0x5A4D) return null;
                stream.Seek(60, SeekOrigin.Begin);
                int pe = reader.ReadInt32();
                if (pe < 64 || pe > stream.Length - 24) return null;
                stream.Seek(pe, SeekOrigin.Begin);
                if (reader.ReadUInt32() != 0x4550) return null;
                reader.ReadUInt16(); // machine
                reader.ReadUInt16(); // sections
                uint timestamp = reader.ReadUInt32();
                if (timestamp == 0x504D6947u) return true;
                if (timestamp == 0x40758BC6u) return false;
            }
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
        return null;
    }

    private static bool HasLocalUserFiles(string gameDirectory)
    {
        return !String.IsNullOrWhiteSpace(gameDirectory) &&
            File.Exists(Path.Combine(gameDirectory, "dinput8.dll")) &&
            File.Exists(Path.Combine(gameDirectory, "zz_VC-LocalUserFiles.asi"));
    }

    private string CheckUserSettingsVersion(bool launchIntl, string gameDirectory)
    {
        bool local = HasLocalUserFiles(gameDirectory);
        string settingsFolder = local
            ? Path.Combine(gameDirectory, "userfiles")
            : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "GTA Vice City User Files");
        string setPath = Path.Combine(settingsFolder, "gta_vc.set");
        string locationEn = local ? settingsFolder : @"Documents\GTA Vice City User Files";
        string locationZh = local ? settingsFolder : @"文档\GTA Vice City User Files";
        if (!File.Exists(setPath))
            return null;
        try
        {
            byte[] raw = File.ReadAllBytes(setPath);
            if (raw.Length < 1700)
                return null;
            int lang = raw[raw.Length - 4];
            if (launchIntl && lang == 5)
                return String.Format(
                    L("Launch blocked: \"{0}\" contains JP 2004 settings (language byte 5), which are incompatible with INTL 1.0.\n\nReplace or move gta_vc.set under {1} before launching INTL.",
                      "已阻止启动：“{0}”包含日版（JP 2004）设置（语言字节 5），与国际版（INTL 1.0）不兼容。\n\n请在启动国际版前替换或移走“{2}”中的 gta_vc.set。"),
                    setPath, locationEn, locationZh);
            if (!launchIntl && lang >= 0 && lang <= 4)
                return String.Format(
                    L("Launch blocked: \"{0}\" contains INTL 1.0 settings (language byte {1}), which are incompatible with JP 2004.\n\nReplace or move gta_vc.set under {2} before launching JP.",
                      "已阻止启动：“{0}”包含国际版（INTL 1.0）设置（语言字节 {1}），与日版（JP 2004）不兼容。\n\n请在启动日版前替换或移走“{3}”中的 gta_vc.set。"),
                    setPath, lang, locationEn, locationZh);
        }
        catch (IOException error) { return error.Message; }
        catch (UnauthorizedAccessException error) { return error.Message; }
        return null;
    }

    private static IEnumerable<string> InstalledPluginPaths(string gameDirectory)
    {
        // Keep discovery in sync with Get-PluginFiles in launch-jp.ps1.
        var comparer = StringComparer.OrdinalIgnoreCase;
        var binaries = new HashSet<string>(new[] { ".asi", ".dll", ".cxx" }, comparer);
        var configs = new HashSet<string>(new[] { ".ini", ".cfg", ".json", ".toml", ".xml", ".yaml", ".yml" }, comparer);
        var defaultConfigs = new HashSet<string>(new[] { "global.ini", "wndmode.ini", "SpeedrunSilentPatchVC.ini" }, comparer);
        var root = Directory.GetFiles(gameDirectory);
        var binaryNames = new HashSet<string>(root.Where(path => binaries.Contains(Path.GetExtension(path)))
            .Select(Path.GetFileNameWithoutExtension), comparer);
        foreach (string path in root)
        {
            string extension = Path.GetExtension(path);
            if (binaries.Contains(extension) || defaultConfigs.Contains(Path.GetFileName(path)) ||
                (configs.Contains(extension) && binaryNames.Contains(Path.GetFileNameWithoutExtension(path))))
                yield return path;
        }
        foreach (string folder in new[] { "scripts", "plugins", "update", "modloader" })
        {
            string directory = Path.Combine(gameDirectory, folder);
            if (!Directory.Exists(directory))
                continue;
            foreach (string path in Directory.EnumerateFiles(directory, "*", SearchOption.AllDirectories))
            {
                string extension = Path.GetExtension(path);
                if (binaries.Contains(extension) || configs.Contains(extension))
                    yield return path;
            }
        }
    }

    private string FindOpeningClock()
    {
        var serializer = new JavaScriptSerializer();
        var patchHashes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var pluginHashes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        string activeGameDir = installs.GameDirectoryFor(installs.PreferIntl());
        string expectedExeHash = null;
        if (!String.IsNullOrWhiteSpace(activeGameDir) && File.Exists(Path.Combine(activeGameDir, "gta-vc.exe")))
        {
            using (var sha = SHA256.Create())
            using (var fs = File.OpenRead(Path.Combine(activeGameDir, "gta-vc.exe")))
                expectedExeHash = BitConverter.ToString(sha.ComputeHash(fs)).Replace("-", "");
        }
        if (OptionalPatches && !String.IsNullOrWhiteSpace(activeGameDir) && Directory.Exists(activeGameDir))
        {
            string gameDirectory = Path.GetFullPath(activeGameDir);
            int relativeOffset = gameDirectory.TrimEnd(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar).Length + 1;
            using (var sha256 = SHA256.Create())
            {
                foreach (string path in InstalledPluginPaths(gameDirectory))
                {
                    string name = path.Substring(relativeOffset);
                    if (String.Equals(name, "Mss32.dll", StringComparison.OrdinalIgnoreCase))
                        continue;
                    var hashes = PatchFiles.Contains(name, StringComparer.OrdinalIgnoreCase) ? patchHashes : pluginHashes;
                    using (var file = File.OpenRead(path))
                        hashes.Add(name, BitConverter.ToString(sha256.ComputeHash(file)).Replace("-", ""));
                }
            }
        }
        foreach (string candidate in Directory.EnumerateFiles(build, "fresh-*.log", SearchOption.AllDirectories)
                     .OrderByDescending(File.GetLastWriteTime))
        {
            string manifest = Path.Combine(Path.GetDirectoryName(candidate), "manifest.json");
            if (!File.Exists(manifest))
                continue;
            try
            {
                var info = serializer.Deserialize<Dictionary<string, object>>(File.ReadAllText(manifest));
                object files;
                var gameFiles = info.TryGetValue("GameFiles", out files) ? files as Dictionary<string, object> : null;
                if (expectedExeHash != null && (gameFiles == null || !gameFiles.ContainsKey("gta-vc.exe") ||
                    !String.Equals(gameFiles["gta-vc.exe"] as string, expectedExeHash, StringComparison.OrdinalIgnoreCase)))
                    continue;
                if (OptionalPatches)
                {
                    if (gameFiles == null || PatchFiles.Any(name => gameFiles.ContainsKey(name) != patchHashes.ContainsKey(name)))
                        continue;
                    if (patchHashes.Any(patch => !String.Equals(patch.Value, gameFiles[patch.Key] as string, StringComparison.OrdinalIgnoreCase)))
                        continue;
                    object plugins;
                    var recorded = info.TryGetValue("PluginFiles", out plugins) ? plugins as Dictionary<string, object> : null;
                    if ((recorded == null ? 0 : recorded.Count) != pluginHashes.Count ||
                        (recorded != null && recorded.Any(plugin => !pluginHashes.ContainsKey(plugin.Key) ||
                            !String.Equals(pluginHashes[plugin.Key], plugin.Value as string, StringComparison.OrdinalIgnoreCase))))
                        continue;
                }
                if (!info.ContainsKey("OpeningRetakeFrame") && info.ContainsKey("OpeningTest") && Equals(info["OpeningTest"], true) &&
                    info.ContainsKey("OpeningSkipFrame") && Equals(info["OpeningSkipFrame"], 17) &&
                    File.ReadLines(candidate).Any(line => line == "playback frames=300 verified=300 expected=300 error=0"))
                    return candidate;
            }
            catch (IOException) { }
            catch (ArgumentException) { }
        }
        return null;
    }

    private void StartOpening()
    {
        bool useIntl = installs.PreferIntl();
        string clock;
        try { clock = FindOpeningClock(); }
        catch (IOException error) { ShowProblem(error.Message); return; }
        catch (UnauthorizedAccessException error) { ShowProblem(error.Message); return; }
        if (clock == null)
        {
            using (var browse = new OpenFileDialog { Title = L("Choose the verified NoSSU opening clock log", "选择已验证的 NoSSU 开局计时日志"),
                InitialDirectory = build, Filter = L("Opening clock logs (*.log)|*.log", "开局计时日志 (*.log)|*.log"), CheckFileExists = true })
            {
                if (browse.ShowDialog(this) != DialogResult.OK)
                    return;
                clock = browse.FileName;
            }
        }
        string defaultName = (useIntl ? "INTL Opening " : "JP Opening ") + DateTime.Now.ToString("yyyy-MM-dd HH:mm");
        string recName = PromptRecordingName(L("New NoSSU opening name", "新建 NoSSU 开局名称"), defaultName);
        if (recName == null)
            return;
        var args = new List<string> { "-OpeningTest", "-OpeningSkipFrame", "17", "-OpeningClockLog", clock,
            "-OpeningRetakeFrame", "0", "-TraceMission", "-RecordingName", recName };
        if (installs.MissingGameFile(useIntl, L, OptionalPatches) == null)
            args.AddRange(new[] { "-GameDirectory", installs.GameDirectoryFor(useIntl) });
        StartGame(args,
            L("The opening is frozen at frame 0. Click Record from here or Set start in the timeline.", "开局已冻结在第 0 帧。点击时间轴中的“从此处录制”或“设置起点”。"));
    }

    private async void StartGame(IEnumerable<string> arguments, string instructions)
    {
        if (launching || (installs.MissingFile(L, OptionalPatches) != null && !ConfigureInstalls(true)))
            return;
        var options = arguments.ToList();
        if (!options.Contains("-GameDirectory"))
            options.AddRange(new[] { "-GameDirectory", installs.GameDirectoryFor(installs.PreferIntl()) });
        string selectedGameDir = options[options.IndexOf("-GameDirectory") + 1];
        bool? exeIsIntl = DetectExeIsIntl(selectedGameDir);
        if (exeIsIntl.HasValue)
        {
            string setMismatch = CheckUserSettingsVersion(exeIsIntl.Value, selectedGameDir);
            if (setMismatch != null)
            {
                status.Text = L("Launch blocked due to gta_vc.set version mismatch.", "因 gta_vc.set 版本不匹配，已阻止启动。");
                ShowProblem(setMismatch);
                return;
            }
        }
        bool launchIntl = exeIsIntl ?? installs.PreferIntl();
        string providerProblem = installs.MissingSavestateFile(launchIntl, L);
        if (providerProblem != null)
        {
            ShowProblem(providerProblem);
            return;
        }
        options.AddRange(new[] { "-SavestateDirectory", installs.SavestateDirectoryFor(launchIntl) });
        if (installs.GameWindowStyle == "Framed" || installs.GameWindowStyle == "Borderless")
            options.AddRange(new[] { "-GameWindowStyle", installs.GameWindowStyle });
        if (installs.SetGameWindowPosition)
            options.AddRange(new[] { "-GameWindowX", installs.GameWindowX.ToString(CultureInfo.InvariantCulture),
                "-GameWindowY", installs.GameWindowY.ToString(CultureInfo.InvariantCulture) });
        if (hideFade.Checked)
            options.Add("-PreviewWithoutFade");
        if (replayPanels.Checked)
            options.Add("-ShowReplayPanels");
        if (lockStepCursor.Checked)
            options.Add("-LockCursorWhileStepping");
        options.Add(loader.Items.Count == 2 && loader.SelectedIndex == 0 ? "-VirtualizedLoader" : "-FallbackLoader");
        options.Add(diskCheckpointLoads.Checked ? "-DiskCheckpointLoads" : "-ReuseCheckpointGraphics");
        if (traffic.Checked) options.Add("-TrafficMonitor");
        if (traceScriptCommands.Checked)
            options.Add("-TraceScriptCommands");
        launching = true;
        UpdateActions();
        status.Text = L("Starting Vice City. Keep the game focused when it appears.", "正在启动游戏。游戏窗口出现后，请保持焦点。");
        try
        {
            var result = await Task.Run(() => RunLauncher(options));
            lastRun = result.RunDirectory;
            string gameFolder = options[options.IndexOf("-GameDirectory") + 1];
            if (options.Contains("-FromFrameZero"))
            {
                int target = Int32.Parse(options[options.IndexOf("-PreviewFrame") + 1], CultureInfo.InvariantCulture);
                await VerifyInBackground(lastRun, target, gameFolder);
                return;
            }
            status.Text = result.ControlReady ? instructions : L("The controller did not confirm startup. Check the last run folder.", "控制器未确认启动。请查看上次运行文件夹中的日志。");
            if (result.ControlReady) OpenRoadView(gameFolder);
            if (result.ControlReady && result.SettingsChanged)
                status.Text = L("Settings differ. ", "游戏设置与录像不同。 ") + status.Text;
            if (result.ControlReady && result.PluginsChanged)
                status.Text = L("Plugins differ. ", "插件与录像不同。 ") + status.Text;
        }
        catch (Exception error)
        {
            status.Text = L("Launch failed.", "启动失败。");
            ShowProblem(error.Message);
        }
        finally
        {
            launching = false;
            if (!IsDisposed)
                UpdateActions();
        }
    }

    // Use physical pixels for the game and panels without changing Windows settings.
    private static void ConfigureGameDpi(ProcessStartInfo start)
    {
        string layers = start.EnvironmentVariables["__COMPAT_LAYER"] ?? "";
        if (layers.IndexOf("HIGHDPIAWARE", StringComparison.OrdinalIgnoreCase) < 0 &&
            layers.IndexOf("DPIUNAWARE", StringComparison.OrdinalIgnoreCase) < 0)
            start.EnvironmentVariables["__COMPAT_LAYER"] = (layers + " HIGHDPIAWARE").Trim();
    }

    [System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
    private static extern IntPtr FindWindow(string windowClass, string title);

    private void OpenRoadView(string gameFolder)
    {
        if (!roadView.Checked || FindWindow("VCTASRoadView", "Vice City TAS  |  Road View") != IntPtr.Zero) return;
        try {
            string viewer = Path.Combine(build, "RoadView.exe");
            if (!File.Exists(viewer)) throw new FileNotFoundException(viewer);
            using (Process.Start(new ProcessStartInfo(viewer, Quote(gameFolder) + " --panel") {
                UseShellExecute = false, WorkingDirectory = build
            })) { }
        } catch (Exception ex) {
            status.Text = L("Road View unavailable. ", "无法启动道路视角。") + ex.Message + " " + status.Text;
        }
    }

    private async Task VerifyInBackground(string folder, int target, string gameFolder)
    {
        string script = Path.GetFullPath(Path.Combine(build, "..", "verify-recovery.ps1"));
        var args = new[] { "-NoLogo", "-NoProfile", "-NonInteractive", "-File", script,
            "-RunDirectory", folder, "-Target", target.ToString(CultureInfo.InvariantCulture), "-BackgroundVerify" };
        var start = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, @"WindowsPowerShell\v1.0\powershell.exe"),
            String.Join(" ", args.Select(Quote))) {
            WorkingDirectory = Path.GetDirectoryName(script), UseShellExecute = false, CreateNoWindow = true,
            RedirectStandardOutput = true, RedirectStandardError = true
        };
        start.EnvironmentVariables["VCTAS_UI_LANGUAGE"] = NativeLanguage;
        ConfigureGameDpi(start);
        using (var process = Process.Start(start))
        {
            var errors = process.StandardError.ReadToEndAsync();
            string line;
            while ((line = await process.StandardOutput.ReadLineAsync()) != null)
            {
                if (line.StartsWith("Background verification ready")) {
                    OpenRoadView(gameFolder);
                    status.Text = L("Verifying in background. You can switch apps now.", "后台校验已就绪，可以切换窗口。");
                }
                if (line.StartsWith("movie batch verification"))
                    status.Text = L("Background check. ", "后台校验中。") + line;
            }
            await Task.Run(() => process.WaitForExit());
            string error = await errors;
            if (process.ExitCode != 0)
                throw new InvalidOperationException(L("Verification stopped. Check the run logs.", "校验停止，请查看日志。") + "\n" + folder + "\n" + error);
            status.Text = L("Verified through frame ", "已校验至帧 ") + target;
        }
    }

    private LaunchResult RunLauncher(IEnumerable<string> arguments)
    {
        string script = Path.GetFullPath(Path.Combine(build, "..", "launch-jp.ps1"));
        string powershell = Path.Combine(Environment.SystemDirectory, @"WindowsPowerShell\v1.0\powershell.exe");
        var args = new[] { "-NoLogo", "-NoProfile", "-NonInteractive", "-File", script, "-ResultJson" }.Concat(arguments);
        var start = new ProcessStartInfo(powershell, String.Join(" ", args.Select(Quote))) {
            WorkingDirectory = Path.GetDirectoryName(script), UseShellExecute = false, CreateNoWindow = true,
            RedirectStandardOutput = true, RedirectStandardError = true,
            StandardOutputEncoding = Encoding.UTF8, StandardErrorEncoding = Encoding.UTF8
        };
        start.EnvironmentVariables["VCTAS_UI_LANGUAGE"] = NativeLanguage;
        ConfigureGameDpi(start);
        using (var process = Process.Start(start))
        {
            var output = new ConcurrentQueue<string>();
            var errors = new ConcurrentQueue<string>();
            var result = new TaskCompletionSource<string>();
            var errorClosed = new TaskCompletionSource<bool>();
            process.OutputDataReceived += delegate(object sender, DataReceivedEventArgs line) {
                if (line.Data == null)
                    result.TrySetResult(null);
                else if (line.Data.StartsWith("{\"Game\":", StringComparison.Ordinal))
                    result.TrySetResult(line.Data);
                else
                    output.Enqueue(line.Data);
            };
            process.ErrorDataReceived += delegate(object sender, DataReceivedEventArgs line) {
                if (line.Data == null)
                    errorClosed.TrySetResult(true);
                else
                    errors.Enqueue(line.Data);
            };
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
            // The game can inherit the pipe. Wait for the script and its result line, without waiting for pipe EOF.
            if (!process.WaitForExit(120000))
                throw new InvalidOperationException(L("The JP launcher did not finish starting the game within two minutes.", "两分钟内未完成日版游戏的启动。"));
            if (process.ExitCode == 0 && result.Task.Wait(2000) && result.Task.Result != null)
                return new JavaScriptSerializer().Deserialize<LaunchResult>(result.Task.Result);

            errorClosed.Task.Wait(400);
            string error = String.Join(Environment.NewLine, errors.IsEmpty ? output.ToArray() : errors.ToArray()).Trim();
            // PowerShell can reject a script before it sets UTF-8. Its policy markers are ASCII.
            if (error.IndexOf("about_Execution_Policies", StringComparison.OrdinalIgnoreCase) >= 0 &&
                error.IndexOf("UnauthorizedAccess", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                error = L(
                    "Windows PowerShell blocked a TAS script.\n\n" +
                    "If you trust this download, right-click the original ZIP, open Properties, and select Unblock. " +
                    "Extract it to a fresh local folder and open the launcher again.\n\n" +
                    "If there is no Unblock option, or the error persists, run Get-ExecutionPolicy -List in Windows PowerShell. " +
                    "See the troubleshooting section of README.md.",
                    "Windows PowerShell 阻止了 TAS 启动脚本。\n\n" +
                    "如果确认下载来源可信，请右键点击原始 ZIP 压缩包，打开「属性」，勾选「解除锁定」，然后点「应用」。" +
                    "重新解压到新的本地文件夹，再打开启动器。\n\n" +
                    "如果没有「解除锁定」选项，或仍然报错，请在 Windows PowerShell 中运行 Get-ExecutionPolicy -List，" +
                    "并参阅 README.zh-CN.md 中的故障排查说明。");
            }
            throw new InvalidOperationException(error.Length == 0 ? L("The JP launcher returned no result.", "日版启动脚本未返回结果。") : error);
        }
    }

    // Quote one Windows command-line argument. Paths are passed to -File as values.
    private static string Quote(string value)
    {
        var result = new StringBuilder("\"");
        int slashes = 0;
        foreach (char ch in value)
        {
            if (ch == '\\')
            {
                ++slashes;
                continue;
            }
            result.Append('\\', ch == '"' ? slashes * 2 + 1 : slashes).Append(ch);
            slashes = 0;
        }
        return result.Append('\\', slashes * 2).Append('"').ToString();
    }

    private void ShowProblem(string text)
    {
        MessageBox.Show(this, text, Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
    }
}
