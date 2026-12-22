// Drives build\LightAPOTest.exe (scripts\build.bat ui-test) the way a screen reader and a
// keyboard would. That copy has its own window, mutex, registry key and data folder.
// These tests never record audio and never press what changes Windows or the sound card:
// MPO, front panel popup, Start with Windows, and the Microphone and Connectors controls.
// They run on a separate, invisible Windows desktop, so the real mouse and keyboard cannot
// disturb them and no window appears. Add --visible to watch them on the normal desktop.
using System.Diagnostics;
using System.Drawing;
using System.Runtime.InteropServices;
using FlaUI.Core.AutomationElements;
using FlaUI.Core.Definitions;
using FlaUI.Core.Tools;
using FlaUI.UIA3;
using Microsoft.Win32;

static class Program
{
    const string RegKey = @"Software\LightAPOTest";
    static readonly Stopwatch clock = Stopwatch.StartNew();
    static string shots = "";
    static int failures;
    static IntPtr hwnd;
    static AutomationElement window = null!;

    static void Check(bool ok, string name)
    {
        Console.WriteLine($"{(ok ? "PASS" : "FAIL")} {name} ({clock.ElapsedMilliseconds} ms)");
        clock.Restart();
        if (ok)
            return;
        failures++;
        var input = new Native.LastInput { Size = 8 };
        Native.GetLastInputInfo(ref input);
        Native.GetCursorPos(out var cursor);
        Native.Point corner = default;
        Native.ClientToScreen(hwnd, ref corner);
        Console.WriteLine($"     last real input {Environment.TickCount - (int)input.Time} ms ago, cursor {cursor.X},{cursor.Y}, " +
                          $"window at {corner.X},{corner.Y}, focused {Native.GetForegroundWindow() == hwnd}");
        if (Native.IsWindow(hwnd))
            Shot(Path.Combine(shots, $"failure-{failures}.png")).Dispose();
    }

    static bool Until(Func<bool> condition) =>
        Retry.WhileFalse(condition, TimeSpan.FromSeconds(3), TimeSpan.FromMilliseconds(50),
                         ignoreException: true).Result;

    static AutomationElement Find(string id) =>
        Retry.WhileNull(() => window.FindFirstChild(id), TimeSpan.FromSeconds(3),
                        TimeSpan.FromMilliseconds(50)).Result
        ?? throw new InvalidOperationException("control not found: " + id);

    // Everything the app describes; the title bar comes from Windows.
    static AutomationElement[] Controls() =>
        window.FindAllChildren().Where(c => c.ControlType != ControlType.TitleBar).ToArray();

    static double Value(string id) => Find(id).Patterns.RangeValue.Pattern.Value.Value;
    static ToggleState State(string id) => Find(id).Patterns.Toggle.Pattern.ToggleState.Value;
    static void Press(int key) => Native.PostMessage(hwnd, 0x100, key, 1);
    static bool OnPage(string title) => Until(() => Find("title").Name == title);

    static Bitmap Shot(string? file = null)
    {
        Native.GetClientRect(hwnd, out var r);
        var image = new Bitmap(r.Right, r.Bottom);
        using (var g = Graphics.FromImage(image))
        {
            var dc = g.GetHdc();
            Native.PrintWindow(hwnd, dc, 3);
            g.ReleaseHdc(dc);
        }
        if (file != null)
            image.Save(file);
        return image;
    }

    static int Different(Bitmap a, Bitmap b, Rectangle area)
    {
        int count = 0;
        for (int y = area.Top; y < area.Bottom; y += 3)
            for (int x = area.Left; x < area.Right; x += 3)
                if (a.GetPixel(x, y) != b.GetPixel(x, y))
                    count++;
        return count;
    }

