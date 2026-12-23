// Drives build\LightAPOTest.exe (scripts\build.bat ui-test) the way a screen reader and a
// keyboard would. That copy has its own window, mutex, registry key and data folder.
// Its sound card is made up (src\tests\fake_audio.cpp), so nothing here can reach the real one.
// These tests never press what changes Windows: MPO and Start with Windows.
// They run on a separate, invisible Windows desktop, so the real mouse and keyboard cannot
// disturb them and no window appears. Add --visible to watch them on the normal desktop, and
// --tour to save a picture of every page in every theme in build\ui-shots. --weight measures
// processor and memory instead of testing: Windows does not draw on a desktop nobody sees, so the
// app opens for half a minute on the normal one, behind the other windows. --readme makes the
// pictures of docs\screenshots.
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO.MemoryMappedFiles;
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
    static Rectangle area; // of the page, on the screen
    static string configOpen = ""; // config.txt of the copy that is open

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
    static readonly string[] Pages = { "general", "appearance", "equalizer", "recording", "microphone", "connectors", "help" };

    static bool OpenPage(string page)
    {
        if (window.FindFirstChild(page) == null)
            Find("settings").Patterns.Invoke.Pattern.Invoke();
        Find(page).Patterns.Toggle.Pattern.Toggle();
        return OnPage(char.ToUpper(page[0]) + page[1..]);
    }

    static string Problems()
    {
        var all = Controls();
        var bad = all.Where(c => c.Name.Length == 0 || !area.Contains(c.BoundingRectangle)).Select(c => c.AutomationId);
        return string.Join(" ", bad.Concat(all.GroupBy(c => c.AutomationId).Where(g => g.Count() > 1).Select(g => g.Key)));
    }

    static void Mouse(int message, int x, int y, int keys = 0) => Native.SendMessage(hwnd, message, keys, Native.Pack(x, y));

    static Point Center(string id)
    {
        var r = Find(id).BoundingRectangle;
        return new Point(r.Left + r.Width / 2 - area.X, r.Top + r.Height / 2 - area.Y);
    }

    static void Click(string id)
    {
        var p = Center(id);
        Mouse(0x201, p.X, p.Y, 1);
        Mouse(0x202, p.X, p.Y);
    }

    // The mouse over a control must change that control and nothing else.
    static string WrongHover()
    {
        int width = area.Width;
        var wrong = new List<string>();
        var boxes = Controls().Where(c => c.ControlType == ControlType.Edit || c.ControlType == ControlType.Document).Select(c =>
        {
            var r = c.BoundingRectangle;
            r.Offset(-area.X, -area.Y);
            return Rectangle.Intersect(r, new Rectangle(0, 0, area.Width, area.Height));
        }).ToArray();
        int[] Picture()
        {
            using var shot = Shot();
            var dots = Pixels(shot);
            foreach (var box in boxes) // painted by Windows, and a picture can catch it half way
                for (int y = box.Top; y < box.Bottom; y++)
                    Array.Clear(dots, y * width + box.Left, box.Width);
            return dots;
        }
        Mouse(0x200, 2, 2);
        Until(() => window.FindFirstChild("status") == null); // a message that leaves is a change too
        Thread.Sleep(100);
        int[] none = Picture();
        foreach (var c in Controls().Where(c => c.IsEnabled && c.AutomationId != "curve" && c.ControlType != ControlType.Text &&
                                                c.ControlType != ControlType.Edit && c.ControlType != ControlType.Document))
        {
            var r = c.BoundingRectangle;
            if (!Native.OnScreen(r))
                continue; // Windows does not paint what a small screen leaves out
            r.Offset(-area.X, -area.Y);
            Mouse(0x200, r.Left + r.Width / 2, r.Top + r.Height / 2);
            r.Inflate(3, 3);
            bool open = (Pages.Contains(c.AutomationId) || c.AutomationId.StartsWith("preset-")) && c.Patterns.Toggle.Pattern.ToggleState.Value == ToggleState.On;
            bool inside = false, outside = false;
            var changed = Rectangle.Empty;
            // What Windows shows can be one picture behind, so look again before complaining.
            for (int look = 0; look < 8 && (outside || !inside); look++)
            {
                if (look > 0)
                    Thread.Sleep(open ? 0 : 20);
                int[] over = Picture();
                inside = outside = false;
                changed = Rectangle.Empty;
                for (int i = 0; i < none.Length; i++)
                    if (none[i] != over[i])
                    {
                        bool own = r.Contains(i % width, i / width);
                        inside |= own;
                        if (own)
                            continue;
                        outside = true;
                        var dot = new Rectangle(i % width, i / width, 1, 1);
                        changed = changed.IsEmpty ? dot : Rectangle.Union(changed, dot);
                    }
                if (open && !outside)
                    break;
            }
            if (outside || !inside && !open)
                wrong.Add(c.AutomationId + (outside ? $" lights up something else at {changed}" : " does not light up"));
            if (wrong.Count == 5)
                break;
        }
        Mouse(0x200, 2, 2);
        return string.Join(", ", wrong);
    }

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

    static int[] Pixels(Bitmap image)
    {
        var data = image.LockBits(new Rectangle(0, 0, image.Width, image.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppRgb);
        var pixels = new int[image.Width * image.Height];
        Marshal.Copy(data.Scan0, pixels, 0, pixels.Length);
        image.UnlockBits(data);
        return pixels;
    }

    static int Main(string[] args)
    {
        string root = Path.GetFullPath(args.FirstOrDefault(a => !a.StartsWith("--")) ?? ".");
        shots = Path.Combine(root, "build", "ui-shots");
        Directory.CreateDirectory(shots);
        if (args.Contains("--weight"))
        {
            Weight(root);
            return 0;
        }
        if (!args.Contains("--visible"))
        {
            string self = $"\"{Environment.ProcessPath}\" ";
            if (Path.GetFileNameWithoutExtension(Environment.ProcessPath) == "dotnet")
                self += $"\"{typeof(Program).Assembly.Location}\" ";
            return Native.RunOnHiddenDesktop(self + $"\"{root}\" --visible" + (args.Contains("--tour") ? " --tour" : "") + (args.Contains("--readme") ? " --readme" : "") + (args.Contains("--sizes") ? " --sizes" : ""));
        }
        if (args.Contains("--readme"))
        {
            Session(root, 0, 100, (_, config, _) => Pictures(config, Path.Combine(root, "docs", "screenshots")));
            return failures;
        }
        if (args.Contains("--sizes"))
        {
            Session(root, 1, 100, (app, _, automation) => Sizes(root, app, automation));
            Console.WriteLine(failures == 0 ? "UI_TESTS_OK" : $"{failures} UI test(s) failed");
            return failures;
        }
        bool tour = args.Contains("--tour");
        Session(root, 0, 100, (app, config, automation) => Run(app, config, automation, tour));
        Session(root, 0, 100, (app, config, automation) => Reopen(root, app, config, automation));
        Session(root, 1, 100, (app, _, automation) => Sizes(root, app, automation));
        Session(root, 1, 125, (_, _, _) => Look("125", 1));
        Session(root, 2, 150, (_, _, _) => Look("150", 2));
        Session(root, 3, 200, (_, _, _) => Look("200", 3));
        Console.WriteLine(failures == 0 ? "UI_TESTS_OK" : $"{failures} UI test(s) failed");
        return failures == 0 ? 0 : 1;
    }

    // Closes and opens the app: it goes on with the last settings, saved or not.
    static void Reopen(string root, Process first, string config, UIA3Automation automation)
    {
        Process app = first;
        void Again(Action? closed = null)
        {
            Native.PostMessage(hwnd, 0x111, 2002, 0);
            app.WaitForExit(5000);
            closed?.Invoke();
            app = Native.Start(Path.Combine(root, "build", "LightAPOTest.exe"), Path.GetDirectoryName(Path.GetDirectoryName(config))!);
            hwnd = IntPtr.Zero;
            Until(() => (hwnd = Native.FindWindow("LightAPOTestWindow", null)) != IntPtr.Zero);
            window = automation.FromHandle(hwnd);
            Until(() => window.FindFirstChild("preamp") != null);
        }
        bool Unsaved() => Find("preset").Name.EndsWith("(unsaved)") && Find("revert").IsEnabled;
        try
        {
            Again();
            Check(!Unsaved(), "without changes it opens with the preset");
            Click("mode-simple");
            Until(() => State("mode-simple") == ToggleState.On);
            Find("preamp").Patterns.RangeValue.Pattern.SetValue(-5);
            Again();
            Check(State("mode-simple") == ToggleState.On && Value("preamp") == -5, "it opens with the last settings");
            Check(Unsaved(), "and says that they are not saved");
            Click("eq");
            Until(() => State("eq") == ToggleState.Off);
            Again();
            Check(State("eq") == ToggleState.Off && State("mode-simple") == ToggleState.On && Value("preamp") == -5 && Unsaved(),
                  "also when the equalizer was off");
            Click("revert");
            Check(Until(() => State("mode-original") == ToggleState.On) && Value("preamp") == 0 && !Unsaved(), "Revert goes back to the preset");
            Again();
            Check(State("mode-original") == ToggleState.On && Value("preamp") == 0 && !Unsaved(), "and the next time it opens with the preset");
            Click("mode-advanced");
            Until(() => window.FindFirstChild("range") != null);
            Click("range");
            Until(() => Find("range").Name == "Range 30 dB");
            Again();
            Check(State("mode-advanced") == ToggleState.On && Find("range").Name == "Range 30 dB", "Advanced opens with the last range");
            Click("revert");
            Until(() => State("mode-original") == ToggleState.On);
            Again(() =>
            {
                File.WriteAllText(Path.Combine(Path.GetDirectoryName(config)!, "active_profile.txt"), "Rock");
                File.WriteAllText(config, "enabled=0\npreamp_db=0\nlowshelf_fc=70\nlowshelf_gain_db=0\ngraphic_eq=" +
                    string.Join(",", new[] { 20, 25, 32, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000,
                                             2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 }.Select(f => f + ":0")) + "\n");
            });
            Check(State("eq") == ToggleState.Off && Find("preset").Name == "Preset: Rock" && Value("band-20") == 3 && !Unsaved(),
                  "a flat file left by an older version while it was off does not replace the preset");
        }
        finally
        {
            if (!app.HasExited)
                app.Kill();
            app.WaitForExit();
        }
    }

    // Every page has to fit in every size of the window.
    static void Sizes(string root, Process first, UIA3Automation automation)
    {
        int Height(string id) => Find(id).BoundingRectangle.Height;
        int Apps() => Controls().Count(c => c.AutomationId.EndsWith("-volume") && c.AutomationId.StartsWith("app-"));
        void Mode(string mode)
        {
            Find("mode-" + mode).Patterns.Toggle.Pattern.Toggle();
            Until(() => State("mode-" + mode) == ToggleState.On);
        }
        Check(area.Width == 1120 && area.Height == 728, $"it opens at the normal size {area.Width}x{area.Height}");
        Mode("advanced");
        int curve = Height("curve"), meter = Height("meter");
        Process app = first;
        foreach (var (w, h) in new[] { (1700, 1000), (1300, 728), (1120, 1100), (1000, 900), (500, 300) })
        {
            Resize(w, h);
            string size = $"{area.Width}x{area.Height}", problems = "";
            Check(w > 500 ? size == $"{w}x{h}" : size == "896x582", $"the window takes the size {size}");
            void Add(string page)
            {
                string found = Problems();
                if (found != "")
                    problems += $" {page}: {found}";
                Shot(Path.Combine(shots, $"size{w}-{page}.png")).Dispose();
            }
            foreach (string mode in new[] { "original", "simple", "advanced" })
            {
                Mode(mode);
                Add(mode);
            }
            if (h == 1000)
                Check(Height("curve") == curve + 272 && Height("meter") == meter + 272, "the curve and the meter use the extra height");
            string hover = w is 1700 or 500 ? WrongHover() : "";
            Find("mixer").Patterns.Toggle.Pattern.Toggle();
            Until(() => window.FindFirstChild("limiter") != null);
            Add("mixer");
            int apps = Apps(), fit = Math.Min(7, (Math.Max(1120, w) - 460) / 132);
            Check(apps == fit && window.FindFirstChild("mixer-next") != null == fit < 7, $"the mixer shows {apps} apps in {size}");
            Find("mixer").Patterns.Toggle.Pattern.Toggle();
            Until(() => window.FindFirstChild("limiter") == null);
            Find("recordings").Patterns.Invoke.Pattern.Invoke();
            OnPage("Recordings");
            Add("recordings");
            Find("back").Patterns.Invoke.Pattern.Invoke();
            Until(() => window.FindFirstChild("settings") != null);
            foreach (string page in Pages)
            {
                OpenPage(page);
                Add(page);
            }
            Find("back").Patterns.Invoke.Pattern.Invoke();
            Until(() => window.FindFirstChild("settings") != null);
            Check(problems == "", $"every page fits in {size}{problems}");
            if (w is 1700 or 500)
                Check(hover == "", $"the mouse lights up only the control under it in {size} {hover}");
        }

        void Again()
        {
            Native.PostMessage(hwnd, 0x111, 2002, 0);
            app.WaitForExit(5000);
            app = Native.Start(Path.Combine(root, "build", "LightAPOTest.exe"), Path.GetDirectoryName(Path.GetDirectoryName(configOpen))!);
            hwnd = IntPtr.Zero;
            Until(() => (hwnd = Native.FindWindow("LightAPOTestWindow", null)) != IntPtr.Zero);
            window = automation.FromHandle(hwnd);
            Until(() => window.FindFirstChild("preamp") != null);
            Measure();
        }
        foreach (var (from, to) in new[] { (1150, 1750), (1100, 900) }) // more room, and everything smaller
        {
            var clock = System.Diagnostics.Stopwatch.StartNew();
            for (int i = 0; i <= 50; i++)
            {
                Resize(from + (to - from) * i / 50, 800);
                Native.UpdateWindow(hwnd);
            }
            Console.WriteLine($"     dragging the border from {from} to {to}: {clock.ElapsedMilliseconds / 51.0:F1} ms for each step");
        }
        try
        {
            Resize(1333, 877);
            Again();
            Check(area.Width == 1333 && area.Height == 877, $"it opens with the last size {area.Width}x{area.Height}");
            Native.SendMessage(hwnd, 0x112, 0xF030, 0);
            Measure();
            Check(Native.IsZoomed(hwnd) && Problems() == "", $"it can be maximized {area.Width}x{area.Height}");
            Again();
            Check(Until(() => Native.IsZoomed(hwnd)), "it opens maximized if it was");
            Native.SendMessage(hwnd, 0x112, 0xF120, 0);
            Measure();
            Check(!Native.IsZoomed(hwnd) && area.Width == 1333 && area.Height == 877, $"and goes back to its size {area.Width}x{area.Height}");
        }
        finally
        {
            if (!app.HasExited)
                app.Kill();
            app.WaitForExit();
        }
    }

    static void Pictures(string config, string folder)
    {
        string preset = Path.Combine(Path.GetDirectoryName(config)!, "profiles", "My headphones.txt");
        double[] gains = { 4, 4, 4.5, 4.5, 4, 3, 1.5, 0, -1, -2, -2.5, -2.5, -2, -1, 0, 0.5, 0, -0.5, 0, 1, 2, 3, 3.5, 3, 2, 0.5, -1, 0, 1.5, 2.5, 3 };
        double[] bands = { 20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150,
                           4000, 5000, 6300, 8000, 10000, 12500, 16000, 20000 };
        string original = string.Join(",", bands.Zip(gains, (f, g) => FormattableString.Invariant($"{f}:{g}")));
        void Quiet()
        {
            Until(() => window.FindFirstChild("status") == null);
            Mouse(0x200, 2, 2);
            Thread.Sleep(400);
        }
        void Take(string name)
        {
            Quiet();
            Shot(Path.Combine(folder, name + ".png")).Dispose();
        }
        void Mode(string mode)
        {
            Click("mode-" + mode);
            Until(() => State("mode-" + mode) == ToggleState.On);
        }
        File.WriteAllText(preset, "enabled=1\npreamp_db=-4\nlowshelf_fc=90\nlowshelf_gain_db=3\neq_mode=advanced\ngraphic_eq=" + original +
            "\noriginal_eq=" + original + "\nsimple_eq=bell:180:-2:1:1,bell:420:-1.5:1:1,bell:1000:1:1:1,bell:3000:3:1.2:1,bell:6500:-2.5:2:1,bell:12000:3.5:1:1" +
            "\nadvanced_eq=bell:210:-3.5:1.1:1,bell:2800:4:1.4:1,notch:6300:0:6:1,highshelf:11000:3:0.7:1\n");
        using var sound = new Sound(config);
        Find("preset").Patterns.Invoke.Pattern.Invoke();
        Until(() => Native.FindWindow("#32768", null) != IntPtr.Zero);
        Press(0x28);
        Press(0x0D);
        Check(Until(() => Find("preset").Name == "Preset: My headphones"), "the preset of the pictures opens");
        Take("advanced");
        Mode("simple");
        Take("simple");
        Mode("original");
        Take("original");
        Click("mixer");
        Take("mixer");
        Click("mixer");
        Mode("advanced");
        Click("revert");
        int[] order = { 0, 1, 4, 6, 2, 3, 5 }; // as in Settings
        using var themes = new Bitmap(area.Width * 2 + 48, area.Height + 16);
        using var canvas = Graphics.FromImage(themes);
        canvas.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;
        for (int i = order.Length - 1; i >= 0; i--)
        {
            int theme = order[i];
            OpenPage("appearance");
            Click("theme-" + theme);
            Until(() => State("theme-" + theme) == ToggleState.On);
            Click("back");
            Until(() => window.FindFirstChild("preset") != null);
            Quiet();
            using var shot = Shot();
            canvas.DrawImage(shot, i % 4 * (area.Width / 2 + 16), i / 4 * (area.Height / 2 + 16), area.Width / 2, area.Height / 2);
        }
        themes.Save(Path.Combine(folder, "themes.png"), ImageFormat.Png);
        OpenPage("connectors");
        Take("connectors");
    }

    // Opens a clean copy of the app with one of the sound cards of fake_audio.cpp.
    static void Session(string root, int card, int scale, Action<Process, string, UIA3Automation> run)
    {
        Open(root, card, scale, (app, config) =>
        {
            using var automation = new UIA3Automation();
            automation.NativeAutomation2.AutoSetFocus = 0; // pressing a control must not wait for the focus
            window = automation.FromHandle(hwnd);
            run(app, config, automation);
        });
    }

    static void Measure()
    {
        Native.GetClientRect(hwnd, out var client);
        Native.Point corner = default;
        Native.ClientToScreen(hwnd, ref corner);
        area = new Rectangle(corner.X, corner.Y, client.Right, client.Bottom);
    }

    // Asks for a page of that size, as a drag of the corner does.
    static void Resize(int w, int h)
    {
        Native.GetWindowRect(hwnd, out var outer);
        Native.SetWindowPos(hwnd, 0, 0, 0, outer.Right - outer.Left - area.Width + w, outer.Bottom - outer.Top - area.Height + h, 0x16);
        Measure();
    }

    static void Open(string root, int card, int scale, Action<Process, string> run)
    {
        string data = Path.Combine(Path.GetTempPath(), "LightAPOTest-" + Guid.NewGuid().ToString("N"));
        string config = Path.Combine(data, "LightAPO", "config.txt");
        string profiles = Path.Combine(data, "LightAPO", "profiles");
        Directory.CreateDirectory(profiles);
        configOpen = config;
        File.Copy(Path.Combine(root, "resources", "default_config.txt"), config);
        foreach (string file in Directory.GetFiles(Path.Combine(root, "resources", "profiles"), "*.txt"))
            File.Copy(file, Path.Combine(profiles, Path.GetFileName(file)));
        Registry.CurrentUser.DeleteSubKeyTree(RegKey, false);
        using (var key = Registry.CurrentUser.CreateSubKey(RegKey))
        {
            key.SetValue("UpdateCheckEnabled", 0, RegistryValueKind.DWord); // no network in tests
            key.SetValue("TestCard", card, RegistryValueKind.DWord);
            key.SetValue("TestScale", scale, RegistryValueKind.DWord);
        }

        using var app = Native.Start(Path.Combine(root, "build", "LightAPOTest.exe"), data);
        try
        {
            hwnd = IntPtr.Zero;
            Until(() => (hwnd = Native.FindWindow("LightAPOTestWindow", null)) != IntPtr.Zero);
            Check(hwnd != IntPtr.Zero, $"the app opens at {scale}%");
            Measure();
            run(app, config);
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
    }

    // Plays the part of the audio engine: writes levels where the window reads them.
    sealed class Sound : IDisposable
    {
        readonly MemoryMappedFile file;
        readonly MemoryMappedViewAccessor view;
        readonly System.Threading.Timer timer;
        double time;
        readonly string flat;
        readonly MemoryMappedFile flatFile;
        readonly MemoryMappedViewAccessor flatView;
        const int Ring = 240000, Header = 28;
        int frames;

        // The spectrum asks for the sound while it is on screen and erases it when it stops.
        public bool Asked => flatView.ReadInt32(24) != 0;
        public bool Erased
        {
            get
            {
                for (int i = 0; i < Ring * 2; i += 97)
                    if (flatView.ReadSingle(Header + i * 4L) != 0)
                        return false;
                return true;
            }
        }

        public Sound(string config)
        {
            flat = Directory.GetFiles(Path.GetDirectoryName(config)!, "meter*.bin").Single().Replace("meter", "flat");
            flatFile = MemoryMappedFile.CreateFromFile(new FileStream(flat, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.ReadWrite),
                null, Header + Ring * 8, MemoryMappedFileAccess.ReadWrite, HandleInheritability.None, false);
            flatView = flatFile.CreateViewAccessor();
            flatView.Write(0, 0x4C454633); // LIGHTEQ_FLAT_MAGIC
            flatView.Write(4, 1);
            flatView.Write(8, 48000);
            flatView.Write(12, 2);
            string path = Directory.GetFiles(Path.GetDirectoryName(config)!, "meter*.bin").Single();
            file = MemoryMappedFile.CreateFromFile(new FileStream(path, FileMode.Open, FileAccess.ReadWrite, FileShare.ReadWrite),
                null, 0, MemoryMappedFileAccess.ReadWrite, HandleInheritability.None, false);
            view = file.CreateViewAccessor();
            timer = new System.Threading.Timer(_ => Write(), null, 0, 10);
        }

        void Write()
        {
            time += 0.01;
            if (Asked)
            {
                for (int i = 0; i < 480; i++, frames++)
                {
                    double t = frames / 48000.0, v = 0;
                    for (double f = 55; f < 16000; f *= 1.7)
                        v += 0.12 * Math.Sqrt(55 / f) * Math.Sin(2 * Math.PI * f * t) * (1 + 0.5 * Math.Sin(t * 5 + f));
                    flatView.Write(Header + frames % Ring * 8L, (float)v);
                    flatView.Write(Header + frames % Ring * 8L + 4, (float)v);
                }
                flatView.Write(16, frames);
            }
            float level = (float)(0.35 + 0.2 * Math.Sin(time * 7) + 0.1 * Math.Sin(time * 31));
            foreach (var (field, value) in new[] { (2, level), (3, level * 0.8f), (4, 0.71f), (5, 0.6f), (9, -1.8f), (10, level * 0.4f),
                                                   (11, level * 0.3f), (12, (float)(-14 + Math.Sin(time))), (13, -16.2f) })
                view.Write(field * 4, value);
            view.Write(0, 0x4C455132); // LIGHTEQ_METER_MAGIC
            view.Write(4, 1);
            view.Write(7 * 4, Environment.TickCount);
        }

        public void Dispose()
        {
            using (var done = new ManualResetEvent(false))
            {
                timer.Dispose(done);
                done.WaitOne();
            }
            flatView.Dispose();
            flatFile.Dispose();
            view.Dispose();
            file.Dispose();
        }
    }

    // Processor as Task Manager shows it: a part of the whole computer.
    static void Weight(string root) => Open(root, 0, 100, (app, config) =>
    {
        // Cycles, because the time that Windows reports advances in steps of 15 ms.
        int mhz = (int)Registry.LocalMachine.OpenSubKey(@"HARDWARE\DESCRIPTION\System\CentralProcessor\0")!.GetValue("~MHz")!;
        Native.SetWindowPos(hwnd, 1, 0, 0, 0, 0, 0x13); // to the bottom
        void Measure(string what)
        {
            Thread.Sleep(2000);
            Native.QueryProcessCycleTime(app.Handle, out ulong before);
            var watch = Stopwatch.StartNew();
            Thread.Sleep(8000);
            Native.QueryProcessCycleTime(app.Handle, out ulong after);
            app.Refresh();
            double percent = 100.0 * (after - before) / (mhz * 1e6) / watch.Elapsed.TotalSeconds / Environment.ProcessorCount;
            Console.WriteLine($"{what,-24} {percent:F3} % CPU, {app.PrivateMemorySize64 / 1048576.0:F1} MB private");
        }
        Measure("visible, silent");
        using (new Sound(config))
        {
            Measure("visible, sound");
            Mouse(0x201, 400, 698, 1); // the line of the mixer
            Mouse(0x202, 400, 698);
            Measure("mixer open, sound");
            Mouse(0x201, 400, 474, 1);
            Mouse(0x202, 400, 474);
            Mouse(0x201, 560, 30, 1); // Advanced
            Mouse(0x202, 560, 30);
            for (int i = 0; i < 6; i++)
            {
                Mouse(0x203, 150 + i * 130, 200 + i % 2 * 80, 1);
                Mouse(0x202, 150 + i * 130, 200 + i % 2 * 80);
            }
            Measure("Advanced, spectrum");
            Resize(1900, 1000);
            Measure("the same in 1900x1000");
        }
        Native.SendMessage(hwnd, 0x10, 0, 0);
        Measure("in the tray");
    });

    // Every page, with another sound card and another scale.
    static void Look(string name, int card)
    {
        string problems = Problems();
        Check(problems == "", $"the main page fits at {name}% " + problems);
        Shot(Path.Combine(shots, $"scale{name}-main.png")).Dispose();
        foreach (string mode in new[] { "simple", "advanced" })
        {
            Find("mode-" + mode).Patterns.Toggle.Pattern.Toggle();
            Until(() => State("mode-" + mode) == ToggleState.On);
            for (int i = 0; mode == "advanced" && i < 24; i++)
                Find("curve").Patterns.Invoke.Pattern.Invoke();
            problems = Problems();
            Check(problems == "", $"{mode} fits at {name}% " + problems);
            Shot(Path.Combine(shots, $"scale{name}-{mode}.png")).Dispose();
        }
        Find("mixer").Patterns.Toggle.Pattern.Toggle();
        Check(Until(() => window.FindFirstChild("limiter") != null), "the mixer opens");
        int apps = Controls().Count(c => c.AutomationId.EndsWith("-volume") && c.AutomationId.StartsWith("app-"));
        Check(apps == (card == 3 ? 0 : 5), $"the mixer shows {apps} apps");
        if (card == 1)
        {
            Check(!Find("mixer-back").IsEnabled, "the first apps are on screen");
            Find("mixer-next").Patterns.Invoke.Pattern.Invoke();
            Find("mixer-next").Patterns.Invoke.Pattern.Invoke();
            Check(Until(() => window.FindFirstChild("app-Notes-volume") != null) && !Find("mixer-next").IsEnabled, "the arrows reach the last app");
            Check(!Find("app-Notes-pan").IsEnabled, "an app with one channel has no balance");
        }
        problems = Problems();
        Check(problems == "", $"the mixer fits at {name}% " + problems);
        Shot(Path.Combine(shots, $"scale{name}-mixer.png")).Dispose();
        foreach (string page in Pages)
        {
            OpenPage(page);
            problems = Problems();
            Check(problems == "", $"{page} fits at {name}% " + problems);
            Shot(Path.Combine(shots, $"scale{name}-{page}.png")).Dispose();
        }
    }

    static void Run(Process app, string config, UIA3Automation automation, bool tour)
    {
        // Shares the file fully, so that reading it here never gets in the way of the app.
        string Config()
        {
            using var file = new FileStream(config, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            return new StreamReader(file).ReadToEnd();
        }
        bool Saved(string line) => Until(() => Config().Split('\n').Contains(line));

        var origin = area.Location;
        // What a screen reader finds on the main page.
        Check(Controls().Count(c => c.AutomationId.StartsWith("band-")) == 31, "all 31 bands are visible to Windows");
        string problems = Problems();
        Check(problems == "", "controls of the main page have a name, their own id and fit in the window " + problems);
        var band = Find("band-1000");
        var middle = band.BoundingRectangle;
        Check(Native.WindowFromPoint(new Native.Point { X = middle.X + middle.Width / 2, Y = middle.Y + middle.Height / 2 }) != hwnd ||
              automation.FromPoint(new Point(middle.X + middle.Width / 2, middle.Y + middle.Height / 2)).AutomationId == "band-1000",
              "the control under a point is the right one");
        Shot(Path.Combine(shots, "main.png")).Dispose();
        problems = WrongHover();
        Check(problems == "", "the mouse lights up only the control under it on the main page " + problems);

        // Values and buttons.
        Check(!Find("save").IsEnabled && !Find("revert").IsEnabled, "Save and Revert are disabled without changes");
        Find("preamp").Patterns.RangeValue.Pattern.SetValue(-3);
        Check(Saved("preamp_db=-3"), "a new preamp value reaches the config file");
        Check(Until(() => Find("save").IsEnabled), "Save is enabled after a change");
        bool refused = false;
        try { Find("preamp").Patterns.RangeValue.Pattern.SetValue(1000); } catch { refused = true; }
        Check(refused && Value("preamp") == -3, "a value outside the range is refused");
        Click("revert");
        Check(Until(() => !Find("save").IsEnabled) && Value("preamp") != -3, "Revert goes back to the saved preset");
        Find("eq").Patterns.Toggle.Pattern.Toggle();
        Check(Until(() => State("eq") == ToggleState.Off) && Saved("enabled=0"), "the equalizer turns off");
        Click("eq");
        Check(Until(() => State("eq") == ToggleState.On) && Saved("enabled=1"), "a click turns it on again");

        using (new FileStream(config, FileMode.Open, FileAccess.Read, FileShare.Read))
        {
            Find("eq").Patterns.Toggle.Pattern.Toggle();
            Thread.Sleep(80);
        }
        Check(Saved("enabled=0"), "a change is saved even if another program was reading the file");
        Find("eq").Patterns.Toggle.Pattern.Toggle();
        Check(Saved("enabled=1"), "the equalizer is on for the next checks");

        // Mouse: wheel, drag and double-click. Screen readers hear the changes.
        double start = Value("preamp");
        int events = 0;
        using (Find("preamp").RegisterPropertyChangedEvent(TreeScope.Element, (_, _, _) => events++,
                   automation.PropertyLibrary.RangeValue.Value))
        {
            var p = Center("preamp");
            Native.SendMessage(hwnd, 0x20A, 120 << 16, Native.Pack(origin.X + p.X, origin.Y + p.Y));
            Check(Until(() => events > 0) && Value("preamp") > start, "the mouse wheel changes a value and announces it");
            start = Value("preamp");
            Mouse(0x201, p.X, p.Y, 1);
            Mouse(0x200, p.X, p.Y + 20, 1);
            Mouse(0x202, p.X, p.Y + 20);
            Check(Until(() => Value("preamp") < start), "dragging a knob down lowers it");
            Mouse(0x203, p.X, p.Y, 1);
            Mouse(0x202, p.X, p.Y);
            Check(Until(() => Value("preamp") == 0), "a double-click goes back to 0 dB");
        }
        var top = Find("band-200").BoundingRectangle;
        int x = top.Left + top.Width / 2 - origin.X, y = top.Top - origin.Y;
        Mouse(0x201, x, y + top.Height / 2, 1);
        Check(Value("band-200") == 0, "taking a fader does not move it");
        Mouse(0x200, x, y + top.Height / 4, 1);
        Mouse(0x202, x, y + top.Height / 4);
        Check(Value("band-200") > 5, "dragging a fader up raises it");
        Click("flat");
        Check(Until(() => Value("band-200") == 0), "Flat sets every band to 0 dB");
        Click("bass-100");
        Check(Until(() => Value("bass-freq") == 100) && State("bass-100") == ToggleState.On, "a bass button chooses its frequency");

        // Simple: points on a curve.
        Click("mode-simple");
        Check(Until(() => State("mode-simple") == ToggleState.On && window.FindFirstChild("chip-6") != null) && Saved("eq_mode=simple"), "Simple opens with six bands");
        problems = Problems();
        Check(problems == "", "controls of Simple have a name, their own id and fit in the window " + problems);
        problems = WrongHover();
        Check(problems == "", "the mouse lights up only the control under it in Simple " + problems);
        Point OnCurve(double freq, double db) => new((int)(13 + Math.Log10(freq / 20) / 3 * 910), (int)Math.Round(61 + 212 - db / 15 * 198));
        void Drag(Point from, Point to)
        {
            Mouse(0x201, from.X, from.Y, 1);
            Mouse(0x200, (from.X + to.X) / 2, (from.Y + to.Y) / 2, 1);
            Mouse(0x200, to.X, to.Y, 1);
            Mouse(0x202, to.X, to.Y);
        }
        var fourth = OnCurve(2600, 0);
        Mouse(0x201, fourth.X + 4, fourth.Y + 4, 1);
        Mouse(0x202, fourth.X + 4, fourth.Y + 4);
        Check(Until(() => State("chip-4") == ToggleState.On) && Value("node-4") == 0 && Value("point-freq") == 2600, "a click chooses a point and does not move it");
        Drag(fourth, OnCurve(4000, 6));
        Check(Until(() => Math.Abs(Value("point-gain") - 6) < 0.2) && Math.Abs(Value("point-freq") - 4000) < 60, "dragging a point changes its frequency and its gain");
        Shot(Path.Combine(shots, "simple.png")).Dispose();
        double wide = Value("point-width");
        var node = Center("node-4");
        Native.SendMessage(hwnd, 0x20A, 120 << 16, Native.Pack(origin.X + node.X, origin.Y + node.Y));
        Check(Until(() => Value("point-width") > wide), "the wheel up makes the band narrower");
        Find("node-4").Focus();
        double gain = Value("point-gain"), freq = Value("point-freq");
        Press(0x26);
        Press(0x27);
        Check(Until(() => Math.Abs(Value("point-gain") - gain - 0.5) < 0.01 && Value("point-freq") > freq), "the arrow keys move the point");
        Click("chip-bass");
        Drag(OnCurve(Value("point-freq"), 0), OnCurve(90, 4));
        Check(Until(() => Math.Abs(Value("point-gain") - 4) < 0.2) && window.FindFirstChild("point-width") == null, "Bass has its own point, without width");
        Mouse(0x203, OnCurve(90, 4).X, OnCurve(90, 4).Y, 1);
        Mouse(0x202, OnCurve(90, 4).X, OnCurve(90, 4).Y);
        Check(Until(() => Value("point-gain") == 0), "a double-click takes a point back to 0 dB");

        // Fewer bands than the ones in use: asks first.
        for (int i = 1; i <= 6; i++)
        {
            Click("chip-" + i);
            Until(() => State("chip-" + i) == ToggleState.On);
            Find("point-gain").Patterns.RangeValue.Pattern.SetValue(i);
        }
        OpenPage("equalizer");
        void Answer(int key)
        {
            var at = Center("simple-bands-0");
            Native.PostMessage(hwnd, 0x201, 1, Native.Pack(at.X, at.Y));
            Native.PostMessage(hwnd, 0x202, 0, Native.Pack(at.X, at.Y));
            IntPtr dialog = IntPtr.Zero;
            Check(Until(() => (dialog = Native.FindWindow("LightAPOPrompt", null)) != IntPtr.Zero), "removing bands with changes asks first");
            Native.PostMessage(dialog, 0x100, key, 1);
            Until(() => !Native.IsWindow(dialog));
        }
        Answer(0x1B);
        Check(State("simple-bands-1") == ToggleState.On, "Keep them keeps the six bands");
        Answer(0x0D);
        Check(Until(() => State("simple-bands-0") == ToggleState.On), "Remove leaves four bands");
        Click("back");
        Check(Until(() => window.FindFirstChild("chip-4") != null && window.FindFirstChild("chip-5") == null), "Simple shows four bands");

        // Advanced: bands are added, shaped, turned off and deleted.
        Click("mode-advanced");
        Check(Until(() => window.FindFirstChild("shape") != null && window.FindFirstChild("curve") != null) && Saved("eq_mode=advanced"), "Advanced opens without bands");
        void Twice(Point at)
        {
            Mouse(0x203, at.X, at.Y, 1);
            Mouse(0x202, at.X, at.Y);
        }
        Twice(OnCurve(300, -5));
        Check(Until(() => window.FindFirstChild("node-1") != null) && Math.Abs(Value("point-gain") + 5) < 0.2 && Math.Abs(Value("point-freq") - 300) < 6, "a double-click adds a band under the mouse");
        Twice(OnCurve(1300, 0));
        Twice(OnCurve(5000, 7));
        Check(Until(() => window.FindFirstChild("node-3") != null), "three bands");
        Click("band-back");
        void Menu(string id, int down)
        {
            Find(id).Patterns.Invoke.Pattern.Invoke();
            Until(() => Native.FindWindow("#32768", null) != IntPtr.Zero);
            for (int i = 0; i < down; i++)
                Press(0x28);
            Press(0x0D);
        }
        Menu("shape", 6);
        Check(Until(() => Find("shape").Name == "Shape: Notch") && !Find("point-gain").IsEnabled, "a band changes its shape and a notch has no gain");
        problems = Problems();
        Check(problems == "", "controls of Advanced have a name, their own id and fit in the window " + problems);
        Shot(Path.Combine(shots, "advanced.png")).Dispose();
        problems = WrongHover();
        Check(problems == "", "the mouse lights up only the control under it in Advanced " + problems);
        Click("band-on");
        Check(Until(() => State("band-on") == ToggleState.Off), "a band turns off");
        Click("band-on");
        var right = Center("node-2");
        Native.PostMessage(hwnd, 0x205, 0, Native.Pack(right.X, right.Y));
        Check(Until(() => Native.FindWindow("#32768", null) != IntPtr.Zero), "the right button opens the menu of a band");
        Press(0x28);
        Press(0x0D);
        Check(Until(() => State("band-on") == ToggleState.Off), "and turns it off");
        Find("node-2").Focus();
        Press(0x2E);
        Check(Until(() => window.FindFirstChild("node-3") == null && Find("shape").Name == "Shape: Bell"), "Delete removes the chosen band");
        Click("range");
        Check(Until(() => Find("range").Name == "Range 30 dB"), "the height of the curve changes");
        Click("range");
        Check(Until(() => Find("range").Name == "Range 15 dB"), "and never hides a band");

        Click("mode-original");
        Check(Until(() => window.FindFirstChild("band-1000") != null) && Value("band-200") == 0 && Value("bass-freq") == 90, "Original keeps its bands and shares the bass");
        Click("mode-simple");
        Check(Until(() => window.FindFirstChild("chip-4") != null), "Simple keeps its bands");
        Click("mode-original");
        Until(() => window.FindFirstChild("band-1000") != null);
        band = Find("band-1000");

        // Mixer.
        Click("mixer");
        Check(Until(() => State("mixer") == ToggleState.On && window.FindFirstChild("limiter") != null), "the mixer opens inside the window");
        problems = Problems();
        Check(problems == "", "controls of the mixer have a name, their own id and fit in the window " + problems);
        Shot(Path.Combine(shots, "mixer.png")).Dispose();
        problems = WrongHover();
        Check(problems == "", "the mouse lights up only the control under it with the mixer open " + problems);
        const string music = "app-Music player-";
        Find(music + "volume").Patterns.RangeValue.Pattern.SetValue(50);
        Find(music + "pan").Patterns.RangeValue.Pattern.SetValue(-0.5);
        Check(Until(() => Value(music + "volume") == 50 && Value(music + "pan") == -0.5),
              $"volume and balance of an app change: {Value(music + "volume")} and {Value(music + "pan")}");
        Click(music + "mute");
        Click("app-Browser-solo");
        Check(Until(() => State(music + "mute") == ToggleState.On && State("app-Browser-solo") == ToggleState.On), "an app is muted and another one is alone");
        Click("limiter");
        Check(Until(() => State("limiter") == ToggleState.On) && Saved("limiter_enabled=1"), "the limiter turns on");
        Check(!Find("auto-clip").IsEnabled, "Auto clip has nothing to do with the limiter on");
        Find("limiter-ceiling").Patterns.RangeValue.Pattern.SetValue(-2);
        Click("limiter-look-2");
        Check(Saved("limiter_ceiling_db=-2") && Saved("limiter_lookahead_ms=6"), "ceiling and lookahead reach the config file");
        var release = State("limiter-auto");
        Click("limiter-auto");
        Check(Until(() => State("limiter-auto") != release), "the automatic release changes");
        using (new Sound(config))
        {
            Check(Until(() => Find("limiter-reduction").Name == "Reduction 1.8 dB"), "the limiter shows its reduction");
            Shot(Path.Combine(shots, "mixer-sound.png")).Dispose();
        }
        Click("limiter");
        Click("mixer");
        Check(Until(() => window.FindFirstChild("limiter") == null), "the mixer closes");
        Click("mixer");
        Check(Until(() => State("app-Browser-solo") == ToggleState.Off) && State(music + "mute") == ToggleState.On,
              "closing it gives back the sound of the other apps and keeps the muted one");
        Click("mixer");
        Until(() => window.FindFirstChild("limiter") == null);

        // Meter. The sound is made up.
        using (new Sound(config))
        {
            Check(Until(() => Find("meter").Name.Contains("-3.0 dB") && Find("loudness").Name.Contains("-16.2 LUFS")), "the meter shows levels and loudness");
            Shot(Path.Combine(shots, "meter.png")).Dispose();
        }

        // Spectrum: asks for the sound only while it is on screen.
        Click("mode-advanced");
        Until(() => window.FindFirstChild("spectrum") != null);
        using (var sound = new Sound(config))
        {
            Check(Until(() => sound.Asked && !sound.Erased), "the spectrum asks for the sound");
            Thread.Sleep(400);
            Shot(Path.Combine(shots, "spectrum.png")).Dispose();
            Click("spectrum");
            Check(Until(() => !sound.Asked && sound.Erased), "turning it off stops and erases the sound");
            Click("spectrum");
            Check(Until(() => sound.Asked), "turning it on asks again");
            Click("mode-original");
            Check(Until(() => !sound.Asked && sound.Erased), "leaving Advanced stops and erases the sound");
        }

        // Recorder.
        Check(!Find("pause").IsEnabled && !Find("stop").IsEnabled, "Pause and Stop wait for a recording");
        Click("record");
        Check(Until(() => Find("stop").IsEnabled && Find("record-time").Name.StartsWith("Recording")), "Record starts");
        Thread.Sleep(300);
        Shot(Path.Combine(shots, "recording-now.png")).Dispose();
        Click("pause");
        Check(Until(() => Find("record-time").Name.StartsWith("Paused")), "Pause pauses");
        Click("pause");
        Check(Until(() => Find("record-time").Name.StartsWith("Recording")), "Pause again resumes");
        Click("stop");
        Check(Until(() => !Find("stop").IsEnabled && window.FindFirstChild("status")?.Name == "Saved in Recordings"), "Stop saves");
        Shot(Path.Combine(shots, "recording-saved.png")).Dispose();

        // Keyboard only: arrows inside the bands, Tab to the next controls, Space to press.
        band.Focus();
        Press(0x26);
        Check(Until(() => Value("band-1000") == 0.5), "Up raises the focused band");
        Press(0x27);
        Press(0x28);
        Check(Until(() => Value("band-1250") == -0.5) && Value("band-1000") == 0.5, "Right moves to the next band and Down lowers it");
        Thread.Sleep(100);
        Shot(Path.Combine(shots, "main-focus.png")).Dispose();
        Press(0x09);
        Press(0x26);
        Check(Until(() => Value("bass-gain") != 0), "Tab goes from the bands to the bass");
        Find("auto-clip").Focus();
        var clip = State("auto-clip");
        Press(0x20);
        Check(Until(() => State("auto-clip") != clip), "Space presses the focused button");

        // Settings.
        foreach (string page in Pages)
        {
            Check(OpenPage(page), page + " opens");
            problems = Problems();
            Check(problems == "", page + " controls have a name, their own id and fit in the window " + problems);
            Shot(Path.Combine(shots, page + ".png")).Dispose();
            problems = WrongHover();
            Check(problems == "", "the mouse lights up only the control under it in " + page + " " + problems);
        }
        OpenPage("general");
        Find("always-on-top").Patterns.Toggle.Pattern.Toggle();
        Check(Until(() => State("always-on-top") == ToggleState.On), "Always on top turns on");
        Click("always-on-top");
        Check(Until(() => State("always-on-top") == ToggleState.Off), "Always on top turns off");
        OpenPage("recording");
        Check(!Find("auto-level").IsEnabled, "Auto level needs both sources");
        Click("source-both");
        Check(Until(() => Find("auto-level").IsEnabled && State("source-both") == ToggleState.On), "choosing Both allows Auto level");
        void Choose(string id, int down) // opens a menu and moves inside it with the keyboard
        {
            Find(id).Patterns.Invoke.Pattern.Invoke();
            Until(() => Native.FindWindow("#32768", null) != IntPtr.Zero);
            for (int i = 0; i < down; i++)
                Press(0x28);
            Press(0x0D);
        }
        Choose("rec-device", 3);
        Check(Until(() => Find("rec-device").Name.Contains("USB")), "another microphone is chosen to record");
        OpenPage("microphone");
        Check(Find("mic-device").Name.Contains("Realtek"), "it starts with the default microphone");
        Find("mic-volume").Patterns.RangeValue.Pattern.SetValue(50);
        Check(Until(() => Value("mic-volume") == 50), "the microphone volume changes");
        Click("mic-mute");
        Click("mic-boost-2");
        Click("mic-echo");
        Check(Until(() => State("mic-mute") == ToggleState.On && State("mic-boost-2") == ToggleState.On && State("mic-echo") == ToggleState.On),
              "mute, boost and echo cancellation change");
        string format = Find("mic-format").Name;
        Choose("mic-format", 1);
        Check(Until(() => Find("mic-format").Name != format), "the microphone format changes");
        Choose("mic-device", 2);
        Check(Until(() => window.FindFirstChild("mic-agc") != null && window.FindFirstChild("mic-boost-2") == null && Value("mic-volume") == 80),
              "another microphone shows what it offers");
        Click("mic-agc");
        Check(Until(() => State("mic-agc") == ToggleState.On), "automatic gain turns on");
        OpenPage("connectors");
        Check(Find("card").Name.Contains("Realtek"), "it starts with the card that has connectors");
        Choose("card", 1);
        Check(Until(() => window.FindFirstChild("connector-1") == null), "a USB device has no connectors");
        Choose("card", 2);
        Until(() => window.FindFirstChild("connector-5") != null);
        string jack = Find("connector-5").Name;
        Choose("connector-5", 3);
        Check(Until(() => Find("connector-5").Name != jack), "a connector gets another use");
        Click("ask-front");
        Check(Until(() => State("ask-front") == ToggleState.Off), "the front panel question turns off");
        OpenPage("help");
        AutomationElement? Box(string name) => Controls().FirstOrDefault(c => c.ControlType == ControlType.Edit && c.Name == name)
                                               ?? Controls().FirstOrDefault(c => c.ControlType == ControlType.Document && c.Name == name);
        Check(Until(() => Box("What happened") != null && Box("Report preview") != null), "the report has its two text boxes");
        string Preview() => Native.Text(Box("Report preview")!.Properties.NativeWindowHandle.Value);
        IntPtr what = Box("What happened")!.Properties.NativeWindowHandle.Value;
        foreach (char c in "Sin sonido, señal \u03A9")
            Native.PostMessage(what, 0x102, c, 1);
        Check(Until(() => Preview().StartsWith("### What happened\r\nSin sonido, señal \u03A9\r\n\r\n### System\r\n- LightAPO ")), "what the user writes goes in the report");
        Check(!Preview().Contains(@":\Users\", StringComparison.OrdinalIgnoreCase), "the report hides the user folder");
        Check(Preview().Contains("### Log"), "the report has the log");
        Click("report-log");
        Check(Until(() => !Preview().Contains("### Log")), "the log can be left out");
        Click("report-log");
        Find("update").Focus();
        Press(0x09);
        Check(Until(() => Native.Focused(hwnd) == what), "Tab goes into the text box");
        Shot(Path.Combine(shots, "help-focus.png")).Dispose();
        Native.PostMessage(what, 0x100, 0x09, 1);
        Check(Until(() => Find("report-log").Properties.HasKeyboardFocus.Value), "Tab leaves the text box");
        Click("back");
        Until(() => window.FindFirstChild("preset") != null);

        // Presets and recordings: more of them than fit.
        string folder = Path.GetDirectoryName(config)!, presets = Path.Combine(folder, "profiles");
        string recordings = Path.Combine(Path.GetDirectoryName(folder)!, "Recordings"), versions = Path.Combine(folder, "history", "Preset 3");
        Directory.CreateDirectory(versions);
        Directory.CreateDirectory(recordings);
        for (int i = 1; i <= 9; i++)
            File.Copy(Path.Combine(presets, "Rock.txt"), Path.Combine(presets, $"Preset {i}.txt"));
        for (int i = 0; i < 18; i++)
        {
            File.WriteAllText(Path.Combine(versions, $"202612{i + 1:00}-1530{i:00}.txt"), File.ReadAllText(Path.Combine(presets, "Jazz.txt")));
            File.WriteAllBytes(Path.Combine(recordings, $"LightAPO-202612{i + 1:00}-153000.mp3"), new byte[1000 * i]);
        }
        void PresetMenu(int key, int times)
        {
            Find("preset").Patterns.Invoke.Pattern.Invoke();
            Until(() => Native.FindWindow("#32768", null) != IntPtr.Zero);
            for (int i = 0; i < times; i++)
                Press(key);
            Press(0x0D);
        }
        PresetMenu(0x28, 3);
        Check(Until(() => Find("preset").Name == "Preset: Preset 3"), "the menu of the main page chooses a preset");
        PresetMenu(0x26, 1);
        Check(OnPage("Presets"), "its last line opens the page of presets");
        problems = Problems();
        Check(problems == "", "presets have a name, their own id and fit in the window " + problems);
        Shot(Path.Combine(shots, "presets.png")).Dispose();
        problems = WrongHover();
        Check(problems == "", "the mouse lights up only the control under it in presets " + problems);
        Check(State("preset-3") == ToggleState.On && !Find("save").IsEnabled, "the preset in use is marked");
        Native.SendMessage(hwnd, 0x20A, -240 << 16, Native.Pack(origin.X + 200, origin.Y + 300));
        Check(Until(() => window.FindFirstChild("preset-1") == null && window.FindFirstChild("preset-15") != null), "the wheel moves the list");
        Mouse(0x201, 544, 200, 1);
        Mouse(0x200, 544, 700, 1);
        Mouse(0x202, 544, 700);
        Check(Until(() => window.FindFirstChild("preset-19") != null), "the scroll bar reaches the last preset");
        Find("preset-19").Focus();
        Press(0x24);
        Check(Until(() => window.FindFirstChild("preset-1")?.Properties.HasKeyboardFocus.Value == true), "Home goes to the first preset");
        Press(0x26);
        Press(0x23);
        Check(Until(() => window.FindFirstChild("preset-19")?.Properties.HasKeyboardFocus.Value == true), "End goes to the last one");
        Press(0x0D);
        Check(Until(() => State("preset-19") == ToggleState.On), "Enter uses it");
        Press(0x24);
        Until(() => window.FindFirstChild("preset-3") != null);
        Click("preset-3");
        Check(Until(() => window.FindFirstChild("earlier-0") != null), "a preset shows its earlier versions");
        Check(Find("earlier-0").Name == "18 Dec 2026, 15:30", "the newest version is the first");
        Click("earlier-0");
        Check(Until(() => Find("save").IsEnabled && Find("preset-3").Name.EndsWith("(unsaved)")), "an earlier version waits for Save");
        void Prompt(string id, string text) // the click is posted, because the app waits for the answer
        {
            var at = Center(id);
            Native.PostMessage(hwnd, 0x201, 1, Native.Pack(at.X, at.Y));
            Native.PostMessage(hwnd, 0x202, 0, Native.Pack(at.X, at.Y));
            IntPtr prompt = IntPtr.Zero;
            Until(() => (prompt = Native.FindWindow("LightAPOPrompt", null)) != IntPtr.Zero && Native.Focused(prompt) != IntPtr.Zero);
            foreach (char c in text)
                Native.PostMessage(Native.Focused(prompt), 0x102, c, 1);
            Native.PostMessage(Native.Focused(prompt), 0x100, 0x0D, 1);
            Until(() => Native.FindWindow("LightAPOPrompt", null) == IntPtr.Zero);
        }
        Prompt("save-as", "Canción Ω");
        Check(Until(() => File.Exists(Path.Combine(presets, "Canción Ω.txt")) && State("preset-1") == ToggleState.On && Find("preset-1").Name == "Canción Ω"),
              "Save as makes a preset with any letters");
        Click("preset-4");
        Until(() => State("preset-4") == ToggleState.On);
        Prompt("rename", "Aaa");
        Check(Until(() => File.Exists(Path.Combine(presets, "Aaa.txt")) && !File.Exists(Path.Combine(presets, "Preset 3.txt")) &&
                          window.FindFirstChild("earlier-0") != null), "a renamed preset keeps its earlier versions");
        Prompt("delete", "");
        Check(Until(() => !File.Exists(Path.Combine(presets, "Aaa.txt")) && !Find("delete").IsEnabled), "a deleted preset leaves Default in use");
        Press(0x1B);
        Until(() => window.FindFirstChild("recordings") != null);
        Click("recordings");
        Check(OnPage("Recordings"), "recordings opens");
        problems = Problems();
        Check(problems == "", "recordings have a name, their own id and fit in the window " + problems);
        Shot(Path.Combine(shots, "recordings.png")).Dispose();
        problems = WrongHover();
        Check(problems == "", "the mouse lights up only the control under it in recordings " + problems);
        Find("play-0").Focus();
        Press(0x23);
        Check(Until(() => window.FindFirstChild("play-18")?.Properties.HasKeyboardFocus.Value == true), "End goes to the oldest recording");
        Press(0x0D);
        Check(Until(() => window.FindFirstChild("status")?.Name == "Could not play the recording"), "a damaged recording says that it cannot be played");
        Press(0x1B);
        Until(() => window.FindFirstChild("settings") != null);
        OpenPage("appearance");
        Check(Until(() => Box("What happened") == null), "the text boxes leave with their page");
        for (int theme = 6; theme >= 0; theme--)
        {
            Click("theme-" + theme);
            Check(Until(() => State("theme-" + theme) == ToggleState.On), "theme " + theme + " is chosen");
            Check(Until(() => (window.FindFirstChild("accent-0") != null) == (theme < 2)), "it shows colors only if they can change");
            Check((window.FindFirstChild("background-0") != null) == (theme == 0), "only Dark has backgrounds");
            if (!tour)
                continue;
            foreach (string page in Pages)
            {
                OpenPage(page);
                Shot(Path.Combine(shots, $"theme{theme}-{page}.png")).Dispose();
            }
            Click("back");
            Until(() => window.FindFirstChild("preamp") != null);
            Click("recordings");
            OnPage("Recordings");
            Shot(Path.Combine(shots, $"theme{theme}-recordings.png")).Dispose();
            Click("back");
            Until(() => window.FindFirstChild("preamp") != null);
            PresetMenu(0x26, 1);
            OnPage("Presets");
            Shot(Path.Combine(shots, $"theme{theme}-presets.png")).Dispose();
            Click("back");
            Until(() => window.FindFirstChild("preamp") != null);
            Shot(Path.Combine(shots, $"theme{theme}-main.png")).Dispose();
            foreach (string mode in new[] { "simple", "advanced", "original" })
            {
                Click("mode-" + mode);
                Until(() => State("mode-" + mode) == ToggleState.On);
                if (mode == "original")
                    Click("mixer");
                Thread.Sleep(50);
                Shot(Path.Combine(shots, $"theme{theme}-{mode}.png")).Dispose();
            }
            Click("mixer");
            OpenPage("appearance");
        }
        foreach (string color in new[] { "accent-5", "background-3", "accent-6" })
        {
            if (window.FindFirstChild(color) == null) // Windows without an accent color
                continue;
            Click(color);
            Check(Until(() => State(color) == ToggleState.On), color + " is chosen");
            Shot(Path.Combine(shots, $"appearance-{color}.png")).Dispose();
        }
        Check(window.FindFirstChild("accent-6") == null || State("accent-5") == ToggleState.Off, "only one color is chosen");
        Click("accent-0");
        Click("background-0");
        Check(Until(() => State("accent-0") == ToggleState.On && State("background-0") == ToggleState.On), "Dark gets its colors back");
        Press(0x1B);
        Check(Until(() => window.FindFirstChild("preamp") != null), "Esc goes back to the main page");

        // Window behavior.
        Native.SendMessage(hwnd, 0x112, 0xF020, 0);
        Check(Until(() => Native.IsIconic(hwnd)) && Native.IsWindowVisible(hwnd), "minimize goes to the taskbar");
        Native.SendMessage(hwnd, 0x112, 0xF120, 0);
        Check(Until(() => !Native.IsIconic(hwnd)) && Native.IsWindowVisible(hwnd), "restore brings the window back");
        var knob = Center("preamp");
        Native.SendMessage(hwnd, 0x10, 0, 0);
        Check(Until(() => !Native.IsWindowVisible(hwnd)) && !app.HasExited, "close goes to the tray");
        string before = Config();
        Native.SendMessage(hwnd, 0x20A, 120 << 16, Native.Pack(origin.X + knob.X, origin.Y + knob.Y));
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
    struct GuiThread { public int Size, Flags; public IntPtr Active, Focus, Capture, Menu, Move, Caret; public int L, T, R, B; }
    [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint thread, ref GuiThread info);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, IntPtr process);
    public static IntPtr Focused(IntPtr h)
    {
        var info = new GuiThread { Size = Marshal.SizeOf<GuiThread>() };
        GetGUIThreadInfo(GetWindowThreadProcessId(h, IntPtr.Zero), ref info);
        return info.Focus;
    }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr SendMessageW(IntPtr h, int m, IntPtr w, System.Text.StringBuilder l);
    public static string Text(IntPtr h)
    {
        var text = new System.Text.StringBuilder(30000);
        SendMessageW(h, 0x0D, text.Capacity, text);
        return text.ToString();
    }
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out Point p);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    public struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string cls, string? title);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, int msg, nint wp, nint lp);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool PostMessage(IntPtr h, int msg, nint wp, nint lp);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out Rect r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref Point p);
    [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(Point p);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool UpdateWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int ht, int flags);
    [DllImport("kernel32.dll")] public static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    [DllImport("user32.dll")] static extern int GetSystemMetrics(int which);
    public static bool OnScreen(Rectangle r) => new Rectangle(0, 0, GetSystemMetrics(0), GetSystemMetrics(1)).Contains(r);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out Rect r);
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

    // Without taking the focus from the person at the PC.
    public static Process Start(string exe, string programData)
    {
        string? before = Environment.GetEnvironmentVariable("ProgramData");
        Environment.SetEnvironmentVariable("ProgramData", programData);
        var startup = new StartupInfo { Size = Marshal.SizeOf<StartupInfo>(), Flags = 1, Show = 4 }; // SW_SHOWNOACTIVATE
        bool ok = CreateProcess(exe, new($"\"{exe}\""), 0, 0, false, 0, 0, null, ref startup, out var info);
        Environment.SetEnvironmentVariable("ProgramData", before);
        if (!ok)
            throw new System.ComponentModel.Win32Exception();
        var process = Process.GetProcessById(info.ProcessId);
        _ = process.Handle; // so that its exit code can be read later
        return process;
    }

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