    static int Main(string[] args)
    {
        string root = Path.GetFullPath(args.FirstOrDefault(a => !a.StartsWith("--")) ?? ".");
        if (!args.Contains("--visible"))
        {
            string self = $"\"{Environment.ProcessPath}\" ";
            if (Path.GetFileNameWithoutExtension(Environment.ProcessPath) == "dotnet")
                self += $"\"{typeof(Program).Assembly.Location}\" ";
            return Native.RunOnHiddenDesktop(self + $"\"{root}\" --visible");
        }
        string exe = Path.Combine(root, "build", "LightAPOTest.exe");
        shots = Path.Combine(root, "build", "ui-shots");
        string data = Path.Combine(Path.GetTempPath(), "LightAPOTest-" + Guid.NewGuid().ToString("N"));
        string config = Path.Combine(data, "LightAPO", "config.txt");
        string profiles = Path.Combine(data, "LightAPO", "profiles");
        Directory.CreateDirectory(shots);
        Directory.CreateDirectory(profiles);
        File.Copy(Path.Combine(root, "resources", "default_config.txt"), config);
        foreach (string file in Directory.GetFiles(Path.Combine(root, "resources", "profiles"), "*.txt"))
            File.Copy(file, Path.Combine(profiles, Path.GetFileName(file)));
        Registry.CurrentUser.DeleteSubKeyTree(RegKey, false);
        using (var key = Registry.CurrentUser.CreateSubKey(RegKey))
            key.SetValue("UpdateCheckEnabled", 0, RegistryValueKind.DWord); // no network in tests

        var start = new ProcessStartInfo(exe) { UseShellExecute = false };
        start.Environment["ProgramData"] = data;
        using var app = Process.Start(start)!;
        try
        {
            Run(app, config);
        }
        catch (Exception e)
        {
            Check(false, "unexpected error: " + e.Message);
        }
        finally
        {
            if (!app.HasExited)
                app.Kill();
            app.WaitForExit();
            Registry.CurrentUser.DeleteSubKeyTree(RegKey, false);
            Directory.Delete(data, true);
        }
        Console.WriteLine(failures == 0 ? "UI_TESTS_OK" : $"{failures} UI test(s) failed");
        return failures == 0 ? 0 : 1;
    }

    static void Run(Process app, string config)
    {
        // Shares the file fully, so that reading it here never gets in the way of the app.
        string Config()
        {
            using var file = new FileStream(config, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            return new StreamReader(file).ReadToEnd();
        }
        bool Saved(string line) => Until(() => Config().Split('\n').Contains(line));

        Until(() => (hwnd = Native.FindWindow("LightAPOTestWindow", null)) != IntPtr.Zero);
        Check(hwnd != IntPtr.Zero, "the app opens");
        using var automation = new UIA3Automation();
        automation.NativeAutomation2.AutoSetFocus = 0; // pressing a control must not wait for the focus
        window = automation.FromHandle(hwnd);
        Native.GetClientRect(hwnd, out var client);
        double scale = client.Right / 960.0;
        Native.Point origin = default;
        Native.ClientToScreen(hwnd, ref origin);
        var area = new Rectangle(origin.X, origin.Y, client.Right, client.Bottom);
        int At(double logical) => (int)Math.Round(logical * scale);

        // What a screen reader finds on the main page.
        var controls = Controls();
        Check(controls.Count(c => c.AutomationId.StartsWith("band-")) == 31, "all 31 bands are visible to Windows");
        Check(controls.All(c => c.Name.Length > 0), "every control has a name");
        Check(controls.Select(c => c.AutomationId).Distinct().Count() == controls.Length, "every control has its own id");
        Check(controls.All(c => area.Contains(c.BoundingRectangle)), "every control is inside the window");
        var band = Find("band-1000");
        var middle = band.BoundingRectangle;
        Check(Native.WindowFromPoint(new Native.Point { X = middle.X + middle.Width / 2, Y = middle.Y + middle.Height / 2 }) != hwnd ||
              automation.FromPoint(new Point(middle.X + middle.Width / 2, middle.Y + middle.Height / 2)).AutomationId == "band-1000",
              "the control under a point is the right one");
        Shot(Path.Combine(shots, "main.png")).Dispose();

        // Values and buttons.
        Check(!Find("save").IsEnabled, "Save is disabled without changes");
        Find("preamp").Patterns.RangeValue.Pattern.SetValue(-3);
        Check(Saved("preamp_db=-3"), "a new preamp value reaches the config file");
        Check(Until(() => Find("save").IsEnabled), "Save is enabled after a change");
        bool refused = false;
        try { Find("preamp").Patterns.RangeValue.Pattern.SetValue(1000); } catch { refused = true; }
        Check(refused && Value("preamp") == -3, "a value outside the range is refused");
        Find("eq").Patterns.Toggle.Pattern.Toggle();
        Check(Until(() => State("eq") == ToggleState.Off) && Saved("enabled=0"), "the equalizer turns off");
        Find("eq").Patterns.Toggle.Pattern.Toggle();
        Check(Until(() => State("eq") == ToggleState.On) && Saved("enabled=1"), "the equalizer turns on again");

        using (new FileStream(config, FileMode.Open, FileAccess.Read, FileShare.Read))
        {
            Find("eq").Patterns.Toggle.Pattern.Toggle();
            Thread.Sleep(80);
        }
        Check(Saved("enabled=0"), "a change is saved even if another program was reading the file");
        Find("eq").Patterns.Toggle.Pattern.Toggle();
        Check(Saved("enabled=1"), "the equalizer is on for the next checks");

        // Screen readers hear changes made with the mouse.
        int events = 0;
        using (Find("preamp").RegisterPropertyChangedEvent(TreeScope.Element, (_, _, _) => events++,
                   automation.PropertyLibrary.RangeValue.Value))
        {
            Native.SendMessage(hwnd, 0x20A, 120 << 16, Native.Pack(origin.X + At(500), origin.Y + At(100)));
            Check(Until(() => events > 0) && Value("preamp") > -3, "the mouse wheel changes a value and announces it");
        }

        // Keyboard only: arrows inside the bands, Tab to the next controls, Space to press.
        band.Focus();
        Press(0x26);
        Check(Until(() => Value("band-1000") == 0.5), "Up raises the focused band");
        Press(0x27);
        Press(0x28);
        Check(Until(() => Value("band-1250") == -0.5) && Value("band-1000") == 0.5, "Right moves to the next band and Down lowers it");
        Thread.Sleep(100);
        Shot(Path.Combine(shots, "main-focus.png")).Dispose();
        var clip = State("auto-clip");
        Press(0x09);
        Press(0x09);
        Press(0x20);
        Check(Until(() => State("auto-clip") != clip), "Tab and Space reach and press Auto clip");

        // Settings page: hover, switches and going back.
        Find("settings").Patterns.Invoke.Pattern.Invoke();
        Check(OnPage("More"), "the settings page opens");
        Bitmap Hover(double x, double y)
        {
            Native.SendMessage(hwnd, 0x200, 0, Native.Pack(At(x), At(y)));
            Native.UpdateWindow(hwnd);
            return Shot();
        }
        var list = Rectangle.FromLTRB(At(30), At(162), At(930), At(600));
        using (Bitmap none = Hover(5, 5), row = Hover(300, 240), above = Hover(300, 140))
        {
            Check(Different(none, row, list) > 100, "hovering a row highlights it");
            Check(Different(none, above, list) == 0, "hovering above the list highlights nothing");
        }
        Find("setting-6003").Patterns.Toggle.Pattern.Toggle();
        Check(Until(() => State("setting-6003") == ToggleState.On), "Always on top turns on");
        Find("setting-6003").Patterns.Toggle.Pattern.Toggle();
        Check(Until(() => State("setting-6003") == ToggleState.Off), "Always on top turns off");
        Shot(Path.Combine(shots, "settings.png")).Dispose();
        foreach (var (id, title) in new[] { ("microphone", "Microphone"), ("connectors", "Connectors") })
        {
            Find(id).Patterns.Invoke.Pattern.Invoke();
            Check(OnPage(title), title + " opens");
            Check(Controls().All(c => c.Name.Length > 0), title + " controls have names");
            Shot(Path.Combine(shots, id + ".png")).Dispose();
            Press(0x1B);
            Check(OnPage("More"), "Esc goes back from " + title);
        }
        Press(0x1B);
        Check(Until(() => window.FindFirstChild("preamp") != null), "Esc goes back to the main page");

        // Window behavior.
        Native.SendMessage(hwnd, 0x112, 0xF020, 0);
        Check(Until(() => Native.IsIconic(hwnd)) && Native.IsWindowVisible(hwnd), "minimize goes to the taskbar");
        Native.SendMessage(hwnd, 0x112, 0xF120, 0);
        Check(Until(() => !Native.IsIconic(hwnd)) && Native.IsWindowVisible(hwnd), "restore brings the window back");
        Native.SendMessage(hwnd, 0x10, 0, 0);
        Check(Until(() => !Native.IsWindowVisible(hwnd)) && !app.HasExited, "close goes to the tray");
        string before = Config();
        Native.SendMessage(hwnd, 0x20A, 120 << 16, Native.Pack(origin.X + At(500), origin.Y + At(100)));
        Native.SendMessage(hwnd, 0x16, 1, 0);
        Check(Config() != before, "a change made just before shutdown is saved");
        Native.PostMessage(hwnd, 0x111, 2002, 0);
        Check(app.WaitForExit(5000) && app.ExitCode == 0, "the quit command used by Setup closes the app");
        Console.WriteLine($"     processor time used by the app: {app.TotalProcessorTime.TotalMilliseconds:F0} ms");
    }
}

static class Native
{
    public struct Point { public int X, Y; }
    public struct LastInput { public int Size; public uint Time; }
    [DllImport("user32.dll")] public static extern bool GetLastInputInfo(ref LastInput info);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out Point p);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string cls, string? title);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, int msg, nint wp, nint lp);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, int msg, nint wp, nint lp);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out Rect r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref Point p);
    [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(Point p);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool UpdateWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    public static nint Pack(int x, int y) => (y << 16) | (x & 0xFFFF);

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo
    {
        public int Size;
        public string? Reserved, Desktop, Title;
        public int X, Y, Width, Height, CharsX, CharsY, Fill, Flags;
        public short Show, Reserved2Size;
        public IntPtr Reserved2, Input, Output, Error;
    }
    struct ProcessInfo { public IntPtr Process, Thread; public int ProcessId, ThreadId; }
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcess(string? app, System.Text.StringBuilder command, IntPtr processSecurity, IntPtr threadSecurity,
        bool inherit, int flags, IntPtr environment, string? folder, ref StartupInfo startup, out ProcessInfo info);
    [DllImport("kernel32.dll")] static extern int WaitForSingleObject(IntPtr handle, int milliseconds);
    [DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr process, out int code);
    [DllImport("kernel32.dll")] static extern IntPtr GetStdHandle(int which);
    [DllImport("kernel32.dll")] static extern bool SetHandleInformation(IntPtr handle, int mask, int flags);

    public static int RunOnHiddenDesktop(string command)
    {
        IntPtr desktop = CreateDesktop("LightAPOTest", 0, 0, 0, 0x10000000, 0); // GENERIC_ALL
        if (desktop == 0)
            throw new System.ComponentModel.Win32Exception();
        IntPtr output = GetStdHandle(-11), error = GetStdHandle(-12);
        SetHandleInformation(output, 1, 1);
        SetHandleInformation(error, 1, 1);
        var startup = new StartupInfo { Size = Marshal.SizeOf<StartupInfo>(), Desktop = "LightAPOTest", Flags = 0x100, Output = output, Error = error };
        if (!CreateProcess(null, new(command), 0, 0, true, 0, 0, null, ref startup, out var info))
            throw new System.ComponentModel.Win32Exception();
        WaitForSingleObject(info.Process, -1);
        GetExitCodeProcess(info.Process, out int code);
        CloseDesktop(desktop);
        return code;
    }
}
