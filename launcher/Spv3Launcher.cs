// SPV3.4 launcher / configurator - test build 0.32 (0.32: update windows with large text that fill a Steam Deck screen and work fully with a controller, a warning when started from inside the zip or without the other SPV3 files; 0.31: Install to MCC does everything: finds MCC on any drive or lets the player choose the folder, downloads the MCC files and installs them; 0.30.1: Install to MCC takes over an older SPV3 menu DLL left by the test bats instead of refusing it as another mod; 0.30: controller and mouse & keyboard presets in Settings - SPV3 and all of MCC's Halo: CE layouts, for the CE profile; 0.29: no more campaign-resume lines in initc.txt (they forced Legendary); 0.28: the Install to MCC page installs and removes SPV3 for MCC from the mcc folder; 0.27.2: the install progress bar counts unpacking and installing too, no Windows focus outline on buttons (blue under Proton next to the controller highlight); 0.27.1: warning when the FOV is set above the calculated value, a lastprof.txt pointing outside this SPV3 folder is ignored, and launcher versions compare all three numbers; 0.27: updates can come as zips ("packages" in news.json); 0.26.2: MediaFire direct (premium) links; 0.26.1: news_channel=test reads news_test.json; 0.26: updates bar under the news with manual or automatic install; 0.25.3: credits drop-down, "Twitter" link; 0.25: news and update notices from GitHub; 0.24: borderless at any resolution, community links; 0.23: hover help, display choice, Chimera interpolation levels, custom resolution, live FOV). First version Written by Claude, 2026-12-03.
// One file, C# 5, builds with the .NET Framework compiler that ships with Windows (see _claude_spv3_launcher_build.bat in L3K).
// Everything it writes stays inside its own folder (profile\, spv3_launcher.ini, SPV3_test_report.txt),
// except one optional per-user Windows value for the "high-performance GPU" switch.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Windows.Forms;
using Microsoft.Win32;

namespace Spv3Launcher
{
    // Takes the Windows user name out of folder paths before a report or log is written, so a tester can post it publicly:
    // C:\Users\Bob\Games -> C:\Users\<user>\Games (also /home/bob on Linux, and a folder elsewhere named after the user).
    static class Privacy
    {
        public static string Clean(string text) { return Clean(text, Environment.UserName); }
        public static string Clean(string text, string user)
        {
            if (string.IsNullOrEmpty(text)) return text;
            text = Regex.Replace(text, @"([\\/](?:Users|Documents and Settings|home)[\\/]+)(?!Public[\\/])[^\\/:*?""<>|\r\n]+", "$1<user>", RegexOptions.IgnoreCase);
            if (!string.IsNullOrEmpty(user) && user.Length > 1)
                text = Regex.Replace(text, @"(?<=[\\/])" + Regex.Escape(user) + @"(?=[\\/""\r\n]|$)", "<user>", RegexOptions.IgnoreCase);
            return text;
        }
    }

    static class Program
    {
        [STAThread]
        static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            if (!Unpacked.Check(AppDomain.CurrentDomain.BaseDirectory)) return;
            Application.Run(new MainForm());
        }
    }

    // ---------------------------------------------------------------- started from inside the zip, or without the other SPV3 files?
    // Opening SPV3.4.exe inside a zip makes Windows (or 7-Zip, WinRAR...) unpack it to a temporary folder and run it there,
    // without the maps, and whatever is saved or installed there is thrown away. Checked before anything is written.
    static class Unpacked
    {
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern uint GetLongPathNameW(string shortPath, StringBuilder longPath, uint size);
        static string Long(string p)
        {
            try { StringBuilder b = new StringBuilder(1024); uint n = GetLongPathNameW(p, b, 1024); if (n > 0 && n < 1024) p = b.ToString(); } catch { }
            return p.Replace('/', '\\').TrimEnd('\\') + "\\";
        }
        public static bool InZip(string folder, string temp)
        {
            string f = Long(folder), t = Long(temp);
            if (t.Length > 4 && f.StartsWith(t, StringComparison.OrdinalIgnoreCase)) return true;
            // the folder names these programs make: Windows "Temp1_name.zip", 7-Zip "7zO...", WinRAR "Rar$EXa...", or a folder inside "name.zip"
            return Regex.IsMatch(f, @"\\(Temp\d+_[^\\]*\.zip|7zO[0-9A-F]{6,}|Rar\$[A-Z]{2}[^\\]*|[^\\]+\.(zip|7z|rar))\\", RegexOptions.IgnoreCase);
        }
        public static bool FilesMissing(string folder)
        {
            return !File.Exists(Path.Combine(folder, "haloce.exe")) && !Directory.Exists(Path.Combine(folder, "maps"));
        }
        public const string ZipText = "SPV3.4 is running from inside the zip file, so it can't find the rest of SPV3. Nothing you change here would be saved.\n\n" +
            "To set it up:\n\n1.  Close this message.\n2.  Right-click the SPV3.4 zip and choose \"Extract All...\".\n3.  Open the new folder it makes.\n4.  Start SPV3.4.exe from there.";
        public const string MissingText = "The other SPV3 files (the maps folder and the game) are not next to SPV3.4.exe.\n\n" +
            "If you copied only SPV3.4.exe out of the zip: right-click the zip, choose \"Extract All...\", and start SPV3.4.exe from the new folder.\n" +
            "If you unpacked an update: its files belong inside your existing SPV3 folder.\n\nOpen the launcher here anyway?";
        // false: don't start
        public static bool Check(string folder)
        {
            try
            {
                if (InZip(folder, Path.GetTempPath())) { MessageBox.Show(ZipText, "SPV3.4 - Extract the zip first", MessageBoxButtons.OK, MessageBoxIcon.Warning); return false; }
                if (FilesMissing(folder)) return MessageBox.Show(MissingText, "SPV3.4 - SPV3 files not found", MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) == DialogResult.Yes;
            }
            catch { }
            return true;
        }
    }

    // ---------------------------------------------------------------- ragdoll body weights (Body Weights window; written to controls\spv3.4_extras.ini)
    class BodyWeight
    {
        public string Key, Name, Words; public int Default;
        BodyWeight(string key, string name, string words, int def) { Key = key; Name = name; Words = words; Default = def; }
        // percent of the MCC Box3D mod's weight. Order matters: the extras DLL uses the first word found in a
        // character's tag path, so "flood" comes before "elite" and "brute" (flood_elite, flood_brute).
        public static readonly BodyWeight[] All = {
            new BodyWeight("bw_flood", "Flood", "flood", 60),
            new BodyWeight("bw_marine", "Marines & ODSTs", "marine", 90),
            new BodyWeight("bw_crewman", "Crewmen", "crewman", 90),
            new BodyWeight("bw_elite", "Elites", "elite", 42),
            new BodyWeight("bw_brute", "Brutes", "brute", 42),
            new BodyWeight("bw_jackal", "Jackals & Skirmishers", "jackal,skirmisher", 42),
            new BodyWeight("bw_grunt", "Grunts", "grunt", 60),
            new BodyWeight("bw_hunter", "Hunters", "hunter", 60),
            new BodyWeight("bw_other", "Everyone else", "", 60) };
        public const int Min = 20, Max = 200;
        public static int Get(Settings s, BodyWeight w)
        {
            int n; if (!int.TryParse(s.Get(w.Key), out n)) n = w.Default;
            return Math.Max(Min, Math.Min(Max, n));
        }
        [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern bool WritePrivateProfileStringW(string section, string key, string value, string file);
        // [ragdoll] enabled / body_weight / body_mass_scale; the rest of the file (and its notes) is left as it is
        public static void WriteExtrasIni(string app, Settings s)
        {
            string ini = Path.Combine(app, @"controls\spv3.4_extras.ini");
            if (!File.Exists(ini)) return;
            System.Globalization.CultureInfo inv = System.Globalization.CultureInfo.InvariantCulture;
            BodyWeight other = All[All.Length - 1];
            double baseW = Get(s, other) / 100.0;
            StringBuilder scale = new StringBuilder();
            foreach (BodyWeight w in All)
            {
                if (w.Words == "") continue;
                string v = (Get(s, w) / 100.0 / baseW).ToString("0.###", inv);
                foreach (string word in w.Words.Split(',')) { if (scale.Length > 0) scale.Append(','); scale.Append(word + "=" + v); }
            }
            WritePrivateProfileStringW("ragdoll", "enabled", s.On("ragdoll") ? "1" : "0", ini);
            WritePrivateProfileStringW("ragdoll", "body_weight", baseW.ToString("0.###", inv), ini);
            WritePrivateProfileStringW("ragdoll", "body_mass_scale", scale.ToString(), ini);
        }
    }

    // ---------------------------------------------------------------- settings (spv3_launcher.ini beside the exe)
    class Settings
    {
        readonly Dictionary<string, string> v = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        readonly string path;
        public Settings(string path)
        {
            this.path = path;
            Def("resolution", "Native"); Def("windowed", "0"); Def("display_mode", "Full Screen"); Def("fov_auto", "1"); Def("fov", "70");
            Def("gpu_high", "1"); Def("check_news", "1"); Def("console", "0"); Def("devmode", "0"); Def("attract", "1");
            Def("cinema_bars", "0"); Def("preset", "High"); Def("pad_layout", "1"); Def("pad_preset", ""); Def("kbm_preset", ControlPresets.Keep); Def("frame_rate", "60 FPS"); Def("eax_audio", "0");
            Def("interpolation", "1"); Def("interp_level", "8"); Def("anisotropic", "1"); Def("display", "1"); Def("res_w", "1920"); Def("res_h", "1080"); Def("doom_mode", "0"); Def("photo_mode", "0");
            Def("gbuffer", "1"); Def("normal_maps", "1"); Def("detail_normal_maps", "1"); Def("specular_maps", "1"); Def("specular_lighting", "1");
            Def("motion_blur", "Low"); Def("mxao", "Low"); Def("dof", "Low");
            Def("bloom", "1"); Def("lens_dirt", "1"); Def("volumetric", "1"); Def("antialiasing", "0"); Def("hud_visor", "1");
            Def("film_grain", "1"); Def("ssr", "0"); Def("deband", "1"); Def("adaptive_hdr", "1");
            Def("ragdoll", "1"); Def("mcc_folder", "");
            foreach (BodyWeight w in BodyWeight.All) Def(w.Key, w.Default.ToString());
            if (File.Exists(path))
            {
                foreach (string line in File.ReadAllLines(path))
                {
                    int i = line.IndexOf('=');
                    if (i > 0) v[line.Substring(0, i).Trim()] = line.Substring(i + 1).Trim();
                }
                // settings from before Display Mode existed: "Run in a window" becomes Windowed
                if (Array.FindIndex(File.ReadAllLines(path), l => l.StartsWith("display_mode=", StringComparison.OrdinalIgnoreCase)) < 0 && Get("windowed") == "1")
                    v["display_mode"] = "Windowed";
                // settings from before the interpolation levels (0.23): the old on / off tick becomes level 8 / Off
                if (Array.FindIndex(File.ReadAllLines(path), l => l.StartsWith("interp_level=", StringComparison.OrdinalIgnoreCase)) < 0)
                    v["interp_level"] = Get("interpolation") == "0" ? "Off" : "8";
            }
        }
        void Def(string k, string val) { v[k] = val; }
        public string Get(string k) { string s; return v.TryGetValue(k, out s) ? s : ""; }
        public bool On(string k) { return Get(k) == "1"; }
        public void Set(string k, string val) { v[k] = val; }
        public Dictionary<string, string> Snapshot() { return new Dictionary<string, string>(v, StringComparer.OrdinalIgnoreCase); }
        public void Restore(Dictionary<string, string> s) { v.Clear(); foreach (KeyValuePair<string, string> kv in s) v[kv.Key] = kv.Value; }
        public void Save()
        {
            List<string> lines = new List<string>();
            foreach (KeyValuePair<string, string> kv in v) lines.Add(kv.Key + "=" + kv.Value);
            lines.Sort(StringComparer.Ordinal);
            File.WriteAllLines(path, lines.ToArray());
        }
    }

    // ---------------------------------------------------------------- display modes (real pixels, whatever the Windows scaling is)
    static class Display
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)]
        struct DEVMODE
        {
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string dmDeviceName;
            public short dmSpecVersion, dmDriverVersion, dmSize, dmDriverExtra;
            public int dmFields, dmPositionX, dmPositionY, dmDisplayOrientation, dmDisplayFixedOutput;
            public short dmColor, dmDuplex, dmYResolution, dmTTOption, dmCollate;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string dmFormName;
            public short dmLogPixels;
            public int dmBitsPerPel, dmPelsWidth, dmPelsHeight, dmDisplayFlags, dmDisplayFrequency;
            public int dmICMMethod, dmICMIntent, dmMediaType, dmDitherType, dmReserved1, dmReserved2, dmPanningWidth, dmPanningHeight;
        }
        [DllImport("user32.dll", CharSet = CharSet.Ansi)]
        static extern bool EnumDisplaySettingsA(string device, int mode, ref DEVMODE dm);
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Ansi)]
        struct DISPLAY_DEVICE
        {
            public int cb;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string DeviceName;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string DeviceString;
            public int StateFlags;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string DeviceID;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)] public string DeviceKey;
        }
        [DllImport("user32.dll", CharSet = CharSet.Ansi)]
        static extern bool EnumDisplayDevicesA(string device, int index, ref DISPLAY_DEVICE dd, int flags);

        // A screen the game can run on. Halo's "-adapter N" counts Direct3D's adapters from 1, and Direct3D lists the
        // primary screen first, then the other screens in Windows' own order - so this list is in that order too.
        public class Monitor
        {
            public string Device, Name; public Rectangle Bounds; public bool Primary; public int Number;
            public string Label { get { return "Display " + Number + (Primary ? " (main)" : "") + " - " + Bounds.Width + " x " + Bounds.Height; } }
        }
        public static List<Monitor> Monitors()
        {
            List<Monitor> list = new List<Monitor>();
            try
            {
                for (int i = 0; i < 32; i++)
                {
                    DISPLAY_DEVICE dd = new DISPLAY_DEVICE(); dd.cb = Marshal.SizeOf(typeof(DISPLAY_DEVICE));
                    if (!EnumDisplayDevicesA(null, i, ref dd, 0)) break;
                    if ((dd.StateFlags & 1) == 0) continue;                       // not part of the desktop
                    DEVMODE dm = new DEVMODE(); dm.dmSize = (short)Marshal.SizeOf(typeof(DEVMODE));
                    if (!EnumDisplaySettingsA(dd.DeviceName, -1, ref dm) || dm.dmPelsWidth <= 0) continue;
                    Monitor m = new Monitor();
                    m.Device = dd.DeviceName; m.Primary = (dd.StateFlags & 4) != 0;
                    m.Bounds = new Rectangle(dm.dmPositionX, dm.dmPositionY, dm.dmPelsWidth, dm.dmPelsHeight);
                    DISPLAY_DEVICE mon = new DISPLAY_DEVICE(); mon.cb = Marshal.SizeOf(typeof(DISPLAY_DEVICE));
                    m.Name = EnumDisplayDevicesA(dd.DeviceName, 0, ref mon, 0) ? mon.DeviceString : dd.DeviceString;
                    if (m.Primary) list.Insert(0, m); else list.Add(m);
                }
            }
            catch { }
            if (list.Count == 0)
            {
                Monitor m = new Monitor(); m.Device = null; m.Primary = true; m.Name = "Screen";
                m.Bounds = Screen.PrimaryScreen.Bounds; list.Add(m);
            }
            for (int i = 0; i < list.Count; i++) list[i].Number = i + 1;
            return list;
        }

        public static Size Native() { return Native(null); }
        public static Size Native(string device)
        {
            try
            {
                DEVMODE dm = new DEVMODE();
                dm.dmSize = (short)Marshal.SizeOf(typeof(DEVMODE));
                if (EnumDisplaySettingsA(device, -1, ref dm) && dm.dmPelsWidth > 0) return new Size(dm.dmPelsWidth, dm.dmPelsHeight);
            }
            catch { }
            return Screen.PrimaryScreen.Bounds.Size;
        }
        public static List<Size> Modes() { return Modes(null); }
        public static List<Size> Modes(string device)
        {
            List<Size> list = new List<Size>();
            try
            {
                DEVMODE dm = new DEVMODE();
                dm.dmSize = (short)Marshal.SizeOf(typeof(DEVMODE));
                for (int i = 0; i < 2000 && EnumDisplaySettingsA(device, i, ref dm); i++)
                {
                    Size s = new Size(dm.dmPelsWidth, dm.dmPelsHeight);
                    if (s.Width >= 800 && s.Height >= 600 && !list.Contains(s)) list.Add(s);
                }
            }
            catch { }
            list.Sort(delegate(Size a, Size b) { return a.Width != b.Width ? b.Width.CompareTo(a.Width) : b.Height.CompareTo(a.Height); });
            return list;
        }
    }

    // ---------------------------------------------------------------- what the old loader (HXE) did, ported
    static class Game
    {
        // Same formula the old SPV3 loader used (HXE OpenSauce.cs, "formula by Mortis"), ported as it was written.
        public static double CalculateFov(double width, double height)
        {
            double w = width - 8, h = height - 8;
            double a = Deg(w / h);
            double b = Deg(1);          // the old code's 4 / 3 was whole-number division, which is 1
            double c = Deg(35);         // 70 / 2
            double x = Math.Atan2(a / b, Math.Tan(c));
            double y = Deg(2 * x) - 9;
            return Math.Truncate(y * 100) / 100;
        }
        static double Deg(double v) { return v * (180 / Math.PI); }

        public const string Marker = ";;; Written by the SPV3.4 launcher from its settings. Do not edit: changes are overwritten.";

        // initc.txt in the game folder is run by OpenSauce when the game starts (same file the old SPV3 loader wrote).
        // A hand-made initc.txt (no launcher marker on its first line, e.g. in the dev folder) is kept once as initc.txt.cl_bak.
        public static void WriteInitc(string app, Settings s, string resume)
        {
            string path = Path.Combine(app, "initc.txt");
            if (File.Exists(path))
            {
                string first = "";
                using (StreamReader rd = new StreamReader(path)) first = rd.ReadLine() ?? "";
                string bak = path + ".cl_bak";
                if (first != Marker && !File.Exists(bak)) File.Copy(path, bak);
            }
            File.WriteAllText(path, StartupScript(s) + (resume ?? ""), Encoding.ASCII);
        }

        // chimera.bin in the profile folder: Chimera saves its settings block (0x808 bytes) there. Positions read from this
        // Chimera build's own code (controls\chimera.dll, 2026-12-04) - they differ from the old loader's notes, whose frame-rate
        // position is this build's vertical FOV (writing it there zoomed the view right in):
        //   0x02 anisotropic filtering (byte)   0x0F interpolation 0-9 (byte, 8 = old SPV3 default)
        //   0x1E uncap cinematics (byte)        0x1F block LOD (byte)
        //   0x28 frame-rate limit (double, 0 = off)   0x34 look deadzone zoom scale (float, 1.0)   0x38 vertical FOV (float, 0 = off)
        // Other settings in an existing file are kept. A missing file is made like the one Chimera makes on its first run.
        static readonly byte[] ChimeraDefaults = {
            0x00, 0x05, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x80, 0x3E, 0x01, 0x00, 0x01, 0x00,
            0x36, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0xA4, 0x70, 0x3D, 0x3E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

        public static void WriteChimera(string profileDir, Settings s)
        {
            string path = Path.Combine(profileDir, "chimera.bin");
            byte[] b = File.Exists(path) ? File.ReadAllBytes(path) : null;
            if (b == null || b.Length != 2056)
            {
                b = new byte[2056];
                Array.Copy(ChimeraDefaults, b, ChimeraDefaults.Length);
            }
            b[0x02] = (byte)(s.On("anisotropic") ? 1 : 0);
            b[0x0F] = (byte)Game.InterpLevel(s);
            b[0x1E] = 1;
            b[0x1F] = 0;
            // frame-rate limit: 60 for "60 FPS" (the default - Halo can misbehave above 60), 90 for "90 FPS (VR)", off for V-Sync
            // and 30 FPS (Halo's own limits). Halo is never started uncapped.
            string fr = s.Get("frame_rate");
            double fps = fr == "90 FPS (VR)" ? 90.0 : (fr == "V-Sync" || fr == "30 FPS") ? 0.0 : 60.0;
            Array.Copy(BitConverter.GetBytes(fps), 0, b, 0x28, 8);
            // repair what test builds 0.8-0.11 wrote at 0x34-0x3B: zoom scale back to 1.0, vertical FOV back to off
            if (BitConverter.ToSingle(b, 0x34) == 0f) Array.Copy(BitConverter.GetBytes(1.0f), 0, b, 0x34, 4);
            float vfov = BitConverter.ToSingle(b, 0x38);
            if (vfov == 3.21875f || vfov == 3.0f || float.IsNaN(vfov)) Array.Copy(BitConverter.GetBytes(0f), 0, b, 0x38, 4);
            File.WriteAllBytes(path, b);
        }

        public static string StartupScript(Settings s)
        {
            StringBuilder o = new StringBuilder();
            o.AppendLine(Marker);
            o.AppendLine("set loud_dialog_hack " + (s.On("cinema_bars") ? "0" : "1"));
            o.AppendLine("player_autoaim 1");          // fixed at the old SPV3 loader's defaults (not shown as options)
            o.AppendLine("player_magnetism 1");
            o.AppendLine("mouse_acceleration 0");
            o.AppendLine("set rasterizer_hud_motion_sensor " + (s.On("photo_mode") ? "0" : "1"));   // photo mode hides it, as the old loader did
            if (s.On("attract")) o.AppendLine("play_bink_movie attract.bik");
            o.AppendLine("set rasterizer_soft_filter " + (s.On("volumetric") ? "true" : "false"));
            o.AppendLine("set use_super_remote_players_action_update " + (s.On("lens_dirt") ? "false" : "true"));
            o.AppendLine("set use_new_vehicle_update_scheme " + (s.On("film_grain") ? "false" : "true"));
            o.AppendLine("set multiplayer_draw_teammates_names " + (s.On("hud_visor") ? "false" : "true"));
            o.AppendLine("set error_suppress_all " + (s.On("ssr") ? "true" : "false"));
            o.AppendLine("set director_camera_switch_fast " + (s.On("adaptive_hdr") ? "0" : "1"));
            o.AppendLine("set display_precache_progress " + (s.On("deband") ? "true" : "false"));
            string mb = s.Get("motion_blur");
            o.AppendLine("set multiplayer_hit_sound_volume " + (mb == "High" ? "1.3" : mb == "Low" ? "1.2" : mb == "Built-in" ? "1.1" : "1.0"));
            string ao = s.Get("mxao");
            o.AppendLine("set cl_remote_player_action_queue_limit " + (ao == "High" ? "4" : ao == "Low" ? "3" : "2"));
            string dof = s.Get("dof");
            o.AppendLine("set cl_remote_player_action_queue_tick_limit " + (dof == "High" ? "8" : dof == "Low" ? "7" : "6"));
            return o.ToString();
        }

        static string B(Settings s, string key) { return s.On(key) ? "true" : "false"; }
        // Chimera frame interpolation level 0-9 ("Off" = 0; 8 = the old SPV3 default)
        public static readonly string[] InterpLevels = { "Off", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
        public static int InterpLevel(Settings s)
        {
            int i = Array.IndexOf(InterpLevels, s.Get("interp_level"));
            return i < 0 ? 8 : i;
        }

        // The six presets of the old SPV3 loader, with its Chimera lines (frame interpolation, anisotropic filtering).
        // Order: gbuffer, adaptive_hdr, hud_visor, film_grain, volumetric, lens_dirt, motion_blur, dof, mxao, ssr, deband,
        //        normal_maps, detail_normal_maps, specular_maps, specular_lighting, bloom, interpolation, anisotropic
        public static readonly string[] PresetNames = { "Very Low", "Low", "Medium", "High", "Very High", "Ultra" };
        static readonly string[] PresetKeys = { "gbuffer", "adaptive_hdr", "hud_visor", "film_grain", "volumetric", "lens_dirt", "motion_blur", "dof", "mxao", "ssr", "deband",
                                                "normal_maps", "detail_normal_maps", "specular_maps", "specular_lighting", "bloom", "interp_level", "anisotropic" };
        static readonly string[][] PresetValues = {
            new string[] { "0", "1", "0", "0", "0", "0", "Off", "Off", "Off", "0", "0", "0", "0", "0", "0", "0", "Off", "0" },
            new string[] { "1", "1", "0", "0", "1", "1", "Off", "Off", "Off", "0", "0", "1", "0", "0", "1", "0", "8", "0" },
            new string[] { "1", "1", "1", "0", "1", "1", "Built-in", "Low", "Off", "0", "1", "1", "1", "1", "1", "1", "8", "1" },
            new string[] { "1", "1", "1", "1", "1", "1", "Low", "Low", "Low", "0", "1", "1", "1", "1", "1", "1", "8", "1" },
            new string[] { "1", "1", "1", "1", "1", "1", "High", "High", "High", "0", "1", "1", "1", "1", "1", "1", "8", "1" },
            new string[] { "1", "1", "1", "1", "1", "1", "High", "High", "High", "1", "1", "1", "1", "1", "1", "1", "8", "1" } };
        public static void ApplyPreset(Settings s, string name)
        {
            int i = Array.IndexOf(PresetNames, name);
            if (i < 0) return;
            for (int k = 0; k < PresetKeys.Length; k++) s.Set(PresetKeys[k], PresetValues[i][k]);
            s.Set("preset", name);
        }
        public static string MatchingPreset(Settings s)
        {
            for (int i = 0; i < PresetNames.Length; i++)
            {
                bool same = true;
                for (int k = 0; k < PresetKeys.Length && same; k++) same = s.Get(PresetKeys[k]) == PresetValues[i][k];
                if (same) return PresetNames[i];
            }
            return "Custom";
        }

        public static string OpenSauceXml(Settings s, double fov, string app)
        {
            string t = s.On("bloom") ? "true" : "false";
            string aa = s.On("antialiasing") ? "true" : "false";
            string mb = s.Get("motion_blur") == "Built-in" ? "true" : "false";
            string gb = B(s, "gbuffer"), nm = B(s, "normal_maps"), dn = B(s, "detail_normal_maps"), sm = B(s, "specular_maps"), sl = B(s, "specular_lighting");
            string f = fov.ToString("0.00", System.Globalization.CultureInfo.InvariantCulture);
            return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n<OpenSauce>\r\n"
                + "\t<CacheFiles>\r\n\t\t<CheckYeloFilesFirst>true</CheckYeloFilesFirst>\r\n\t\t<MainMenuScenario/>\r\n\t</CacheFiles>\r\n"
                + "\t<Rasterizer>\r\n\t\t<GBuffer>\r\n\t\t\t<Enabled>" + gb + "</Enabled>\r\n\t\t</GBuffer>\r\n"
                + "\t\t<Upgrades>\r\n\t\t\t<MaximumRenderedTriangles>true</MaximumRenderedTriangles>\r\n\t\t</Upgrades>\r\n"
                + "\t\t<ShaderExtensions>\r\n\t\t\t<Enabled>true</Enabled>\r\n\t\t\t<Rasterizer>\r\n\t\t\t\t<ShaderExtensions>\r\n"
                + "\t\t\t\t\t<Object>\r\n\t\t\t\t\t\t<NormalMaps>" + nm + "</NormalMaps>\r\n\t\t\t\t\t\t<DetailNormalMaps>" + dn + "</DetailNormalMaps>\r\n\t\t\t\t\t\t<SpecularMaps>" + sm + "</SpecularMaps>\r\n\t\t\t\t\t\t<SpecularLighting>" + sl + "</SpecularLighting>\r\n\t\t\t\t\t</Object>\r\n"
                + "\t\t\t\t\t<Environment>\r\n\t\t\t\t\t\t<DiffuseDirectionalLightmaps>true</DiffuseDirectionalLightmaps>\r\n\t\t\t\t\t\t<SpecularDirectionalLightmaps>true</SpecularDirectionalLightmaps>\r\n\t\t\t\t\t</Environment>\r\n"
                + "\t\t\t\t\t<Effect>\r\n\t\t\t\t\t\t<DepthFade>true</DepthFade>\r\n\t\t\t\t\t</Effect>\r\n"
                + "\t\t\t\t</ShaderExtensions>\r\n\t\t\t</Rasterizer>\r\n\t\t</ShaderExtensions>\r\n"
                + "\t\t<PostProcessing>\r\n\t\t\t<MotionBlur>\r\n\t\t\t\t<Enabled>" + mb + "</Enabled>\r\n\t\t\t\t<BlurAmount>1</BlurAmount>\r\n\t\t\t</MotionBlur>\r\n"
                + "\t\t\t<Bloom>\r\n\t\t\t\t<Enabled>" + t + "</Enabled>\r\n\t\t\t</Bloom>\r\n"
                + "\t\t\t<AntiAliasing>\r\n\t\t\t\t<Enabled>" + aa + "</Enabled>\r\n\t\t\t</AntiAliasing>\r\n"
                + "\t\t\t<ExternalEffects>\r\n\t\t\t\t<Enabled>true</Enabled>\r\n\t\t\t</ExternalEffects>\r\n"
                + "\t\t\t<MapEffects>\r\n\t\t\t\t<Enabled>false</Enabled>\r\n\t\t\t</MapEffects>\r\n\t\t</PostProcessing>\r\n\t</Rasterizer>\r\n"
                + "\t<Camera>\r\n\t\t<FieldOfView>" + f + "</FieldOfView>\r\n\t\t<IgnoreFOVChangeInCinematics>true</IgnoreFOVChangeInCinematics>\r\n\t\t<IgnoreFOVChangeInMainMenu>true</IgnoreFOVChangeInMainMenu>\r\n\t</Camera>\r\n"
                + "\t<Networking>\r\n\t\t<GameSpy>\r\n\t\t\t<NoUpdateCheck>true</NoUpdateCheck>\r\n\t\t</GameSpy>\r\n\t\t<MapDownload>\r\n\t\t\t<Enabled>false</Enabled>\r\n\t\t</MapDownload>\r\n\t</Networking>\r\n"
                + "\t<Objects>\r\n\t\t<VehicleRemapperEnabled>true</VehicleRemapperEnabled>\r\n" + WeaponPositions(app, s) + "\t</Objects>\r\n"
                + "\t<HUD>\r\n\t\t<ShowHUD>" + (s.On("photo_mode") ? "false" : "true") + "</ShowHUD>\r\n\t\t<ScaleHUD>true</ScaleHUD>\r\n\t\t<HUDScale>\r\n\t\t\t<X>1</X>\r\n\t\t\t<Y>1</Y>\r\n\t\t</HUDScale>\r\n\t</HUD>\r\n</OpenSauce>\r\n";
        }

        // DOOM mode (weapons moved to the centre) and Photo mode (weapons moved out of view): the old loader's
        // doom.bin / photo.bin in the game folder - raw-deflate, UTF-16 XML lists of weapon names and I/J/K offsets.
        // Written into OpenSauce's weapon view positions. Neither file: nothing written.
        public static string WeaponPositions(string app, Settings s)
        {
            string file = s.On("photo_mode") ? "photo.bin" : s.On("doom_mode") ? "doom.bin" : null;
            if (file == null) return "";
            try
            {
                string text;
                using (var src = new MemoryStream(File.ReadAllBytes(Path.Combine(app, file))))
                using (var z = new System.IO.Compression.DeflateStream(src, System.IO.Compression.CompressionMode.Decompress))
                using (var r = new StreamReader(z, Encoding.Unicode)) text = r.ReadToEnd();
                StringBuilder o = new StringBuilder("\t\t<Weapon>\r\n\t\t\t<Positions>\r\n");
                var num = System.Globalization.CultureInfo.InvariantCulture;
                foreach (Match m in Regex.Matches(text, @"<Weapon>(.*?)</Weapon>", RegexOptions.Singleline))
                {
                    string w = m.Groups[1].Value;
                    Match n = Regex.Match(w, @"<Name>(.*?)</Name>", RegexOptions.Singleline);
                    if (!n.Success) continue;                       // the empty <Name /> entry is skipped
                    double i, j, k;
                    if (!double.TryParse(Tag(w, "I"), System.Globalization.NumberStyles.Float, num, out i) ||
                        !double.TryParse(Tag(w, "J"), System.Globalization.NumberStyles.Float, num, out j) ||
                        !double.TryParse(Tag(w, "K"), System.Globalization.NumberStyles.Float, num, out k)) continue;
                    o.Append("\t\t\t\t<Weapon>\r\n\t\t\t\t\t<Name>" + n.Groups[1].Value + "</Name>\r\n\t\t\t\t\t<Position>\r\n");
                    o.Append("\t\t\t\t\t\t<I>" + i.ToString("R", num) + "</I>\r\n\t\t\t\t\t\t<J>" + j.ToString("R", num) + "</J>\r\n\t\t\t\t\t\t<K>" + k.ToString("R", num) + "</K>\r\n");
                    o.Append("\t\t\t\t\t</Position>\r\n\t\t\t\t</Weapon>\r\n");
                }
                return o.Append("\t\t\t</Positions>\r\n\t\t</Weapon>\r\n").ToString();
            }
            catch { return ""; }
        }
        static string Tag(string xml, string name)
        {
            Match m = Regex.Match(xml, "<" + name + ">(.*?)</" + name + ">");
            return m.Success ? m.Groups[1].Value.Trim() : "";
        }

        const string GpuKey = @"Software\Microsoft\DirectX\UserGpuPreferences";
        public static string ApplyGpuPreference(string exe, bool high)
        {
            try
            {
                using (RegistryKey k = Registry.CurrentUser.CreateSubKey(GpuKey))
                {
                    if (high) { k.SetValue(exe, "GpuPreference=2;", RegistryValueKind.String); return "set to high performance"; }
                    if (k.GetValue(exe) != null) k.DeleteValue(exe, false);
                    return "left to Windows";
                }
            }
            catch (Exception e) { return "could not be set (" + e.Message + ")"; }
        }
        public static string ReadGpuPreference(string exe)
        {
            try
            {
                using (RegistryKey k = Registry.CurrentUser.OpenSubKey(GpuKey))
                {
                    object o = k == null ? null : k.GetValue(exe);
                    return o == null ? "none" : o.ToString();
                }
            }
            catch { return "unknown"; }
        }
    }

    // ---------------------------------------------------------------- checks used by the status tiles and the test report
    // ---------------------------------------------------------------- SPV3 for MCC (0.28): installs the kit in <SPV3 folder>\mcc into MCC
    // The kit (made by _claude_spv3_mcc_kit.bat) holds:
    //   kit.txt                  version, the MCC halo1.dll the SPV3 wrapper was made for (SHA-256), Workshop items
    //   files\<MCC folder>\...   copied into MCC as they are (halo1\spv3mcc\halo1_wrapper.dll becomes halo1\halo1.dll;
    //                            MCC's own halo1.dll is kept as halo1\halo1_mcc.dll, which the wrapper loads)
    //   templates\spv3mcc.ini    {SPV3} = this SPV3 folder (the wrapper reads the SPV3 maps from here), {SPV3MCC} = halo1\spv3mcc
    //   templates\spv3menu.ini   settings of the SPV3 menu DLL (MCC\Binaries\Win64\version.dll)
    //   texturepacks\            gold UI patches, applied to the player's own copies of MCC's UI texture packs
    // Everything installed is listed in MCC\spv3_installed.txt (with fingerprints) so Remove takes out exactly that and
    // puts back what was there before (kept in MCC\spv3_backup\). Files someone changed after the install are left alone.
    static class MccKit
    {
        public const string ManifestName = "spv3_installed.txt";
        public class Kit { public string Dir, Version = "", Halo1Sha = ""; public long Halo1Size; public List<string[]> Workshop = new List<string[]>(); }
        public static Kit Load(string app)
        {
            string dir = Path.Combine(app, "mcc"), kt = Path.Combine(dir, "kit.txt");
            if (!File.Exists(kt) || !Directory.Exists(Path.Combine(dir, "files"))) return null;
            Kit k = new Kit(); k.Dir = dir;
            foreach (string raw in File.ReadAllLines(kt))
            {
                string l = raw.Trim(); if (l.Length == 0 || l.StartsWith("#")) continue;
                int e = l.IndexOf('='); if (e < 0) continue;
                string key = l.Substring(0, e).Trim(), v = l.Substring(e + 1).Trim();
                if (key == "version") k.Version = v;
                else if (key == "halo1_sha256") k.Halo1Sha = v.ToLowerInvariant();
                else if (key == "halo1_size") long.TryParse(v, out k.Halo1Size);
                else if (key == "workshop") { int e2 = v.IndexOf('='); if (e2 > 0 && Regex.IsMatch(v.Substring(0, e2), "^[0-9]{5,12}$")) k.Workshop.Add(new string[] { v.Substring(0, e2), v.Substring(e2 + 1) }); }
            }
            return k;
        }
        // ---- the kit comes from the internet when Install is pressed ("mcc_kit" in news.json: version, url, sha256, size):
        // downloaded, checked against its fingerprint, unpacked next to its final place, then swapped in as <SPV3>\mcc.
        public class Online { public string Version = "", Url = "", Sha = ""; public long Size; }
        public static bool WantOnline(Kit local, Online on) { return on != null && (local == null || string.CompareOrdinal(on.Version, local.Version) > 0); }
        // returns null when the kit is in place, else what went wrong (the kit that was there stays as it was)
        public static string Fetch(string app, Online on, Func<string, System.Net.WebResponse> open, Action<string> log, Action<long, long> progress)
        {
            if (on.Sha.Length != 64) return "The MCC files have no fingerprint in the update list, so they can't be checked.";
            string zip = Path.Combine(app, "mcc_download.part"), fresh = Path.Combine(app, "mcc_new"), dir = Path.Combine(app, "mcc"), old = Path.Combine(app, "mcc_old");
            try
            {
                log("Downloading the SPV3 for MCC files...");
                using (System.Net.WebResponse rs = open(on.Url))
                using (Stream src = rs.GetResponseStream())
                using (FileStream dst = File.Create(zip))
                {
                    byte[] buf = new byte[1 << 16]; int n; long got = 0; int tick = Environment.TickCount;
                    while ((n = src.Read(buf, 0, buf.Length)) > 0)
                    {
                        dst.Write(buf, 0, n); got += n;
                        if (on.Size > 0 && got > on.Size) throw new Exception("the download is bigger than it should be");
                        if (Environment.TickCount - tick > 250) { tick = Environment.TickCount; progress(got, on.Size); }
                    }
                }
                long len = new FileInfo(zip).Length;
                if (on.Size > 0 && len != on.Size) throw new Exception("the download stopped early (" + len + " of " + on.Size + " bytes)");
                if (Sha(zip) != on.Sha) throw new Exception("the download does not match its fingerprint");
                log("Download checked. Unpacking...");
                if (Directory.Exists(fresh)) Directory.Delete(fresh, true);
                string root = Path.GetFullPath(fresh).TrimEnd('\\') + "\\"; int files = 0;
                using (FileStream zs = File.OpenRead(zip))
                using (System.IO.Compression.ZipArchive za = new System.IO.Compression.ZipArchive(zs, System.IO.Compression.ZipArchiveMode.Read))
                    foreach (System.IO.Compression.ZipArchiveEntry e in za.Entries)
                    {
                        string en = e.FullName.Replace('/', '\\');
                        if (en.EndsWith("\\")) continue;
                        if (!en.StartsWith("mcc\\", StringComparison.OrdinalIgnoreCase)) continue;
                        string to = Path.GetFullPath(Path.Combine(fresh, en.Substring(4)));
                        if (!to.StartsWith(root, StringComparison.OrdinalIgnoreCase)) throw new Exception("the zip has a file outside its folder");
                        Directory.CreateDirectory(Path.GetDirectoryName(to));
                        using (Stream src = e.Open()) using (FileStream dst = File.Create(to)) src.CopyTo(dst);
                        files++;
                    }
                if (!File.Exists(Path.Combine(fresh, "kit.txt")) || !Directory.Exists(Path.Combine(fresh, "files"))) throw new Exception("the zip is not an SPV3 for MCC kit");
                if (Directory.Exists(old)) Directory.Delete(old, true);
                if (Directory.Exists(dir)) MoveDir(dir, old);
                try { MoveDir(fresh, dir); }
                catch { if (Directory.Exists(old) && !Directory.Exists(dir)) MoveDir(old, dir); throw; }
                try { if (Directory.Exists(old)) Directory.Delete(old, true); } catch { }
                log(files + " files ready");
                return null;
            }
            catch (Exception e) { return e.Message; }
            finally { try { File.Delete(zip); } catch { } try { if (Directory.Exists(fresh)) Directory.Delete(fresh, true); } catch { } }
        }
        // antivirus or a sync program can hold a folder for a moment right after it is written
        static void MoveDir(string from, string to)
        {
            for (int i = 0; ; i++) { try { Directory.Move(from, to); return; } catch (Exception) { if (i >= 20) throw; System.Threading.Thread.Sleep(500); } }
        }
        public static Dictionary<string, string> Manifest(string mcc)
        {
            Dictionary<string, string> m = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            string p = mcc == null ? null : Path.Combine(mcc, ManifestName);
            if (p == null || !File.Exists(p)) return null;
            foreach (string l in File.ReadAllLines(p)) { int t = l.IndexOf('\t'); if (t > 0) m[l.Substring(0, t)] = l.Substring(t + 1); }
            return m;
        }
        public static bool Running() { try { return Process.GetProcessesByName("MCC-Win64-Shipping").Length > 0; } catch { return false; } }
        static string H1(string mcc) { return Path.Combine(mcc, "halo1"); }
        // the MCC halo1.dll in use: MCC's own one, or the copy the wrapper loads
        static string OriginalHalo1(string mcc)
        {
            string h = Path.Combine(H1(mcc), "halo1.dll"), m = Path.Combine(H1(mcc), "halo1_mcc.dll");
            if (File.Exists(h) && new FileInfo(h).Length > 1000000) return h;   // MCC's own (never installed, or MCC updated it back)
            return File.Exists(m) ? m : null;
        }
        public static string Describe(string app, string mcc, out bool installed, out bool needsWork)
        {
            installed = false; needsWork = false;
            if (mcc == null) return "Press Install and choose the folder MCC is in. The Steam version of MCC is needed.";
            Kit k = Load(app);
            Dictionary<string, string> man = Manifest(mcc);
            if (man == null) { needsWork = true; return "SPV3 is not installed in MCC. Press Install: everything it needs is downloaded and set up for you."; }
            installed = true;
            string ver; man.TryGetValue("#version", out ver);
            string h = Path.Combine(H1(mcc), "halo1.dll");
            if (File.Exists(h) && new FileInfo(h).Length > 1000000)
            {
                needsWork = true;
                if (k != null && k.Halo1Sha.Length > 0 && Sha(h) != k.Halo1Sha) return "MCC has been updated, which switched SPV3 off. This SPV3 for MCC kit was made for the previous MCC version: wait for an SPV3 update.";
                return "Steam repaired MCC's files, which switched SPV3 off. Press Install to put it back.";
            }
            if (k != null && k.Version != ver) { needsWork = true; return "SPV3 for MCC " + ver + " is installed; " + k.Version + " is ready to install."; }
            return "SPV3 for MCC " + ver + " is installed.";
        }

        // ---- install. log(text) reports each step; returns null when done, else the reason it stopped (nothing half-done
        // is left: every file is copied in place only after its backup is made, and the manifest is rewritten at the end)
        public static string Install(string app, string mcc, Action<string> log)
        {
            Kit k = Load(app);
            if (k == null) return "The SPV3 for MCC files (the mcc folder next to SPV3.4.exe) are missing.";
            if (Running()) return "MCC is running. Close it, then press Install again.";
            string h1 = H1(mcc), cur = Path.Combine(h1, "halo1.dll"), keep = Path.Combine(h1, "halo1_mcc.dll");
            string orig = OriginalHalo1(mcc);
            if (orig == null) return "MCC's own halo1.dll was not found. In Steam, verify MCC's files, then try again.";
            string osha = Sha(orig);
            if (k.Halo1Sha.Length > 0 && osha != k.Halo1Sha)
                return "This SPV3 for MCC kit was made for a different MCC version (MCC has been updated since). SPV3 for MCC needs an update before it can be installed; nothing was changed.";
            string bak = Path.Combine(mcc, "spv3_backup");
            Dictionary<string, string> old = Manifest(mcc) ?? new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            List<string> lines = new List<string>();
            lines.Add("#version\t" + k.Version); lines.Add("#spv3\t" + app); lines.Add("#installed\t" + DateTime.Now.ToString("yyyy-MM-dd HH:mm"));
            Func<string, string> mccPath = delegate (string rel) { return Path.Combine(mcc, rel); };
            Action<string> backup = delegate (string rel)
            {
                string dst = mccPath(rel), b = Path.Combine(bak, rel);
                if (old.ContainsKey(rel) || !File.Exists(dst) || File.Exists(b)) return;   // ours from before, nothing there, or already kept
                if (rel.Equals(@"MCC\Binaries\Win64\version.dll", StringComparison.OrdinalIgnoreCase) && IsSpv3Menu(dst)) return;   // an older SPV3 menu
                Directory.CreateDirectory(Path.GetDirectoryName(b)); File.Copy(dst, b, false);
                log("Kept the existing " + rel + " in spv3_backup");
            };
            // a different mod's version.dll: don't take it over. An SPV3 menu DLL put in by hand or by the team's older test
            // bats (no spv3_installed.txt) is ours: it is replaced, and not kept in spv3_backup (Remove takes it out)
            string vd = @"MCC\Binaries\Win64\version.dll";
            bool ourOldMenu = File.Exists(mccPath(vd)) && !old.ContainsKey(vd) && IsSpv3Menu(mccPath(vd));
            if (ourOldMenu) log("An older SPV3 menu (MCC\\Binaries\\Win64\\version.dll) is there: it will be updated");
            if (File.Exists(mccPath(vd)) && !old.ContainsKey(vd) && !ourOldMenu)
                return "Another MCC mod already uses MCC\\Binaries\\Win64\\version.dll. Remove that mod first (SPV3's menu needs that file); nothing was changed.";
            bool done = false;
            try
            {
            // 1. MCC's own halo1.dll -> halo1_mcc.dll
            if (orig == cur) { File.Copy(cur, keep, true); log("MCC's own halo1.dll kept as halo1\\halo1_mcc.dll"); }
            // 2. every kit file
            string files = Path.Combine(k.Dir, "files");
            int n = 0;
            foreach (string src in Directory.GetFiles(files, "*", SearchOption.AllDirectories))
            {
                string rel = src.Substring(files.Length + 1);
                backup(rel);
                Directory.CreateDirectory(Path.GetDirectoryName(mccPath(rel)));
                File.Copy(src, mccPath(rel), true);
                lines.Add(rel + "\t" + Sha(src)); n++;
            }
            log(n + " SPV3 files copied into MCC");
            // 3. the wrapper takes halo1.dll's place
            string wr = Path.Combine(h1, @"spv3mcc\halo1_wrapper.dll");
            File.Copy(wr, cur, true); lines.Add(@"halo1\halo1.dll" + "\t" + Sha(wr)); lines.Add(@"halo1\halo1_mcc.dll" + "\t" + osha);
            log("SPV3 wrapper installed as halo1\\halo1.dll");
            // 4. settings files from the templates
            string sm = Path.Combine(h1, "spv3mcc");
            string ini = File.ReadAllText(Path.Combine(k.Dir, @"templates\spv3mcc.ini")).Replace("{SPV3MCC}", sm).Replace("{SPV3}", app);
            WriteSetting(mcc, @"halo1\spv3mcc\spv3mcc.ini", ini, old, backup, lines);
            WriteSetting(mcc, @"MCC\Binaries\Win64\spv3menu.ini", File.ReadAllText(Path.Combine(k.Dir, @"templates\spv3menu.ini")), old, backup, lines);
            log("SPV3 maps linked from " + app + "\\maps");
            // 5. gold UI texture packs, made from this PC's own MCC files
            string tpDir = Path.Combine(k.Dir, "texturepacks"), hashes = Path.Combine(tpDir, "hashes.txt");
            if (File.Exists(hashes))
                foreach (string hl in File.ReadAllLines(hashes))
                {
                    string[] f = hl.Trim().Split(' '); if (f.Length < 4) continue;
                    string rel = @"MCC\Binaries\Win64\spv3menu\gold\texturepacks\" + f[0] + ".temp.bin";
                    string msg = GoldPack(Path.Combine(mcc, @"Data\ui\texturepacks\" + f[0] + ".temp.bin"), Path.Combine(tpDir, f[0] + ".goldpatch.gz"), mccPath(rel), long.Parse(f[1]), f[2], f[3]);
                    if (msg == null) { lines.Add(rel + "\t" + f[3]); log("Gold menus: " + f[0] + " done"); }
                    else log("Gold menus: " + f[0] + " left blue (" + msg + ")");
                }
            // 6. what we used to install that this kit no longer has: remove it (only if unchanged)
            HashSet<string> now = new HashSet<string>(StringComparer.OrdinalIgnoreCase); foreach (string l in lines) now.Add(l.Split('\t')[0]);
            foreach (KeyValuePair<string, string> o in old)
                if (!o.Key.StartsWith("#") && !now.Contains(o.Key)) RemoveOne(mcc, o.Key, o.Value, bak, log);
            File.WriteAllLines(Path.Combine(mcc, ManifestName), lines.ToArray());
            done = true;
            }
            finally
            {
                // stopped part way: record what was put in so Remove (or the next Install) can still find it
                if (!done && lines.Count > 3) try { lines[0] = "#version\tpartial"; File.WriteAllLines(Path.Combine(mcc, ManifestName), lines.ToArray()); } catch { }
            }
            log("Done. Subscribe to the Workshop items on the right (once), then start MCC with anti-cheat disabled: SPV3 is in the Campaigns menu.");
            return null;
        }
        // the SPV3 menu DLL says so in its text ("SPV3 menu for MCC - test build N")
        static bool IsSpv3Menu(string path)
        {
            try { byte[] b = File.ReadAllBytes(path); return b.Length < 4000000 && Encoding.ASCII.GetString(b).Contains("SPV3 menu for MCC"); }
            catch { return false; }
        }
        static void WriteSetting(string mcc, string rel, string text, Dictionary<string, string> old, Action<string> backup, List<string> lines)
        {
            backup(rel);
            string p = Path.Combine(mcc, rel);
            Directory.CreateDirectory(Path.GetDirectoryName(p));
            File.WriteAllText(p, text);
            lines.Add(rel + "\t" + Sha(p));
        }
        // MCC's texture pack + SPV3's patch (gzip: "SPV3GTP1", then offset u32, length u32, bytes ...) -> gold copy
        static string GoldPack(string src, string patch, string dst, long size, string inSha, string outSha)
        {
            if (File.Exists(dst) && Sha(dst) == outSha) return null;
            if (!File.Exists(src) || !File.Exists(patch)) return "file missing";
            if (new FileInfo(src).Length != size || Sha(src) != inSha) return "MCC's file is a different version";
            byte[] b = File.ReadAllBytes(src), p;
            using (FileStream fs = File.OpenRead(patch))
            using (System.IO.Compression.GZipStream gz = new System.IO.Compression.GZipStream(fs, System.IO.Compression.CompressionMode.Decompress))
            using (MemoryStream ms = new MemoryStream()) { gz.CopyTo(ms); p = ms.ToArray(); }
            if (p.Length < 8 || Encoding.ASCII.GetString(p, 0, 8) != "SPV3GTP1") return "bad patch file";
            int i = 8;
            while (i + 8 <= p.Length)
            {
                uint off = BitConverter.ToUInt32(p, i), len = BitConverter.ToUInt32(p, i + 4); i += 8;
                if (off + (long)len > b.Length || i + (long)len > p.Length) return "bad patch file";
                Buffer.BlockCopy(p, i, b, (int)off, (int)len); i += (int)len;
            }
            Directory.CreateDirectory(Path.GetDirectoryName(dst));
            File.WriteAllBytes(dst, b);
            if (Sha(dst) != outSha) { File.Delete(dst); return "result did not check out"; }
            return null;
        }
        static void RemoveOne(string mcc, string rel, string sha, string bak, Action<string> log)
        {
            string p = Path.Combine(mcc, rel), b = Path.Combine(bak, rel);
            if (rel.Equals(@"halo1\halo1_mcc.dll", StringComparison.OrdinalIgnoreCase)) return;   // handled by Remove
            if (File.Exists(p))
            {
                if (Sha(p) != sha) { log("Left " + rel + " alone (it was changed after SPV3 installed it)"); return; }
                File.Delete(p);
            }
            if (File.Exists(b)) { Directory.CreateDirectory(Path.GetDirectoryName(p)); File.Move(b, p); log("Put back the earlier " + rel); }
        }
        public static string Remove(string mcc, Action<string> log)
        {
            if (Running()) return "MCC is running. Close it, then press Remove again.";
            Dictionary<string, string> man = Manifest(mcc);
            if (man == null) return "SPV3 is not installed in MCC.";
            string h1 = H1(mcc), cur = Path.Combine(h1, "halo1.dll"), keep = Path.Combine(h1, "halo1_mcc.dll"), bak = Path.Combine(mcc, "spv3_backup");
            // MCC's own halo1.dll back first: if this works, MCC is plain MCC again whatever happens next
            if (File.Exists(keep) && (!File.Exists(cur) || new FileInfo(cur).Length < 1000000)) { File.Copy(keep, cur, true); log("MCC's own halo1.dll put back"); }
            foreach (KeyValuePair<string, string> e in man)
                if (!e.Key.StartsWith("#") && !e.Key.Equals(@"halo1\halo1.dll", StringComparison.OrdinalIgnoreCase)) RemoveOne(mcc, e.Key, e.Value, bak, log);
            if (File.Exists(keep) && File.Exists(cur) && new FileInfo(cur).Length > 1000000) File.Delete(keep);
            foreach (string d in new string[] { @"halo1\spv3mcc\pp", @"halo1\spv3mcc", @"MCC\Binaries\Win64\spv3menu", bak })
                try { DeleteEmptyDirs(Path.Combine(mcc, d)); } catch { }
            File.Delete(Path.Combine(mcc, ManifestName));
            log("SPV3 removed from MCC. MCC is back to normal and can be played with anti-cheat on.");
            return null;
        }
        static void DeleteEmptyDirs(string d)
        {
            if (!Directory.Exists(d)) return;
            foreach (string s in Directory.GetDirectories(d)) DeleteEmptyDirs(s);
            if (Directory.GetFileSystemEntries(d).Length == 0) Directory.Delete(d);
        }
        static string Sha(string path)
        {
            using (System.Security.Cryptography.SHA256 s = System.Security.Cryptography.SHA256.Create())
            using (FileStream f = File.OpenRead(path))
                return BitConverter.ToString(s.ComputeHash(f)).Replace("-", "").ToLowerInvariant();
        }
    }

    static class Checks
    {
        public static readonly string[] RequiredFiles = {
            "haloce.exe", "dinput8.dll", "OpenSauceUI.pak", @"shaders\pp_shaders.shd", @"shaders\gbuffer_shaders.shd", @"shaders\vsh_OS.enc",
            @"shaders\EffectCollection_ps_2_a.enc", @"shaders\EffectCollection_ps_2_b.enc", "msvcr120.dll", "msvcp120.dll", "D3DX9_43.DLL",
            "binkw32.dll", "strings.dll", "Keystone.dll", "attract.bik", "config.txt" };

        public static List<string> MissingFiles(string app)
        {
            List<string> m = new List<string>();
            foreach (string f in RequiredFiles) if (!File.Exists(Path.Combine(app, f))) m.Add(f);
            if (!Directory.Exists(Path.Combine(app, "maps"))) m.Add(@"maps\ (folder)");
            return m;
        }
        public static bool FileContains(string path, string text)
        {
            try
            {
                byte[] d = File.ReadAllBytes(path); byte[] p = Encoding.ASCII.GetBytes(text);
                for (int i = 0; i <= d.Length - p.Length; i++)
                {
                    int j = 0;
                    while (j < p.Length && d[i + j] == p[j]) j++;
                    if (j == p.Length) return true;
                }
            }
            catch { }
            return false;
        }
        public static string DocumentsHalo() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), @"My Games\Halo CE"); }
        public static string ProgramDataOs() { return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData), "Kornner Studios"); }
        // Halo Custom Edition's installer writes this key (with the CD key). SPV3 needs it even though it ships its own game files.
        public static bool HaloCeInstalled()
        {
            foreach (RegistryView view in new RegistryView[] { RegistryView.Registry32, RegistryView.Registry64 })
            {
                try
                {
                    using (RegistryKey b = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, view))
                    using (RegistryKey k = b.OpenSubKey(@"SOFTWARE\Microsoft\Microsoft Games\Halo CE"))
                        if (k != null) return true;
                }
                catch { }
            }
            return false;
        }
        // Running under Wine / Proton (Linux, Steam Deck)? Wine's ntdll has wine_get_version.
        [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetModuleHandleA(string name);
        [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module, string name);
        [DllImport("ntdll.dll", EntryPoint = "wine_get_version", CallingConvention = CallingConvention.Cdecl)] static extern IntPtr WineGetVersion();
        public static string WineVersion()
        {
            try
            {
                IntPtr nt = GetModuleHandleA("ntdll.dll");
                if (nt == IntPtr.Zero || GetProcAddress(nt, "wine_get_version") == IntPtr.Zero) return null;
                string v = Marshal.PtrToStringAnsi(WineGetVersion());
                string deck = Environment.GetEnvironmentVariable("SteamDeck") == "1" ? ", Steam Deck" : "";
                return "Wine " + v + deck + (Environment.GetEnvironmentVariable("STEAM_COMPAT_DATA_PATH") != null ? ", started by Steam (Proton)" : "");
            }
            catch { return null; }
        }
        public static string HaloCeRegistry()
        {
            try
            {
                using (RegistryKey b = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry32))
                using (RegistryKey k = b.OpenSubKey(@"SOFTWARE\Microsoft\Microsoft Games\Halo CE"))
                {
                    if (k == null) return "not present";
                    object p = k.GetValue("EXE Path");
                    return "present" + (p == null ? "" : " (EXE Path = " + p + ")");
                }
            }
            catch (Exception e) { return "could not be read (" + e.Message + ")"; }
        }
        // ---- where MCC is (it differs on every PC). A folder the player picked on the Install to MCC page wins while MCC is
        // really in it. Otherwise: Steam's own list of game libraries, Steam's uninstall entry, then the usual Steam folder
        // names on every drive. A library in which Steam lists MCC as installed (appmanifest_976730.acf) goes before one that
        // only has a leftover MCC folder.
        public const string MccName = "Halo The Master Chief Collection";
        public static string MccChosen = "";
        public static bool IsMcc(string p)
        {
            try { return !string.IsNullOrEmpty(p) && File.Exists(Path.Combine(p, "mcclauncher.exe")) && Directory.Exists(Path.Combine(p, "halo1")) && File.Exists(Path.Combine(p, @"MCC\Binaries\Win64\MCC-Win64-Shipping.exe")); }
            catch { return false; }
        }
        // the MCC folder for a folder someone picked: that folder, one above it, or MCC inside a Steam library / Steam folder
        public static string MccFrom(string picked)
        {
            try
            {
                if (string.IsNullOrEmpty(picked)) return null;
                foreach (string sub in new string[] { "", MccName, @"common\" + MccName, @"steamapps\common\" + MccName, @"SteamLibrary\steamapps\common\" + MccName, @"Steam\steamapps\common\" + MccName })
                { string p = sub.Length == 0 ? picked : Path.Combine(picked, sub); if (IsMcc(p)) return Path.GetFullPath(p).TrimEnd('\\'); }
                DirectoryInfo d = new DirectoryInfo(picked).Parent;
                for (int i = 0; i < 5 && d != null; i++, d = d.Parent) if (IsMcc(d.FullName)) return d.FullName;
            }
            catch { }
            return null;
        }
        static string RegText(RegistryHive hive, RegistryView view, string key, string name)
        {
            try
            {
                using (RegistryKey b = RegistryKey.OpenBaseKey(hive, view))
                using (RegistryKey k = b.OpenSubKey(key)) { object o = k == null ? null : k.GetValue(name); return o == null ? "" : o.ToString().Replace('/', '\\'); }
            }
            catch { return ""; }
        }
        public static List<string> SteamLibraries(IEnumerable<string> steamFolders)
        {
            List<string> libs = new List<string>();
            Action<string> add = delegate (string l) { l = (l ?? "").TrimEnd('\\'); if (l.Length == 0) return; if (l.EndsWith(":")) l += "\\"; foreach (string x in libs) if (x.Equals(l, StringComparison.OrdinalIgnoreCase)) return; libs.Add(l); };
            foreach (string steam in steamFolders)
            {
                if (string.IsNullOrEmpty(steam)) continue;
                add(steam);
                foreach (string f in new string[] { @"steamapps\libraryfolders.vdf", @"config\libraryfolders.vdf" })
                    try
                    {
                        string vdf = Path.Combine(steam, f); if (!File.Exists(vdf)) continue;
                        // "path" "D:\\SteamLibrary" (now), "1" "D:\\SteamLibrary" (older Steam)
                        foreach (Match m in Regex.Matches(File.ReadAllText(vdf), "\"(?:path|\\d+)\"\\s+\"([A-Za-z]:[^\"]*)\"")) add(m.Groups[1].Value.Replace(@"\\", @"\"));
                    }
                    catch { }
            }
            return libs;
        }
        public static string MccInLibraries(List<string> libs)
        {
            foreach (string lib in libs)
                try
                {
                    string acf = Path.Combine(lib, @"steamapps\appmanifest_976730.acf"); if (!File.Exists(acf)) continue;
                    Match m = Regex.Match(File.ReadAllText(acf), "\"installdir\"\\s+\"([^\"]+)\"");
                    string p = Path.Combine(lib, @"steamapps\common\" + (m.Success ? m.Groups[1].Value : MccName));
                    if (IsMcc(p)) return p;
                }
                catch { }
            foreach (string lib in libs) try { string p = Path.Combine(lib, @"steamapps\common\" + MccName); if (IsMcc(p)) return p; } catch { }
            return null;
        }
        public static string FindMcc()
        {
            if (IsMcc(MccChosen)) return MccChosen;
            try
            {
                List<string> steam = new List<string>();
                steam.Add(RegText(RegistryHive.CurrentUser, RegistryView.Default, @"Software\Valve\Steam", "SteamPath"));
                steam.Add(RegText(RegistryHive.LocalMachine, RegistryView.Registry32, @"SOFTWARE\Valve\Steam", "InstallPath"));
                steam.Add(RegText(RegistryHive.LocalMachine, RegistryView.Registry64, @"SOFTWARE\Valve\Steam", "InstallPath"));
                string found = MccInLibraries(SteamLibraries(steam)); if (found != null) return found;
                foreach (RegistryView v in new RegistryView[] { RegistryView.Registry64, RegistryView.Registry32 })
                { string p = RegText(RegistryHive.LocalMachine, v, @"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 976730", "InstallLocation"); if (IsMcc(p)) return p; }
                List<string> usual = new List<string>();
                foreach (DriveInfo d in DriveInfo.GetDrives())
                    try
                    {
                        if (d.DriveType != DriveType.Fixed || !d.IsReady) continue;
                        foreach (string n in new string[] { "SteamLibrary", "Steam", @"Program Files (x86)\Steam", @"Program Files\Steam", @"Games\SteamLibrary", @"Games\Steam", "SteamGames", "" }) usual.Add(d.RootDirectory.FullName + n);
                    }
                    catch { }
                return MccInLibraries(SteamLibraries(usual));
            }
            catch { }
            return null;
        }
        public static string Gpus()
        {
            try
            {
                List<string> names = new List<string>();
                using (System.Management.ManagementObjectSearcher s = new System.Management.ManagementObjectSearcher("select Name from Win32_VideoController"))
                    foreach (System.Management.ManagementBaseObject o in s.Get()) names.Add(Convert.ToString(o["Name"]));
                return names.Count == 0 ? "none reported" : string.Join("; ", names.ToArray());
            }
            catch (Exception e) { return "could not be read (" + e.Message + ")"; }
        }
        public static string DotNet()
        {
            try
            {
                using (RegistryKey b = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, RegistryView.Registry64))
                using (RegistryKey k = b.OpenSubKey(@"SOFTWARE\Microsoft\NET Framework Setup\NDP\v4\Full"))
                {
                    object r = k == null ? null : k.GetValue("Release");
                    object ver = k == null ? null : k.GetValue("Version");
                    return (ver == null ? "unknown" : ver.ToString()) + " (release " + (r == null ? "?" : r.ToString()) + ")";
                }
            }
            catch { return "unknown"; }
        }
    }

    // ---- SPV3 controller layout. Halo CE keeps up to four controllers in a profile (blam.sav): for each one a record
    // (name, USB vendor / product ID) and its own button bindings. Bindings only work for a controller that is recorded,
    // and a profile holding two controllers, or a controller that is no longer the one plugged in, can crash the game
    // (SPV3 team, 2026-12-03). So with the "SPV3 controller layout" setting on, every launch the launcher:
    //   - records the controller that is plugged in now in slot 1 (the first one Windows lists), exactly as Halo itself
    //     writes it (checked against a profile Halo wrote, 2026-12-04), and empties slots 2-4;
    //   - gives slot 1 the SPV3 layout (the old SPV3 loader's gamepad preset) and clears the bindings of slots 2-4;
    //   - with no controller plugged in, empties all four slots (as a new Halo profile has them).
    // Keyboard and mouse bindings are never touched.
    // ---- control presets (0.30). The CE profile (blam.sav) keeps, per input, the action it does (c20.reclaimers.net,
    // "Game and profile files": keyboard 0x134 (109 keys, 2 bytes each), mouse 0x20E (14), controller 1 buttons 0x22A + 2 x
    // button, axes 0x33A (left stick down / up / right / left, right stick the same, then left trigger 0x34A, right
    // trigger 0x34C), d-pad 0x53A up / 0x53E right / 0x542 down / 0x546 left). Actions: 0 jump, 1 switch grenade, 2 action,
    // 3 switch weapon, 4 melee, 5 flashlight, 6 throw grenade, 7 fire, 8 menu accept, 9 menu back, 0xA crouch, 0xB zoom,
    // 0xC scores, 0xD reload, 0xE exchange weapon, 0xF-0x11 say / team / vehicle, 0x12 screenshot, 0x13-0x16 move
    // forward / back / left / right, 0x17-0x1A look up / down / left / right, 0x1B rules, 0x1C player names.
    // The MCC controller presets are MCC's own (Data\BuiltInData\Halo1Controller.json: its base layout plus each preset's
    // changes), turned into CE actions with three rules: (1) CE reads the two triggers as one axis, so grenades can't be
    // thrown with the left trigger - where MCC throws grenades with the left trigger, the left bumper and left trigger swap;
    // (2) CE's Action button doesn't reload, so Reload goes on the first free d-pad direction (up, left, down, right);
    // (3) MCC-only actions (vehicle tricks, previous grenade, waypoints, d-pad movement) are left out.
    // The MCC mouse & keyboard layout is MCC's default keys for Halo: CE.
    static class ControlPresets
    {
        public const string Keep = "Keep my own";
        static readonly int[] Sticks = { 0x33C, 0x13, 0x33A, 0x14, 0x340, 0x15, 0x33E, 0x16, 0x344, 0x17, 0x342, 0x18, 0x348, 0x19, 0x346, 0x1A };
        static readonly Dictionary<string, int[]> PadSets = new Dictionary<string, int[]>
        {
            { "SPV3", new int[] { 0x22A, 0x0, 0x22C, 0x1, 0x22E, 0x2, 0x230, 0x3, 0x232, 0x6, 0x234, 0x4, 0x23A, 0xA, 0x23C, 0xB, 0x34A, 0x5, 0x34C, 0x7, 0x53A, 0xD } },
            { "MCC Universal Default", new int[] { 0x34A, 0x1, 0x34C, 0x7, 0x22A, 0x0, 0x22C, 0x4, 0x234, 0x2, 0x230, 0x3, 0x232, 0x6, 0x53E, 0x1, 0x53A, 0x5, 0x22E, 0x5, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x546, 0xD } },
            { "MCC Universal Reclaimer", new int[] { 0x34A, 0x5, 0x34C, 0x7, 0x22A, 0x0, 0x234, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x53E, 0x1, 0x53A, 0x5, 0x232, 0x6, 0x22C, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x546, 0xD } },
            { "MCC Universal Zoom and Shoot", new int[] { 0x234, 0x6, 0x34C, 0x7, 0x22A, 0x0, 0x23C, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x53E, 0x1, 0x53A, 0x5, 0x22C, 0xA, 0x34A, 0xB, 0x236, 0xC, 0x546, 0xD } },
            { "MCC Universal Bumper Jumper", new int[] { 0x34A, 0x0, 0x34C, 0x7, 0x232, 0x6, 0x234, 0x4, 0x22C, 0x2, 0x230, 0x3, 0x53E, 0x1, 0x53A, 0x5, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x546, 0xD } },
            { "MCC Universal Green Thumb", new int[] { 0x34C, 0x7, 0x22A, 0x0, 0x23C, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x53E, 0x1, 0x53A, 0x5, 0x22C, 0xA, 0x234, 0xB, 0x236, 0xC, 0x232, 0x6, 0x546, 0xD } },
            { "MCC Infinite", new int[] { 0x232, 0x6, 0x34C, 0x7, 0x22A, 0x0, 0x23C, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x53E, 0x1, 0x53A, 0x5, 0x22C, 0xA, 0x34A, 0xB, 0x236, 0xC, 0x546, 0xD } },
            { "MCC Default", new int[] { 0x34A, 0x5, 0x34C, 0x7, 0x22A, 0x0, 0x234, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x22C, 0x1, 0x232, 0x6, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x53A, 0xD } },
            { "MCC Jumpy", new int[] { 0x22A, 0x6, 0x34C, 0x7, 0x34A, 0x0, 0x22C, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x232, 0x1, 0x234, 0x5, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x53A, 0xD } },
            { "MCC Bumper Jumper", new int[] { 0x34A, 0x0, 0x34C, 0x7, 0x232, 0x6, 0x234, 0x4, 0x22C, 0x2, 0x230, 0x3, 0x22A, 0x1, 0x22E, 0x5, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x53A, 0xD } },
            { "MCC Boxer", new int[] { 0x22C, 0x6, 0x34C, 0x7, 0x22A, 0x0, 0x34A, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x234, 0x1, 0x232, 0x5, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x53A, 0xD } },
            { "MCC Green Thumb", new int[] { 0x34A, 0x5, 0x34C, 0x7, 0x22A, 0x0, 0x23C, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x22C, 0x1, 0x232, 0x6, 0x23A, 0xA, 0x234, 0xB, 0x236, 0xC, 0x53A, 0xD } },
            { "MCC The Duke", new int[] { 0x34A, 0x1, 0x34C, 0x7, 0x22A, 0x0, 0x22C, 0x4, 0x22E, 0x2, 0x230, 0x3, 0x232, 0x6, 0x234, 0x5, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x53A, 0xD } },
            { "MCC Hero", new int[] { 0x34A, 0x1, 0x34C, 0x7, 0x22A, 0x0, 0x22C, 0x4, 0x234, 0x2, 0x230, 0x3, 0x232, 0x6, 0x22E, 0x5, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x53A, 0xD } },
            { "MCC Recon", new int[] { 0x34A, 0x5, 0x34C, 0x7, 0x22A, 0x0, 0x22C, 0x4, 0x234, 0x2, 0x230, 0x3, 0x22E, 0x1, 0x232, 0x6, 0x23A, 0xA, 0x23C, 0xB, 0x236, 0xC, 0x53A, 0xD } },
        };
        public static string[] PadNames
        {
            get { List<string> n = new List<string>(); n.Add(Keep); n.AddRange(PadSets.Keys); return n.ToArray(); }
        }
        public static readonly string[] KbmNames = { Keep, "SPV3 (Halo PC)", "MCC" };
        public static int[] Pad(string name)
        {
            int[] p;
            if (!PadSets.TryGetValue(name ?? "", out p)) return null;
            List<int> all = new List<int>(Sticks); all.AddRange(p); return all.ToArray();
        }
        // keyboard / mouse: offset, action. Halo PC's own defaults, as a new Halo profile has them.
        static readonly int[] HaloPcKeys = { 0x134, 0x9, 0x136, 0xC, 0x138, 0x1B, 0x13A, 0x1C, 0x14E, 0x12, 0x170, 0x3, 0x172, 0x5, 0x174, 0x13,
            0x176, 0x2, 0x178, 0xD, 0x17A, 0xF, 0x17C, 0x10, 0x18E, 0x15, 0x190, 0x14, 0x192, 0x16, 0x194, 0x4, 0x196, 0x1, 0x198, 0x11,
            0x1A4, 0x8, 0x1A8, 0xB, 0x1AA, 0xE, 0x1BE, 0xA, 0x1C4, 0x0, 0x20E, 0x7, 0x210, 0xB, 0x212, 0x6 };
        // MCC's default keys for Halo: CE: Space jump, 2 switch grenade, E action, R reload, 1 switch weapon, Q melee,
        // 4 flashlight, F throw grenade, left mouse fire, Left Ctrl crouch, right mouse zoom, C exchange weapon, W A S D move,
        // Tab scores; Escape, Enter, Print Screen, F2 / F3 and the T / Y / H chat keys stay as in Halo PC.
        static readonly int[] MccKeys = { 0x134, 0x9, 0x138, 0x1B, 0x13A, 0x1C, 0x14E, 0x12, 0x170, 0xC, 0x156, 0x3, 0x158, 0x1, 0x15C, 0x5,
            0x172, 0x4, 0x174, 0x13, 0x176, 0x2, 0x178, 0xD, 0x17A, 0xF, 0x17C, 0x10, 0x18E, 0x15, 0x190, 0x14, 0x192, 0x16, 0x194, 0x6,
            0x198, 0x11, 0x1A4, 0x8, 0x1AC, 0xE, 0x1BE, 0xA, 0x1C4, 0x0, 0x20E, 0x7, 0x212, 0xB };
        public static bool ApplyKbm(byte[] sav, string name)
        {
            int[] k = name == "MCC" ? MccKeys : name == "SPV3 (Halo PC)" ? HaloPcKeys : null;
            if (k == null) return false;
            for (int o = 0x134; o < 0x20E; o += 2) Put(sav, o, 0x7FFF);        // every key: unbound
            for (int o = 0x20E; o < 0x21E; o += 2) Put(sav, o, 0x7FFF);        // mouse buttons (not the look axes or wheel)
            for (int i = 0; i + 1 < k.Length; i += 2) Put(sav, k[i], k[i + 1]);
            return true;
        }
        static readonly string[] ActionNames = { "Jump", "Switch grenade", "Action", "Switch weapon", "Melee", "Flashlight", "Throw grenade", "Fire",
            "Menu accept", "Menu back", "Crouch", "Zoom", "Scores", "Reload", "Exchange weapon" };
        public static string Describe(string name)
        {
            int[] p;
            if (!PadSets.TryGetValue(name ?? "", out p)) return "";
            Dictionary<int, string> where = new Dictionary<int, string> { { 0x22A, "A" }, { 0x22C, "B" }, { 0x22E, "X" }, { 0x230, "Y" },
                { 0x232, "Left bumper" }, { 0x234, "Right bumper" }, { 0x236, "Back / View" }, { 0x238, "Start / Menu" }, { 0x23A, "Left stick click" },
                { 0x23C, "Right stick click" }, { 0x34A, "Left trigger" }, { 0x34C, "Right trigger" }, { 0x53A, "D-pad up" }, { 0x53E, "D-pad right" },
                { 0x542, "D-pad down" }, { 0x546, "D-pad left" } };
            StringBuilder b = new StringBuilder();
            for (int a = 0; a < ActionNames.Length; a++)
            {
                List<string> on = new List<string>();
                for (int i = 0; i + 1 < p.Length; i += 2) if (p[i + 1] == a && where.ContainsKey(p[i])) on.Add(where[p[i]]);
                if (on.Count > 0) b.AppendLine(ActionNames[a] + ": " + string.Join(", ", on.ToArray()));
            }
            b.AppendLine("Move / look: left / right stick");
            return b.ToString();
        }
        static void Put(byte[] b, int o, int v) { b[o] = (byte)(v & 0xFF); b[o + 1] = (byte)((v >> 8) & 0xFF); }
    }

    class PadDevice { public string Name; public ushort Vid, Pid; }

    static class PadLayout
    {
        static readonly int[] PadOffsets = { 0x22A, 0x22C, 0x22E, 0x230, 0x232, 0x234, 0x236, 0x238, 0x23A, 0x23C, 0x23E, 0x26A, 0x26C, 0x26E, 0x270, 0x272, 0x274, 0x276, 0x278, 0x27A, 0x27C, 0x27E, 0x2AA, 0x2AC, 0x2AE, 0x2B0, 0x2B2, 0x2B4, 0x2B6, 0x2B8, 0x2BA, 0x2BC, 0x2BE, 0x2EA, 0x2EC, 0x2EE, 0x2F0, 0x2F2, 0x2F4, 0x2F6, 0x2F8, 0x2FA, 0x2FC, 0x2FE, 0x33A, 0x33C, 0x33E, 0x340, 0x342, 0x344, 0x346, 0x348, 0x34A, 0x34C, 0x34E, 0x350, 0x3BA, 0x3BC, 0x3BE, 0x3C0, 0x3C2, 0x3C4, 0x3C6, 0x3C8, 0x3CA, 0x3CC, 0x3CE, 0x3D0, 0x43A, 0x43C, 0x43E, 0x440, 0x442, 0x444, 0x446, 0x448, 0x44A, 0x44C, 0x44E, 0x450, 0x4BA, 0x4BC, 0x4BE, 0x4C0, 0x4C2, 0x4C4, 0x4C6, 0x4C8, 0x4CA, 0x4CC, 0x4CE, 0x4D0, 0x53A, 0x53E, 0x542, 0x546, 0x63A, 0x63E, 0x642, 0x646, 0x73A, 0x73E, 0x742, 0x746, 0x83A, 0x83E, 0x842, 0x846 };
        const int RecordStart = 0x1108, RecordSize = 0x220, NameBytes = 0x20C;

        public static void Apply(byte[] sav, PadDevice dev, int[] layout)
        {
            foreach (int o in PadOffsets) Put(sav, o, 0x7FFF);                               // every controller binding: unbound
            for (int i = 0; i < 4; i++) { Put(sav, 0x32A + 4 * i, 0xFFFF); Put(sav, 0x32C + 4 * i, 0xFFFF); }   // menu accept / back
            Array.Clear(sav, RecordStart, RecordSize * 4);                                   // all four controller records: empty
            if (dev != null)
            {
                for (int i = 0; i + 1 < layout.Length; i += 2) Put(sav, layout[i], layout[i + 1]);
                Put(sav, 0x32A, 0); Put(sav, 0x32C, 1);                                      // menu: A accepts, B goes back
                byte[] name = Encoding.Unicode.GetBytes(dev.Name);
                Array.Copy(name, 0, sav, RecordStart, Math.Min(name.Length, NameBytes - 2));
                Put(sav, RecordStart + 0x20C, dev.Vid);
                Put(sav, RecordStart + 0x20E, dev.Pid);
                byte[] tag = Encoding.ASCII.GetBytes("PIDVID");
                Array.Copy(tag, 0, sav, RecordStart + 0x216, tag.Length);
                sav[RecordStart + 0x21C] = 0;                                                // first of its kind
            }
            FixChecksum(sav);
        }
        public static void FixChecksum(byte[] sav)
        {
            uint c = ~Crc32(sav, sav.Length - 4);   // blam.sav ends with the bitwise NOT of the CRC-32 of everything before it
            Array.Copy(BitConverter.GetBytes(c), 0, sav, sav.Length - 4, 4);
        }
        public static string Describe(byte[] sav)
        {
            List<string> found = new List<string>();
            for (int i = 0; i < 4; i++)
            {
                int o = RecordStart + RecordSize * i;
                string n = Encoding.Unicode.GetString(sav, o, NameBytes).Split('\0')[0];
                if (n.Length > 0) found.Add("slot " + (i + 1) + ": " + n + string.Format(" (VID {0:X4} PID {1:X4})", BitConverter.ToUInt16(sav, o + 0x20C), BitConverter.ToUInt16(sav, o + 0x20E)));
            }
            return found.Count == 0 ? "no controllers recorded" : string.Join("; ", found.ToArray());
        }
        static void Put(byte[] b, int o, int v) { b[o] = (byte)(v & 0xFF); b[o + 1] = (byte)((v >> 8) & 0xFF); }
        static uint Crc32(byte[] d, int len)
        {
            uint crc = 0xFFFFFFFF;
            for (int i = 0; i < len; i++)
            {
                crc ^= d[i];
                for (int k = 0; k < 8; k++) crc = (crc & 1) != 0 ? (crc >> 1) ^ 0xEDB88320 : crc >> 1;
            }
            return ~crc;
        }
    }

    // ---- the controllers plugged in now, in the order Windows lists them (the same list Halo sees). The name is the one
    // Windows keeps for that vendor / product ID (what DirectInput and so Halo show), e.g. "Controller (Xbox One For Windows)".
    static class Pads
    {
        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        struct JOYCAPSW
        {
            public ushort wMid, wPid;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string szPname;
            public uint wXmin, wXmax, wYmin, wYmax, wZmin, wZmax, wNumButtons, wPeriodMin, wPeriodMax;
            public uint wRmin, wRmax, wUmin, wUmax, wVmin, wVmax, wCaps, wMaxAxes, wNumAxes, wMaxButtons;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string szRegKey;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string szOEMVxD;
        }
        [StructLayout(LayoutKind.Sequential)]
        struct JOYINFOEX { public uint dwSize, dwFlags, dwXpos, dwYpos, dwZpos, dwRpos, dwUpos, dwVpos, dwButtons, dwButtonNumber, dwPOV, dwReserved1, dwReserved2; }
        [DllImport("winmm.dll")] static extern uint joyGetNumDevs();
        [DllImport("winmm.dll", CharSet = CharSet.Unicode)] static extern uint joyGetDevCapsW(UIntPtr id, ref JOYCAPSW caps, uint size);
        [DllImport("winmm.dll")] static extern uint joyGetPosEx(uint id, ref JOYINFOEX info);

        public static List<PadDevice> Connected(List<string> notes)
        {
            if (Checks.WineVersion() != null) return ConnectedWine(notes);
            List<PadDevice> list = new List<PadDevice>();
            try
            {
                uint n = joyGetNumDevs();
                for (uint id = 0; id < n && id < 16; id++)
                {
                    JOYINFOEX info = new JOYINFOEX(); info.dwSize = (uint)Marshal.SizeOf(typeof(JOYINFOEX)); info.dwFlags = 0xFF;
                    if (joyGetPosEx(id, ref info) != 0) continue;                                // nothing plugged in on this id
                    JOYCAPSW caps = new JOYCAPSW();
                    if (joyGetDevCapsW(new UIntPtr(id), ref caps, (uint)Marshal.SizeOf(typeof(JOYCAPSW))) != 0) continue;
                    string name = OemName(caps.wMid, caps.wPid);
                    if (name == null) { notes.Add(string.Format("controller VID {0:X4} PID {1:X4} has no name in Windows - not recorded", caps.wMid, caps.wPid)); continue; }
                    PadDevice d = new PadDevice(); d.Name = name; d.Vid = caps.wMid; d.Pid = caps.wPid;
                    list.Add(d);
                }
            }
            catch (Exception e) { notes.Add("controllers could not be read: " + e.Message); }
            return list;
        }
        // ---- Linux / Steam Deck (Proton). Windows' controller-name list doesn't exist there, so the names come from
        // DirectInput itself - the same list and names Halo sees. Steam Input shows Halo a virtual Xbox-style pad
        // ("Steam Virtual Gamepad", VID 28DE PID 11FF, or an Xbox 360 pad, VID 045E PID 028E); the Deck's own built-in
        // controller (VID 28DE PID 1205) can show up next to it as a second device. Only one controller may be in the
        // profile, so the Steam Input pad is recorded and the raw Deck controller is left out.
        static List<PadDevice> ConnectedWine(List<string> notes)
        {
            List<PadDevice> all = DirectInputPads(notes);
            List<PadDevice> list = new List<PadDevice>();
            foreach (PadDevice d in all)
            {
                notes.Add(string.Format("DirectInput controller: {0} (VID {1:X4} PID {2:X4})", d.Name, d.Vid, d.Pid));
                bool rawDeck = d.Vid == 0x28DE && d.Pid != 0x11FF;               // Valve hardware seen directly, not through Steam Input
                if (!rawDeck) list.Add(d);
            }
            if (list.Count == 0 && all.Count > 0) { list.AddRange(all); notes.Add("no Steam Input pad found - recording the controller Halo sees first"); }
            list.Sort(delegate (PadDevice a, PadDevice b) { return Rank(a).CompareTo(Rank(b)); });
            return list;
        }
        static int Rank(PadDevice d)
        {
            if (d.Vid == 0x28DE && d.Pid == 0x11FF) return 0;                   // Steam Virtual Gamepad
            if (d.Vid == 0x045E) return 1;                                      // Xbox-style pad (Steam Input or a real one)
            return 2;
        }

        [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
        struct DIDEVICEINSTANCEW
        {
            public uint dwSize; public Guid guidInstance, guidProduct; public uint dwDevType;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string tszInstanceName;
            [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string tszProductName;
            public Guid guidFFDriver; public ushort wUsagePage, wUsage;
        }
        [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int DI8Create(IntPtr inst, uint ver, ref Guid iid, out IntPtr di, IntPtr outer);
        [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int EnumCb(IntPtr inst, IntPtr pv);
        [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate int EnumDevicesFn(IntPtr self, uint type, EnumCb cb, IntPtr pv, uint flags);
        [UnmanagedFunctionPointer(CallingConvention.StdCall)] delegate uint ReleaseFn(IntPtr self);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr LoadLibraryW(string path);
        [DllImport("kernel32.dll", CharSet = CharSet.Ansi)] static extern IntPtr GetProcAddress(IntPtr module, string name);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr GetModuleHandleW(string name);

        // The system's dinput8.dll by full path: SPV3's game folder has its own dinput8.dll (the add-on loader), which must
        // not be loaded into the launcher.
        static List<PadDevice> DirectInputPads(List<string> notes)
        {
            List<PadDevice> list = new List<PadDevice>();
            try
            {
                IntPtr lib = LoadLibraryW(Path.Combine(Environment.SystemDirectory, "dinput8.dll"));
                IntPtr fn = lib == IntPtr.Zero ? IntPtr.Zero : GetProcAddress(lib, "DirectInput8Create");
                if (fn == IntPtr.Zero) { notes.Add("DirectInput could not be loaded"); return list; }
                DI8Create create = (DI8Create)Marshal.GetDelegateForFunctionPointer(fn, typeof(DI8Create));
                Guid iid = new Guid("BF798031-483A-4DA2-AA99-5D64ED369700");     // IID_IDirectInput8W
                IntPtr di;
                int hr = create(GetModuleHandleW(null), 0x0800, ref iid, out di, IntPtr.Zero);
                if (hr < 0 || di == IntPtr.Zero) { notes.Add(string.Format("DirectInput did not start (0x{0:X8})", hr)); return list; }
                IntPtr vt = Marshal.ReadIntPtr(di);
                EnumDevicesFn en = (EnumDevicesFn)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(vt, 4 * IntPtr.Size), typeof(EnumDevicesFn));
                ReleaseFn rel = (ReleaseFn)Marshal.GetDelegateForFunctionPointer(Marshal.ReadIntPtr(vt, 2 * IntPtr.Size), typeof(ReleaseFn));
                EnumCb cb = delegate (IntPtr p, IntPtr pv)
                {
                    DIDEVICEINSTANCEW d = (DIDEVICEINSTANCEW)Marshal.PtrToStructure(p, typeof(DIDEVICEINSTANCEW));
                    byte[] g = d.guidProduct.ToByteArray();                     // Data1 = PID << 16 | VID
                    PadDevice pd = new PadDevice();
                    pd.Vid = BitConverter.ToUInt16(g, 0); pd.Pid = BitConverter.ToUInt16(g, 2);
                    pd.Name = (d.tszProductName ?? "").Trim();
                    if (pd.Name.Length == 0) pd.Name = (d.tszInstanceName ?? "").Trim();
                    if (pd.Name.Length > 0) list.Add(pd);
                    return 1;                                                   // DIENUM_CONTINUE
                };
                en(di, 4 /* DI8DEVCLASS_GAMECTRL */, cb, IntPtr.Zero, 1 /* DIEDFL_ATTACHEDONLY */);
                GC.KeepAlive(cb);
                rel(di);
            }
            catch (Exception e) { notes.Add("DirectInput controllers could not be read: " + e.Message); }
            return list;
        }

        static string OemName(ushort vid, ushort pid)
        {
            string key = string.Format(@"System\CurrentControlSet\Control\MediaProperties\PrivateProperties\Joystick\OEM\VID_{0:X4}&PID_{1:X4}", vid, pid);
            foreach (RegistryKey root in new RegistryKey[] { Registry.CurrentUser, Registry.LocalMachine })
            {
                try
                {
                    using (RegistryKey k = root.OpenSubKey(key))
                    {
                        object o = k == null ? null : k.GetValue("OEMName");
                        if (o != null && o.ToString().Trim().Length > 0) return o.ToString().Trim();
                    }
                }
                catch { }
            }
            return null;
        }
    }

    // ---- campaign resume, as the old SPV3 loader (HXE) did it: the active profile's savegame.bin holds the map of its last
    // checkpoint (text at 0x1E8) and the difficulty (byte at 0x1E2). The mission table is spv33.xml in the game folder
    // (map name -> value for the f3 variable the SPV3 menu reads; difficulty number -> game_difficulty_set word); if that
    // file is missing, the same table is built in. No save yet, an unknown map, or A05: A10 on Legendary, as before.
    static class Resume
    {
        public static string LastNote = "not checked yet";
        static readonly string[,] BuiltIn = {
            { "spv3a10", "2" }, { "spv3a30", "3" }, { "spv3a50", "4" }, { "spv3b30", "5" }, { "spv3b30_evolved", "6" }, { "spv3b40", "7" },
            { "spv3c10", "8" }, { "spv3c20", "9" }, { "spv3c40", "10" }, { "spv3d20", "11" }, { "spv3d25", "12" }, { "spv3d30", "13" },
            { "spv3d30_evolved", "14" }, { "spv3d40", "15" }, { "spv3_lumoria_a", "16" }, { "spv3_lumoria_b", "17" }, { "spv3_lumoria_cd", "18" },
            { "spv3c20_evolved", "20" },
            { "spv3_rockslide_spartan", "101" }, { "spv3_rockslide_flood", "102" }, { "spv3_rockslide_covenant", "103" },
            { "spv3_engine_spartan", "201" }, { "spv3_engine_flood", "202" }, { "spv3_engine_covenant", "203" },
            { "spv3_lobby_spartan", "301" }, { "spv3_lobby_flood", "302" }, { "spv3_lobby_covenant", "303" },
            { "spv3_covieship_spartan", "401" }, { "spv3_covieship_flood", "402" }, { "spv3_covieship_covenant", "403" },
            { "spv3_swamptower_spartan", "501" }, { "spv3_swamptower_flood", "502" }, { "spv3_swamptower_covenant", "503" } };

        public static string Lines(string app, string profileDir)
        {
            try
            {
                string variable = "f3";
                Dictionary<string, string> missions = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
                Dictionary<int, string> difficulties = new Dictionary<int, string>();
                string first = "spv3a10";
                string xmlPath = Path.Combine(app, "spv33.xml");
                if (File.Exists(xmlPath))
                {
                    string xml = Regex.Replace(File.ReadAllText(xmlPath), "<!--.*?-->", "", RegexOptions.Singleline);
                    Match rv = Regex.Match(xml, @"<Resume>.*?<Initiation>\s*(\w+)\s*</Initiation>", RegexOptions.Singleline);
                    if (rv.Success) variable = rv.Groups[1].Value;
                    bool isFirst = true;
                    foreach (Match m in Regex.Matches(xml, @"<Mission>(.*?)</Mission>", RegexOptions.Singleline))
                    {
                        Match v = Regex.Match(m.Groups[1].Value, @"<Value>\s*([^<]+?)\s*</Value>");
                        Match n = Regex.Match(m.Groups[1].Value, @"<Initiation>\s*([^<]+?)\s*</Initiation>");
                        if (!v.Success) continue;
                        if (isFirst) { first = v.Groups[1].Value; isFirst = false; }
                        if (n.Success) missions[v.Groups[1].Value] = n.Groups[1].Value;
                    }
                    foreach (Match m in Regex.Matches(xml, @"<Difficulty>(.*?)</Difficulty>", RegexOptions.Singleline))
                    {
                        Match v = Regex.Match(m.Groups[1].Value, @"<Value>\s*(\d+)\s*</Value>");
                        Match n = Regex.Match(m.Groups[1].Value, @"<Initiation>\s*(\w+)\s*</Initiation>");
                        if (v.Success && n.Success) difficulties[int.Parse(v.Groups[1].Value)] = n.Groups[1].Value;
                    }
                }
                if (missions.Count == 0) for (int i = 0; i < BuiltIn.GetLength(0); i++) missions[BuiltIn[i, 0]] = BuiltIn[i, 1];
                if (difficulties.Count == 0) { difficulties[0] = "easy"; difficulties[1] = "normal"; difficulties[2] = "hard"; difficulties[3] = "impossible"; }

                string map = "", diff = "impossible";
                string save = ActiveSave(profileDir);
                if (save != null && File.Exists(save) && new FileInfo(save).Length > 0x208)
                {
                    using (FileStream fs = File.OpenRead(save))
                    {
                        byte[] b = new byte[0x208];
                        fs.Read(b, 0, b.Length);
                        map = Encoding.ASCII.GetString(b, 0x1E8, 32).Split('\0')[0].Trim();
                        string d; if (difficulties.TryGetValue(b[0x1E2], out d)) diff = d;
                    }
                }
                string value;
                if (map == "" || map.Equals("spv3a05", StringComparison.OrdinalIgnoreCase) || !missions.TryGetValue(map, out value))
                {
                    LastNote = (map == "" ? "no checkpoint yet" : "last map " + map + " is not a campaign mission");
                    map = first; diff = "impossible";
                    if (!missions.TryGetValue(first, out value)) value = "2";
                }
                else LastNote = "last checkpoint " + map + " on " + diff;
                // 0.29: nothing is written. The menu no longer reads f3 (its Continue is Halo's own, made to work for
                // every SPV3 map by the SPV3.4 Extras DLL), and the "first mission on Legendary" fallback set the
                // difficulty to Legendary after any map that isn't in spv33.xml. Only the note for the report is kept.
                LastNote += " (Continue is handled in game; nothing written to initc.txt)";
                return "";
            }
            catch (Exception e) { LastNote = "could not be read: " + e.Message; return ""; }
        }

        // savegame.bin of the profile lastprof.txt points at
        static string ActiveSave(string profileDir)
        {
            string lastprof = Path.Combine(profileDir, "lastprof.txt");
            if (!File.Exists(lastprof)) return null;
            byte[] b = File.ReadAllBytes(lastprof);
            int end = Array.IndexOf(b, (byte)0); if (end < 0) end = b.Length;
            string dir = Encoding.Default.GetString(b, 0, end).TrimEnd('\\');
            return dir.Length == 0 ? null : Path.Combine(dir, "savegame.bin");
        }
    }

    // ---------------------------------------------------------------- painted backgrounds
    // Home: the blue menu column on the left, the SPV3 art filling the rest, the news bar and status strip drawn on top.
    class ArtPanel : Panel
    {
        readonly Image art;
        public bool UpdateWaiting;
        public ArtPanel(Image art)
        {
            this.art = art;
            SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Color.FromArgb(0x0B, 0x16, 0x26);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            const int menuW = 250;
            Rectangle right = new Rectangle(menuW, 0, Width - menuW, Height);
            if (art != null)
            {
                // cover: fill the area, keep the picture's shape, crop what sticks out
                float s = Math.Max((float)right.Width / art.Width, (float)right.Height / art.Height);
                float w = art.Width * s, h = art.Height * s;
                g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;
                g.SetClip(right);
                g.DrawImage(art, right.X + (right.Width - w) / 2, right.Y + (right.Height - h) / 2, w, h);
                g.ResetClip();
            }
            using (var top = new System.Drawing.Drawing2D.LinearGradientBrush(new Rectangle(right.X, 0, right.Width, 240), Color.FromArgb(150, 8, 16, 30), Color.FromArgb(0, 8, 16, 30), 90f))
                g.FillRectangle(top, right.X, 0, right.Width, 239);
            using (var bottom = new System.Drawing.Drawing2D.LinearGradientBrush(new Rectangle(right.X, Height - 240, right.Width, 240), Color.FromArgb(0, 8, 16, 30), Color.FromArgb(190, 8, 16, 30), 90f))
                g.FillRectangle(bottom, right.X, Height - 239, right.Width, 239);
            using (var menu = new System.Drawing.Drawing2D.LinearGradientBrush(new Rectangle(0, 0, menuW, Height), Color.FromArgb(23, 45, 82), Color.FromArgb(15, 31, 57), 90f))
                g.FillRectangle(menu, 0, 0, menuW, Height);
            // news bar: white NEWS tag, translucent blue bar
            int ny = 76, nx = menuW + 30;
            using (var bar = new SolidBrush(Color.FromArgb(210, 42, 93, 143))) g.FillRectangle(bar, nx, ny, Width - nx - 30, 36);
            using (var tag = new SolidBrush(Color.FromArgb(0xF4, 0xF6, 0xF9))) g.FillRectangle(tag, nx, ny, 100, 36);
            // updates bar under it: same look, amber tag while an update is waiting
            using (var bar = new SolidBrush(Color.FromArgb(210, 42, 93, 143))) g.FillRectangle(bar, nx, ny + 44, Width - nx - 30, 36);
            using (var tag = new SolidBrush(UpdateWaiting ? Color.FromArgb(0xF2, 0xA3, 0x3A) : Color.FromArgb(0xF4, 0xF6, 0xF9))) g.FillRectangle(tag, nx, ny + 44, 100, 36);
            // status strip behind the game-files line
            using (var chip = new SolidBrush(Color.FromArgb(185, 10, 20, 36))) g.FillRectangle(chip, nx, Height - 66, Width - nx - 30, 40);
        }
    }
    // the light settings pages, with the old loader's soft glow
    class LightPanel : Panel
    {
        public LightPanel()
        {
            SetStyle(ControlStyles.OptimizedDoubleBuffer | ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.ResizeRedraw, true);
            BackColor = Color.FromArgb(0xEC, 0xEE, 0xF4);
        }
        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics;
            g.Clear(Color.FromArgb(0xE4, 0xE7, 0xEF));
            using (var path = new System.Drawing.Drawing2D.GraphicsPath())
            {
                path.AddEllipse(-Width / 4, -Height / 2, Width * 3 / 2, Height * 3 / 2);
                using (var glow = new System.Drawing.Drawing2D.PathGradientBrush(path))
                {
                    glow.CenterPoint = new PointF(Width / 2f, Height * 0.18f);
                    glow.CenterColor = Color.FromArgb(0xFB, 0xFB, 0xFD);
                    glow.SurroundColors = new Color[] { Color.FromArgb(0xE4, 0xE7, 0xEF) };
                    g.FillPath(glow, path);
                }
            }
        }
    }

    // ---------------------------------------------------------------- the window
    class MainForm : Form
    {
        // colours and sizes of the old SPV3 loader's look
        static readonly Color Ground = Color.FromArgb(0x0D, 0x1A, 0x2E), Card = Color.FromArgb(0x16, 0x26, 0x3D);
        static readonly Color MenuTop = Color.FromArgb(23, 45, 82), MenuBottom = Color.FromArgb(15, 31, 57), MenuBtn = Color.FromArgb(0x1A, 0x2F, 0x4C), MenuHover = Color.FromArgb(0x24, 0x40, 0x66);
        static readonly Color PlayBtn = Color.FromArgb(0x2A, 0x4A, 0x72), MenuMuted = Color.FromArgb(0x86, 0x96, 0xAB), LinkInk = Color.FromArgb(0xD9, 0xE0, 0xE8);
        static readonly Color NewsBar = Color.FromArgb(210, 42, 93, 143), NewsTag = Color.FromArgb(0x2B, 0x6C, 0xB0);
        static readonly Color PageColor = Color.FromArgb(0xEC, 0xEE, 0xF4), PageInk = Color.FromArgb(0x23, 0x2C, 0x38), PageHead = Color.FromArgb(0x1B, 0x25, 0x33), PageMuted = Color.FromArgb(0x59, 0x66, 0x7A);
        static readonly Color RuleColor = Color.FromArgb(0xC9, 0xD0, 0xDA), BtnFace = Color.FromArgb(0xE3, 0xE7, 0xEE), BtnEdge = Color.FromArgb(0xC9, 0xD0, 0xDA), BtnHover = Color.FromArgb(0xD5, 0xDB, 0xE5);
        static readonly Color BarColor = Color.FromArgb(0x0A, 0x14, 0x24), BarMuted = Color.FromArgb(0x7F, 0x8E, 0xA3), Selected = Color.FromArgb(0x1C, 0x6A, 0xA8), Warn = Color.FromArgb(0xA0, 0x58, 0x1A);
        const int MenuW = 250, NewsY = 76, BarH = 84, ColW = 304, ColGap = 48;
        static readonly Font RowFont = new Font("Segoe UI", 10f);
        static readonly Color Line = Color.FromArgb(0x33, 0x41, 0x4A), Ink = Color.FromArgb(0xE6, 0xEA, 0xEC), Muted = Color.FromArgb(0x9A, 0xA6, 0xAD);
        static readonly Color Accent = Color.FromArgb(0xF2, 0xA3, 0x3A), AccentInk = Color.FromArgb(0x1A, 0x12, 0x06), Good = Color.FromArgb(0x5B, 0xC4, 0x89), Bad = Color.FromArgb(0xE8, 0x7C, 0x6A);
        const string Version = "0.33 test build";

        readonly string app = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
        readonly Settings set;
        readonly Dictionary<string, Panel> pages = new Dictionary<string, Panel>();
        readonly Dictionary<string, Button> navButtons = new Dictionary<string, Button>();
        Label filesStatus, mccStatus, fovLabel, playNote;
        ComboBox resolutionBox, displayBox;
        CheckBox fovAuto;
        NumericUpDown fovBox, customW, customH;
        Label customLabel, barNote;
        bool fovUpdating;
        List<Display.Monitor> monitors = Display.Monitors();
        readonly ToolTip tips = new ToolTip();
        const string BarNoteText = "Settings are saved when you go back.   Version " + Version;

        // ---- hover help: what each option does (shown as a tip and along the bottom bar; also when picked with a controller)
        static readonly Dictionary<string, string> Help = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase) {
            { "update_manual", "Lists the updated files and where each one goes, and opens their download pages (GitHub or MediaFire) so you can save them into your SPV3 folder yourself." },
            { "update_auto", "Shows every file that will be downloaded and where it will be installed in your SPV3 folder, then downloads, checks and installs them for you. Files it replaces are kept in _update_backup." },
            { "Credits", "Pick which credits to read: the original SPV3 credits, the SPV3.3 credits or the SPV3.4 credits (each opens as a PDF)." },
            { "display", "Which screen SPV3 runs on. In Windowed and Borderless mode the game window is moved onto this screen." },
            { "resolution", "The size SPV3 draws the game at. Native uses the chosen screen's own resolution (the sharpest). Custom lets you type any size below. In Borderless mode a lower resolution is stretched to fill the screen (faster, but softer)." },
            { "custom_res", "Width and height for a Custom resolution. In Full Screen your screen must support the size; in Windowed mode it must be smaller than the screen." },
            { "frame_rate", "60 FPS is recommended (Halo can misbehave at higher frame rates). 90 FPS is for VR headsets. V-Sync locks the frame rate to your screen's refresh rate. 30 FPS is Halo's original frame rate." },
            { "display_mode", "Full Screen: SPV3 takes over the screen. Windowed: a normal window with a frame (needs a resolution smaller than the screen). Borderless: a frameless window that fills the screen, so switching to other apps is quick (a lower resolution is stretched to fit)." },
            { "fov_auto", "Works out the field of view from the shape of your resolution, so wide screens see more to the sides instead of looking zoomed in. The number below shows the result." },
            { "fov", "How wide your view is, in degrees. With Automatic ticked it shows the value worked out for your resolution; untick Automatic to set your own." },
            { "gpu_high", "On laptops with two graphics chips, tells Windows to run SPV3 on the faster one." },
            { "pad_preset", "The controller layout put into your profile every time the game starts: SPV3's, or one of MCC's Halo: CE layouts, so MCC players get the controls they know. Because of the age of Halo: CE and how it reads controller input, grenades can't be thrown with the left trigger: where MCC has them there, they are on the left bumper instead (the two swap). Reload is on the d-pad. \"Keep my own\" leaves your controller settings alone." },
            { "kbm_preset", "The keyboard and mouse keys put into your profile every time the game starts: the classic Halo PC keys (SPV3), or MCC's default keys for Halo: CE. \"Keep my own\" leaves your keys alone." },
            { "pad_layout", "Puts the SPV3 controller layout into your profile every time the game starts. Untick it to keep a controller layout you made yourself." },
            { "eax_audio", "EAX 3D sound (through DSOAL): richer sound with echoes and positional effects. It doesn't work well on all hardware and can cause crackling, missing sounds or crashes." },
            { "doom_mode", "Centers your weapon on the screen, the way DOOM does." },
            { "photo_mode", "Hides the HUD and your weapon, for taking screenshots." },
            { "motion_blur", "How much motion blur. Low and High are SPV3's high-quality blur; Built-in is Halo's simpler blur, which is lighter - use it if the game runs below 25 FPS." },
            { "dof", "Depth of field: blurs what is far from where you're looking. Turn it down for better performance." },
            { "mxao", "Ambient occlusion (MXAO): soft shading where surfaces meet. Turn it down for better performance." },
            { "adaptive_hdr", "High dynamic range that adapts to how bright the scene is. Bloom and SSR need it to look right." },
            { "hud_visor", "HUD extras: visor holograms, helmet edges, water droplets and ice on the visor." },
            { "film_grain", "A light film grain over the picture." },
            { "volumetric", "Light scattering through fog, like shafts of light." },
            { "lens_dirt", "Dirt and scratches on your visor that show up against bright light." },
            { "ssr", "Screen-space reflections on shiny surfaces. Needs Adaptive HDR. Demanding." },
            { "deband", "Smooths out color banding in soft gradients, such as skies." },
            { "antialiasing", "Smooths jagged edges." },
            { "presets", "Sets all the graphics options at once, from Very Low (fastest) to Ultra (best looking). Very Low turns off VISR and thermal vision." },
            { "gbuffer", "Needed for VISR and thermal vision: turning it off disables both." },
            { "normal_maps", "Adds more visual depth to models." },
            { "detail_normal_maps", "Adds finer surface detail to models." },
            { "specular_maps", "Adds extra lighting highlights to models." },
            { "specular_lighting", "Makes the lighting on models more accurate." },
            { "bloom", "Glow around bright spots. Needs Adaptive HDR." },
            { "interp_level", "Frame interpolation (Chimera): Halo's game runs at 30 ticks a second; interpolation fills in the frames in between so motion looks smooth at 60 FPS and above. Higher levels are smoother but more demanding. 8 is SPV3's default; Off shows Halo's original 30-tick motion." },
            { "anisotropic", "Keeps textures sharp when you see them at an angle, like floors stretching into the distance." },
            { "cinema_bars", "Shows black bars at the top and bottom of the screen during cutscenes." },
            { "ragdoll", "Dead characters go limp with real physics (ragdolls) instead of playing a death animation, and explosions throw bodies around. Untick to use Halo's original death animations. Uses some extra CPU." },
            { "body_weights", "Choose how heavy dead bodies are for each kind of character. Lighter bodies flop more and are thrown further by explosions." },
            { "attract", "Plays the SPV3 intro video when the game starts." },
            { "console", "Lets you open Halo's developer console with the ~ key." },
            { "devmode", "Starts Halo in developer mode, which allows developer commands in the console." },
            { "check_news", "When the launcher opens it reads one small public file (news.json) from SPV3's GitHub page to show news and tell you when updated files are out. Nothing about you or your PC is sent." },
            { "report", "Writes SPV3_test_report.txt with details about your PC and your SPV3 setup - send it with bug reports." },
            { "folder", "Opens the SPV3 game folder." },
            { "advanced", "Developer options and the test report." },
            { "back", "Goes back to the main menu and saves your settings." },
            { "Play SPV3", "Starts SPV3 with your settings." },
            { "Settings", "Graphics, display, controller and sound settings." },
            { "Install to MCC", "Set up SPV3 to play in Halo: The Master Chief Collection." },
            { "Community", "Links to the SPV3 community." },
            { "Exit", "Closes the launcher." },
        };
        // attach a help text to a control: a hover tip, and the bottom bar note while the mouse is over it
        void Hint(Control c, string key)
        {
            string t;
            if (c == null || !Help.TryGetValue(key, out t)) return;
            tips.SetToolTip(c, t);
            c.MouseEnter += delegate { if (barNote != null && barNote.Parent != null && barNote.FindForm() == c.FindForm()) barNote.Text = t; };
            c.MouseLeave += delegate { if (barNote != null) barNote.Text = BarNoteText; };
        }
        bool docsBefore, programDataBefore;
        DateTime started;

        string Exe { get { return Path.Combine(app, "haloce.exe"); } }
        string ProfileDir { get { return Path.Combine(app, "profile"); } }

        public MainForm()
        {
            set = new Settings(Path.Combine(app, "spv3_launcher.ini"));
            tips.AutoPopDelay = 20000; tips.InitialDelay = 450; tips.ReshowDelay = 150; tips.ShowAlways = true;
            Text = "SPV3.4";
            Icon = AppIcon();
            ClientSize = new Size(1120, 780);
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            FitSmallScreen();
            BackColor = Ground; ForeColor = Ink;
            Font = new Font("Segoe UI", 9.5f);
            BuildHome(); BuildSettings(); BuildMcc(); BuildCommunity();
            Show("Home");
            RefreshStatus();
            HideGameExe();
            Shown += delegate
            {
                try { string old = Path.Combine(app, "SPV3.4.exe.old"); if (File.Exists(old)) File.Delete(old); } catch { }   // left by an automatic update
                if (set.On("check_news")) CheckNews();
                if (!Checks.HaloCeInstalled()) AskForHaloCe();
            };
            FormClosing += delegate { if (pages.ContainsKey("Settings") && pages["Settings"].Visible) SaveSettings(); };
            StartPadNavigation();
        }

        // Small screens (Steam Deck: 1280 x 800): with its title bar the window is taller than the screen and the bottom
        // buttons (Save / Cancel) fall off it. There the window drops its title bar and sits centred in the screen;
        // "Exit" in the menu (or Steam's own Exit Game) closes it.
        Rectangle smallScreen;               // the whole screen when it is a small one, else empty
        void FitSmallScreen()
        {
            Rectangle wa = Screen.PrimaryScreen.WorkingArea;
            Size outer = SizeFromClientSize(ClientSize);
            if (outer.Height <= wa.Height && outer.Width <= wa.Width) return;
            FormBorderStyle = FormBorderStyle.None; smallScreen = wa;
            StartPosition = FormStartPosition.Manual;
            Location = new Point(wa.X + Math.Max(0, (wa.Width - ClientSize.Width) / 2), wa.Y + Math.Max(0, (wa.Height - ClientSize.Height) / 2));
        }

        const string HaloCeDownload = "https://www.mediafire.com/file/b2bdq7f1odc9d0w/halocesetup_en_1.00.exe/file";

        // Halo Custom Edition is not installed: say where to get it. Returns true once it is installed ("Check again").
        bool AskForHaloCe()
        {
            using (Form f = new Form())
            {
                f.Text = "SPV3.4 - Halo Custom Edition needed"; f.Icon = Icon;
                f.ClientSize = new Size(520, 270); f.FormBorderStyle = FormBorderStyle.FixedDialog;
                f.MaximizeBox = false; f.MinimizeBox = false; f.StartPosition = FormStartPosition.CenterParent;
                f.BackColor = PageColor; f.ForeColor = PageInk; f.Font = Font;
                Label t = new Label(); t.Text = "Halo Custom Edition is not installed"; t.Font = new Font("Segoe UI", 13f, FontStyle.Bold);
                t.SetBounds(24, 20, 472, 30); f.Controls.Add(t);
                Label m = new Label(); m.Text = "SPV3 runs on Halo Custom Edition. Download and install it, then come back here and choose Check again.";
                m.SetBounds(24, 58, 472, 44); f.Controls.Add(m);
                Button dl = new FlatButton(); dl.Text = "Download Halo Custom Edition"; dl.SetBounds(24, 108, 260, 36);
                dl.FlatStyle = FlatStyle.Flat; dl.BackColor = Selected; dl.ForeColor = Color.White; dl.FlatAppearance.BorderSize = 0;
                dl.Click += delegate { try { Process.Start(HaloCeDownload); } catch { } };
                f.Controls.Add(dl);
                Label k = new Label(); k.Text = "You do not need a physical Halo PC CD to run SPV3, just your Halo PC CD Key.";
                k.ForeColor = PageMuted; k.SetBounds(24, 156, 472, 40); f.Controls.Add(k);
                Button again = new FlatButton(); again.Text = "Check again"; again.SetBounds(290, 214, 110, 34);
                again.FlatStyle = FlatStyle.Flat; again.FlatAppearance.BorderColor = BtnEdge; again.BackColor = BtnFace;
                again.Click += delegate
                {
                    if (Checks.HaloCeInstalled()) f.DialogResult = DialogResult.OK;
                    else MessageBox.Show(f, "Halo Custom Edition still isn't installed on this PC.", "SPV3.4");
                };
                f.Controls.Add(again);
                Button close = new FlatButton(); close.Text = "Close"; close.SetBounds(406, 214, 90, 34);
                close.FlatStyle = FlatStyle.Flat; close.FlatAppearance.BorderColor = BtnEdge; close.BackColor = BtnFace; close.DialogResult = DialogResult.Cancel;
                f.Controls.Add(close); f.CancelButton = close;
                return f.ShowDialog(this) == DialogResult.OK;
            }
        }

        // End users should only see SPV3.4.exe: mark haloce.exe as a hidden file. Not done in a development folder (one with tags\).
        void HideGameExe()
        {
            try
            {
                if (!File.Exists(Exe) || Directory.Exists(Path.Combine(app, "tags"))) return;
                FileAttributes a = File.GetAttributes(Exe);
                if ((a & FileAttributes.Hidden) == 0) File.SetAttributes(Exe, a | FileAttributes.Hidden);
            }
            catch { }
        }

        // The SPV3 icon (from the old SPV3 loader) is built into the exe twice: as the file icon Explorer shows, and as a
        // resource with every size, used here for the window and the taskbar.
        static System.Drawing.Icon AppIcon()
        {
            try
            {
                using (Stream st = System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("spv3.ico"))
                    if (st != null) return new System.Drawing.Icon(st);
            }
            catch { }
            try { return System.Drawing.Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
            return null;
        }

        // "Enhanced audio (EAX)": the DSOAL sound files (dsound.dll + dsoal-aldrv.dll, alsoft.ini) give Halo EAX 3D sound, but
        // they don't work well on all hardware, so they are off by default. Off: dsound.dll is renamed dsound.dll.off so the
        // game uses Windows' own sound; on: it is renamed back. Not done in a development folder (one with tags\).
        void SetEnhancedAudio(bool on)
        {
            try
            {
                if (Directory.Exists(Path.Combine(app, "tags"))) return;
                string dll = Path.Combine(app, "dsound.dll"), off = dll + ".off";
                if (on && !File.Exists(dll) && File.Exists(off)) File.Move(off, dll);
                if (!on && File.Exists(dll)) { if (File.Exists(off)) File.Delete(off); File.Move(dll, off); }
            }
            catch { }
        }

        // ---- small builders (the look of the old SPV3 loader: blue home screen, light settings pages, dark bottom bar)
        Label L(Control parent, string text, int x, int y, float size, Color color, bool bold)
        {
            Label l = new Label();
            l.Text = text; l.AutoSize = true; l.Location = new Point(x, y); l.ForeColor = color; l.BackColor = Color.Transparent;
            l.Font = new Font(bold ? "Segoe UI Semibold" : "Segoe UI", size);
            parent.Controls.Add(l); return l;
        }
        Label Para(Control parent, string text, int x, int y, int w, int h, Color color)
        {
            Label l = L(parent, text, x, y, 9.5f, color, false);
            l.AutoSize = false; l.Size = new Size(w, h); return l;
        }
        // flat button: light grey on the light pages and the bottom bar, blue in the home menu
        // a button that never draws Windows' own focus frame or "default button" border: under Proton / Wine (Steam Deck)
        // those show as a blue outline next to our orange controller highlight
        class FlatButton : Button
        {
            protected override bool ShowFocusCues { get { return false; } }
            public override void NotifyDefault(bool value) { base.NotifyDefault(false); }
        }
        Button B(Control parent, string text, int x, int y, int w, int h, bool primary)
        {
            Button b = new FlatButton();
            b.Text = text; b.SetBounds(x, y, w, h); b.FlatStyle = FlatStyle.Flat; b.UseVisualStyleBackColor = false;
            b.FlatAppearance.BorderColor = primary ? MenuBtn : BtnEdge; b.FlatAppearance.BorderSize = primary ? 0 : 1;
            b.BackColor = primary ? MenuBtn : BtnFace; b.ForeColor = primary ? Ink : PageInk;
            b.FlatAppearance.MouseOverBackColor = primary ? MenuHover : BtnHover;
            b.Font = new Font("Segoe UI", primary ? 11f : 10f); b.Cursor = Cursors.Hand;
            parent.Controls.Add(b); return b;
        }
        Panel P(Control parent, int x, int y, int w, int h)
        {
            Panel p = new Panel(); p.SetBounds(x, y, w, h); p.BackColor = Color.Transparent; parent.Controls.Add(p); return p;
        }
        // a settings row: words on the left, tick box on the right (as in the old loader)
        CheckBox C(Control parent, string text, int x, int y, string key)
        {
            CheckBox c = new CheckBox();
            c.Text = text; c.AutoSize = false; c.SetBounds(x, y, ColW, 28); c.CheckAlign = ContentAlignment.MiddleRight; c.TextAlign = ContentAlignment.MiddleLeft;
            c.ForeColor = PageInk; c.BackColor = Color.Transparent; c.Font = RowFont; c.Cursor = Cursors.Hand;
            c.Checked = set.On(key);
            c.CheckedChanged += delegate { set.Set(key, c.Checked ? "1" : "0"); };
            parent.Controls.Add(c); Hint(c, key); return c;
        }
        ComboBox D(Control parent, int x, int y, int w, string[] items, string key)
        {
            ComboBox d = new ComboBox();
            d.DropDownStyle = ComboBoxStyle.DropDownList; d.SetBounds(x, y, w, 28); d.FlatStyle = FlatStyle.Flat;
            d.BackColor = Color.White; d.ForeColor = PageInk; d.Font = RowFont;
            d.Items.AddRange(items);
            int i = Array.IndexOf(items, set.Get(key));
            d.SelectedIndex = i >= 0 ? i : 0;
            set.Set(key, items[d.SelectedIndex]);   // a saved value that is no longer offered falls back to the first choice
            d.SelectedIndexChanged += delegate { set.Set(key, Convert.ToString(d.SelectedItem)); };
            parent.Controls.Add(d); return d;
        }
        // label on the left, drop-down on the right
        ComboBox DRow(Control parent, string text, int x, int y, int w, string[] items, string key)
        {
            Label l = L(parent, text, x, y + 4, 10f, PageInk, false); l.Font = RowFont;
            ComboBox d = D(parent, x + ColW - w - 4, y, w, items, key);
            Hint(l, key); Hint(d, key);
            return d;
        }
        Label Heading(Control parent, string text, int x, int y)
        {
            Label l = new Label(); l.Text = text; l.AutoSize = false; l.SetBounds(x, y, ColW, 34); l.TextAlign = ContentAlignment.MiddleCenter;
            l.Font = new Font("Segoe UI Semibold", 14f); l.ForeColor = PageHead; l.BackColor = Color.Transparent;
            parent.Controls.Add(l); return l;
        }
        void Rule(Control parent, int x, int y)
        {
            Panel r = new Panel(); r.SetBounds(x, y, ColW, 1); r.BackColor = RuleColor; parent.Controls.Add(r);
        }
        static Image Res(string name)
        {
            try
            {
                using (Stream st = System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
                    if (st != null) return Image.FromStream(new MemoryStream(ReadAll(st)));
            }
            catch { }
            return null;
        }
        static byte[] ReadAll(Stream s) { MemoryStream m = new MemoryStream(); s.CopyTo(m); return m.ToArray(); }

        // a light page that fills the window, with the dark bar along the bottom
        Panel Page(string name)
        {
            LightPanel p = new LightPanel(); p.SetBounds(0, 0, 1120, 780); p.Visible = false;
            Controls.Add(p); pages[name] = p; return p;
        }
        Panel BottomBar(Panel page)
        {
            Panel bar = new Panel(); bar.SetBounds(0, 780 - BarH, 1120, BarH); bar.BackColor = BarColor; page.Controls.Add(bar);
            return bar;
        }
        Button BarButton(Panel bar, string text, int x)
        {
            Button b = B(bar, text, x, (BarH - 40) / 2, 150, 40, false); b.Font = new Font("Segoe UI", 11f); return b;
        }
        // Leaving the Settings page (Back, B on a controller, or Escape) saves the settings: there is no Save / Cancel.
        void Show(string name)
        {
            if (name != "Settings" && pages.ContainsKey("Settings") && pages["Settings"].Visible) SaveSettings();
            foreach (KeyValuePair<string, Panel> kv in pages) kv.Value.Visible = kv.Key == name;
            NavReset();
        }
        static void Open(string url)
        {
            try { Process.Start(url); } catch (Exception e) { MessageBox.Show("Could not open " + url + "\n" + e.Message, "SPV3.4"); }
        }

        // Credits: one link that drops down a list of the credits PDFs in the SPV3 folder (a missing one is greyed out)
        const string CreditsMenuKey = "menu:credits";
        static readonly string[,] CreditsPdfs = { { "SPV3 Credits", "credits.pdf" }, { "SPV3.3 Credits", "SPV3.3 Credits.pdf" }, { "SPV3.4 Credits", "SPV3.4 Credits.pdf" } };
        ContextMenuStrip creditsMenu;
        void ShowCreditsMenu(Control anchor)
        {
            if (creditsMenu != null) creditsMenu.Dispose();
            creditsMenu = new ContextMenuStrip();
            creditsMenu.Font = new Font("Segoe UI", 11f);
            creditsMenu.ShowImageMargin = false;
            for (int i = 0; i < CreditsPdfs.GetLength(0); i++)
            {
                string f = Path.Combine(app, CreditsPdfs[i, 1]);
                bool there = File.Exists(f);
                ToolStripMenuItem it = new ToolStripMenuItem(CreditsPdfs[i, 0] + (there ? "" : "  (not added yet)"));
                it.Enabled = there;
                it.Padding = new Padding(6, 4, 6, 4);
                it.Click += delegate { Open(f); };
                creditsMenu.Items.Add(it);
            }
            creditsMenu.Show(anchor, new Point(0, anchor.Height + 2));
            foreach (ToolStripItem it in creditsMenu.Items) if (it.Enabled) { it.Select(); break; }
        }
        // a controller moves through the open credits list: up / down, A opens, B closes
        bool CreditsMenuInput(int one)
        {
            if (creditsMenu == null || creditsMenu.IsDisposed || !creditsMenu.Visible) return false;
            List<ToolStripItem> on = new List<ToolStripItem>();
            foreach (ToolStripItem it in creditsMenu.Items) if (it.Enabled) on.Add(it);
            int cur = -1; for (int i = 0; i < on.Count; i++) if (on[i].Selected) cur = i;
            if (one == PadB) creditsMenu.Close();
            else if (one == PadA) { if (cur >= 0) { ToolStripItem it = on[cur]; creditsMenu.Close(); it.PerformClick(); } }
            else if (on.Count > 0 && (one == PadUp || one == PadDown))
                on[Math.Max(0, Math.Min(on.Count - 1, cur < 0 ? 0 : cur + (one == PadUp ? -1 : 1)))].Select();
            return true;
        }

        // ---- Home: the blue menu on the left, the SPV3 art on the right with links along the top and the news bar
        void BuildNav() { }
        void BuildHome()
        {
            ArtPanel p = new ArtPanel(Res("home.jpg"));
            p.SetBounds(0, 0, 1120, 780); p.Visible = false; Controls.Add(p); pages["Home"] = p;

            L(p, "Version " + Version, 0, 30, 9f, MenuMuted, false).Left = (MenuW - TextRenderer.MeasureText("Version " + Version, new Font("Segoe UI", 9f)).Width) / 2;
            Image logo = Res("logo.png");
            int y = 780 - 40 - 5 * 46 - 30;
            if (logo != null)
            {
                PictureBox pb = new PictureBox(); pb.Image = logo; pb.SizeMode = PictureBoxSizeMode.Zoom; pb.BackColor = Color.Transparent;
                int w = 190, h = logo.Height * 190 / Math.Max(1, logo.Width);
                pb.SetBounds((MenuW - w) / 2, y - h - 34, w, h); p.Controls.Add(pb);
            }
            else L(p, "SPV3", 70, y - 90, 30f, Ink, true);
            Label sub = L(p, "VERSION 3.4", 0, y - 26, 8.5f, MenuMuted, false);
            sub.Left = (MenuW - sub.PreferredWidth) / 2;

            string[] items = { "Play SPV3", "Settings", "Install to MCC", "Community", "Exit" };
            for (int i = 0; i < items.Length; i++)
            {
                string item = items[i];
                Button b = B(p, item, 24, y + i * 46, MenuW - 48, 44, true);
                Hint(b, item);
                if (i == 0) { b.BackColor = PlayBtn; b.Font = new Font("Segoe UI Semibold", 12f); }
                b.Click += delegate
                {
                    if (item == "Play SPV3") Play();
                    else if (item == "Exit") Close();
                    else Show(item);
                };
            }

            // links along the top right
            int x = 1120 - 30;
            List<string[]> links = new List<string[]>();
            links.Add(new string[] { "Reddit", "https://www.reddit.com/r/halospv3" });
            links.Add(new string[] { "Twitter", "https://x.com/halo_legacies" });
            links.Add(new string[] { "Discord", "https://discord.gg/B3DHXpm" });
            links.Add(new string[] { "Wiki", "https://halo-spv3.fandom.com/wiki/Halo_SPV3_Wiki" });
            links.Add(new string[] { "|", null });
            string[,] pdfs = { { "Readme", "readme.pdf" }, { "Changelog", "changelog.pdf" } };
            for (int i = 0; i < pdfs.GetLength(0); i++)
            {
                string f = Path.Combine(app, pdfs[i, 1]);
                links.Add(new string[] { pdfs[i, 0], File.Exists(f) ? f : "" });
            }
            links.Add(new string[] { "Credits \u25BE", CreditsMenuKey });
            Font lf = new Font("Segoe UI", 13f);
            for (int i = links.Count - 1; i >= 0; i--)
            {
                string[] lk = links[i];
                Label l = L(p, lk[0], 0, 34, 13f, lk[1] == null ? MenuMuted : lk[1].Length > 0 ? LinkInk : MenuMuted, false);
                x -= l.PreferredWidth; l.Left = x; x -= 6;
                if (!string.IsNullOrEmpty(lk[1]))
                {
                    string url = lk[1];
                    l.Cursor = Cursors.Hand;
                    l.MouseEnter += delegate { l.ForeColor = Color.White; };
                    l.MouseLeave += delegate { l.ForeColor = LinkInk; };
                    if (url == CreditsMenuKey) { Hint(l, "Credits"); l.Click += delegate { ShowCreditsMenu(l); }; }
                    else l.Click += delegate { Open(url); };
                }
            }

            // news bar (the bar itself is drawn by ArtPanel)
            Label tag = L(p, "NEWS", MenuW + 30 + 12, NewsY + 6, 13f, NewsTag, false);
            newsLabel = L(p, "", MenuW + 30 + 112, NewsY + 9, 10.5f, Color.White, false);
            newsLabel.AutoSize = false; newsLabel.SetBounds(MenuW + 30 + 112, NewsY + 4, 1120 - 30 - (MenuW + 30 + 112) - 8, 28); newsLabel.TextAlign = ContentAlignment.MiddleLeft;
            newsLabel.Text = set.On("check_news") ? "Checking for news..." : "News is turned off (Settings > Advanced).";
            // updates bar: what the check found, and (when files are waiting) the two ways to install them
            artPanel = p as ArtPanel;
            updatesTag = L(p, "UPDATES", MenuW + 30 + 12, NewsY + 44 + 6, 13f, NewsTag, false);
            updatesLabel = L(p, "", MenuW + 30 + 112, NewsY + 44 + 9, 10.5f, Color.White, false);
            updatesLabel.AutoSize = false; updatesLabel.TextAlign = ContentAlignment.MiddleLeft;
            int autoX = 1120 - 30 - 4 - 176, manualX = autoX - 6 - 206;
            updatesLabel.SetBounds(MenuW + 30 + 112, NewsY + 44 + 4, manualX - 8 - (MenuW + 30 + 112), 28);
            updatesLabel.Text = set.On("check_news") ? "Checking for updates..." : "Update checks are turned off (Settings > Advanced).";
            manualBtn = B(p, "Review / install manually", manualX, NewsY + 44 + 4, 206, 28, false); manualBtn.Font = new Font("Segoe UI", 9.5f);
            autoBtn = B(p, "Install automatically", autoX, NewsY + 44 + 4, 176, 28, false); autoBtn.Font = new Font("Segoe UI Semibold", 9.5f);
            autoBtn.BackColor = Accent; autoBtn.ForeColor = AccentInk; autoBtn.FlatAppearance.BorderColor = Accent; autoBtn.FlatAppearance.MouseOverBackColor = Color.FromArgb(0xF7, 0xB9, 0x5E);
            Hint(manualBtn, "update_manual"); Hint(autoBtn, "update_auto");
            manualBtn.Click += delegate { ShowUpdate(); };
            autoBtn.Click += delegate { ShowAutoInstall(); };
            manualBtn.Visible = autoBtn.Visible = false;
            // the check starts once the window is open (CheckNews in Shown): its answer has to be handed back to the window

            // status chips, bottom right (also drawn by ArtPanel)
            filesStatus = L(p, "", 0, 780 - 56, 10f, Ink, false);
            mccStatus = L(p, "", 0, 780 - 56, 10f, Ink, false);
            playNote = L(p, "", MenuW + 30, 780 - 56, 10f, Ink, false);
            mccStatus.Visible = false;
            filesStatus.SizeChanged += delegate { filesStatus.Left = 1120 - 30 - filesStatus.Width - 14; };
        }

        void RefreshStatus()
        {
            List<string> missing = Checks.MissingFiles(app);
            if (missing.Count == 0) { filesStatus.Text = "Game files: ready"; filesStatus.ForeColor = Good; }
            else { filesStatus.Text = "Game files: " + missing.Count + " missing (see the test report)"; filesStatus.ForeColor = Bad; }
            filesStatus.Left = 1120 - 30 - filesStatus.PreferredWidth - 14;
            Checks.MccChosen = set.Get("mcc_folder") ?? "";
            string mcc = Checks.FindMcc();
            mccStatus.Text = mcc == null ? "MCC not found on this PC" : "MCC found, SPV3 not installed";
            MccRefresh();
            pages["Home"].Invalidate();
        }

        // ---- Settings: three columns, as in the old loader
        readonly Dictionary<string, CheckBox> optionChecks = new Dictionary<string, CheckBox>();
        readonly Dictionary<string, ComboBox> optionCombos = new Dictionary<string, ComboBox>();
        readonly List<Button> presetButtons = new List<Button>();
        Label presetNote;
        bool loadingPreset;

        void BuildSettings()
        {
            Panel p = Page("Settings");
            int top = 26, x1 = 56, x2 = 56 + ColW + ColGap, x3 = 56 + 2 * (ColW + ColGap), r = 31;

            // General
            Heading(p, "General Settings", x1, top);
            int y = top + 48;
            // screen: "Display 1 (main) - 2560 x 1440" ... stored as its number
            Label dl = L(p, "Display", x1, y + 4, 10f, PageInk, false); dl.Font = RowFont;
            displayBox = new ComboBox(); displayBox.DropDownStyle = ComboBoxStyle.DropDownList; displayBox.FlatStyle = FlatStyle.Flat;
            displayBox.SetBounds(x1 + ColW - 200 - 4, y, 200, 28); displayBox.BackColor = Color.White; displayBox.ForeColor = PageInk; displayBox.Font = RowFont;
            foreach (Display.Monitor m in monitors) displayBox.Items.Add(m.Label);
            displayBox.SelectedIndex = ChosenMonitor().Number - 1;
            set.Set("display", (displayBox.SelectedIndex + 1).ToString());
            displayBox.SelectedIndexChanged += delegate { set.Set("display", (displayBox.SelectedIndex + 1).ToString()); FillResolutions(); UpdateFov(); };
            p.Controls.Add(displayBox); Hint(dl, "display"); Hint(displayBox, "display"); y += r;
            resolutionBox = DRow(p, "Resolution", x1, y, 140, ResolutionItems(), "resolution"); y += r;
            resolutionBox.SelectedIndexChanged += delegate { UpdateCustom(); UpdateFov(); };
            customLabel = L(p, "Custom Size", x1, y + 4, 10f, PageInk, false); customLabel.Font = RowFont;
            customW = SizeBox(p, x1 + ColW - 4 - 140, y, "res_w", 640, 15360, 1920);
            Label xl = L(p, "x", x1 + ColW - 4 - 140 + 66, y + 4, 10f, PageMuted, false); xl.Font = RowFont;
            customH = SizeBox(p, x1 + ColW - 4 - 64, y, "res_h", 480, 8640, 1080);
            Hint(customLabel, "custom_res"); Hint(customW, "custom_res"); Hint(customH, "custom_res"); y += r;
            DRow(p, "Frame Rate", x1, y, 140, new string[] { "60 FPS", "90 FPS (VR)", "V-Sync", "30 FPS" }, "frame_rate"); y += r;
            ComboBox mode = DRow(p, "Display Mode", x1, y, 140, new string[] { "Full Screen", "Windowed", "Borderless" }, "display_mode"); y += r;
            mode.SelectedIndexChanged += delegate { UpdateCustom(); UpdateFov(); };
            UpdateCustom();
            fovAuto = C(p, "Automatic Field of View", x1, y, "fov_auto"); y += r;
            fovAuto.CheckedChanged += delegate { UpdateFov(); FovWarning(); };
            Label fl = L(p, "Field of View", x1, y + 4, 10f, PageInk, false); fl.Font = RowFont;
            fovBox = new NumericUpDown(); fovBox.SetBounds(x1 + ColW - 84, y, 80, 28); fovBox.Minimum = 40; fovBox.Maximum = 150; fovBox.DecimalPlaces = 2; fovBox.Increment = 1;
            fovBox.BackColor = Color.White; fovBox.ForeColor = PageInk; fovBox.Font = RowFont; fovBox.BorderStyle = BorderStyle.FixedSingle;
            fovBox.Value = ManualFov();
            fovBox.ValueChanged += delegate
            {
                if (fovUpdating) return;
                set.Set("fov", fovBox.Value.ToString("0.##", System.Globalization.CultureInfo.InvariantCulture)); UpdateFov(); FovWarning();
            };
            p.Controls.Add(fovBox); Hint(fl, "fov"); Hint(fovBox, "fov"); y += r;
            fovLabel = L(p, "", x1, y, 8.5f, PageMuted, false); y += 26;
            Rule(p, x1, y + 4); y += 14;
            C(p, "High-Performance GPU", x1, y, "gpu_high"); y += r;
            if (set.Get("pad_preset") == "") set.Set("pad_preset", set.On("pad_layout") ? "SPV3" : ControlPresets.Keep);
            DRow(p, "Controller Layout", x1, y, 180, ControlPresets.PadNames, "pad_preset"); y += r;
            DRow(p, "Mouse & Keyboard", x1, y, 180, ControlPresets.KbmNames, "kbm_preset"); y += 26;
            Label view = L(p, "Set on every launch.  View controller layout", x1, y, 8.5f, PageMuted, false);
            view.Cursor = Cursors.Hand; view.Click += delegate { ShowControllerLayout(); };
            y += 30;
            Rule(p, x1, y); y += 10;
            CheckBox eax = C(p, "Enhanced Audio (EAX)", x1, y, "eax_audio"); y += 26;
            L(p, "Doesn't work well on all hardware", x1, y, 8.5f, Warn, false); y += 26;
            eax.CheckedChanged += delegate
            {
                if (eax.Checked && Visible)
                    MessageBox.Show("Enhanced audio gives SPV3 EAX 3D sound, but it does not work well on all hardware: on some PCs it causes crackling, missing sounds or crashes.\n\nIf you have any sound problems, turn this off again.", "SPV3.4 - Enhanced audio", MessageBoxButtons.OK, MessageBoxIcon.Warning);
            };
            CheckBox doom = C(p, "DOOM Mode", x1, y, "doom_mode"); y += r;
            CheckBox photo = C(p, "Photo Mode", x1, y, "photo_mode"); y += r;
            doom.CheckedChanged += delegate { if (doom.Checked) photo.Checked = false; };
            photo.CheckedChanged += delegate { if (photo.Checked) doom.Checked = false; };

            // Post-processing + presets
            Heading(p, "Post-Processing", x2, top);
            y = top + 48;
            Opt(DRow(p, "Motion Blur", x2, y, 120, new string[] { "Off", "Built-in", "Low", "High" }, "motion_blur"), "motion_blur"); y += r;
            Opt(DRow(p, "Depth of Field", x2, y, 120, new string[] { "Off", "Low", "High" }, "dof"), "dof"); y += r;
            Opt(DRow(p, "Ambient Occlusion", x2, y, 120, new string[] { "Off", "Low", "High" }, "mxao"), "mxao"); y += r;
            string[,] toggles = { { "Adaptive HDR", "adaptive_hdr" }, { "Visor Overlay", "hud_visor" }, { "Film Grain", "film_grain" }, { "Volumetric Lighting", "volumetric" },
                                  { "Lens Dirt", "lens_dirt" }, { "SSR", "ssr" }, { "Debanding", "deband" }, { "Anti-Aliasing", "antialiasing" } };
            for (int i = 0; i < toggles.GetLength(0); i++) { Opt(C(p, toggles[i, 0], x2, y, toggles[i, 1]), toggles[i, 1]); y += r; }
            Heading(p, "Graphics Quality Presets", x2, y + 12);
            y += 54;
            int bw = (ColW - 4) / 3;
            for (int i = 0; i < Game.PresetNames.Length; i++)
            {
                string name = Game.PresetNames[i];
                Button b = B(p, name, x2 + (i % 3) * (bw + 2), y + (i / 3) * 34, bw, 32, false);
                b.Click += delegate { LoadPreset(name); };
                Hint(b, "presets");
                presetButtons.Add(b);
            }
            presetNote = L(p, "", x2, y + 72, 8.5f, PageMuted, false);

            // OpenSauce and Chimera
            Heading(p, "OpenSauce & Chimera", x3, top);
            y = top + 48;
            string[,] os = { { "VISR & Thermal Vision", "gbuffer" }, { "Normal Maps", "normal_maps" }, { "Detail Normal Maps", "detail_normal_maps" },
                             { "Specular Maps", "specular_maps" }, { "Specular Lighting", "specular_lighting" }, { "Bloom", "bloom" } };
            for (int i = 0; i < os.GetLength(0); i++) { Opt(C(p, os[i, 0], x3, y, os[i, 1]), os[i, 1]); y += r; }
            Rule(p, x3, y + 6); y += 18;
            Opt(DRow(p, "Frame Interpolation", x3, y, 90, Game.InterpLevels, "interp_level"), "interp_level"); y += r;
            Opt(C(p, "Anisotropic Filtering", x3, y, "anisotropic"), "anisotropic"); y += r;
            Rule(p, x3, y + 6); y += 18;
            C(p, "Cinematic Bars", x3, y, "cinema_bars"); y += r;
            Rule(p, x3, y + 6); y += 18;
            C(p, "Ragdolls & Physics", x3, y, "ragdoll"); y += 26;
            Label bwLink = L(p, "Body weights...", x3, y, 8.5f, PageMuted, false);
            bwLink.Cursor = Cursors.Hand; bwLink.Font = new Font("Segoe UI", 8.5f, FontStyle.Underline); bwLink.Click += delegate { ShowBodyWeights(); }; Hint(bwLink, "body_weights");
            y += 26;
            Para(p, "Saves and settings are kept in the \"profile\" folder beside this program, not in Documents.", x3, y + 16, ColW, 40, PageMuted).Font = new Font("Segoe UI", 8.5f);

            Panel bar = BottomBar(p);
            Button back = BarButton(bar, "Back", 56); back.Click += delegate { Show("Home"); }; Hint(back, "back");
            barNote = L(bar, BarNoteText, 56 + 152 + 24, 10, 9.5f, BarMuted, false);
            barNote.AutoSize = false; barNote.SetBounds(56 + 152 + 24, 6, 1120 - 2 * (56 + 152 + 24), BarH - 12); barNote.TextAlign = ContentAlignment.MiddleLeft;
            Button adv = BarButton(bar, "Advanced", 1120 - 56 - 150); adv.Click += delegate { ShowAdvanced(); }; Hint(adv, "advanced");

            UpdateFov();
            ShowPreset();
        }
        // developer options and the test report
        void ShowAdvanced()
        {
            using (Form f = new Form())
            {
                f.Text = "SPV3.4 - Advanced"; f.Icon = Icon; f.ClientSize = new Size(ColW + 80, 361);
                f.FormBorderStyle = FormBorderStyle.FixedDialog; f.MaximizeBox = false; f.MinimizeBox = false;
                f.StartPosition = FormStartPosition.CenterParent; f.BackColor = PageColor; f.Font = Font;
                Heading(f, "Advanced", 40, 16);
                int y = 62;
                C(f, "Play the Intro Video", 40, y, "attract"); y += 31;
                C(f, "Developer Console (~ key)", 40, y, "console"); y += 31;
                C(f, "Developer Mode", 40, y, "devmode"); y += 31;
                C(f, "Check for News and Updates", 40, y, "check_news"); y += 44;
                Button rep = B(f, "Write Test Report", 40, y, ColW, 34, false); y += 40; Hint(rep, "report");
                rep.Click += delegate { string file = WriteReport("Written on request (no game run)."); Open(file); };
                Button folder = B(f, "Open the SPV3 Folder", 40, y, ColW, 34, false); y += 50; Hint(folder, "folder");
                folder.Click += delegate { Open(app); };
                Button ok = B(f, "Close", 40 + ColW - 110, y, 110, 34, false); ok.DialogResult = DialogResult.OK; f.AcceptButton = ok; f.CancelButton = ok;
                f.ShowDialog(this);
            }
        }
        // ragdoll body weight per kind of character, with Reset to Default
        void ShowBodyWeights()
        {
            BodyWeight[] all = BodyWeight.All;
            int rowH = 40, top0 = 104, w0 = 600;
            using (Form f = new Form())
            {
                f.Text = "SPV3.4 - Body weights"; f.Icon = Icon; f.ClientSize = new Size(w0, top0 + all.Length * rowH + 70);
                f.FormBorderStyle = FormBorderStyle.FixedDialog; f.MaximizeBox = false; f.MinimizeBox = false;
                f.StartPosition = FormStartPosition.CenterParent; f.BackColor = PageColor; f.Font = Font;
                L(f, "Body weights", 24, 18, 15f, PageHead, true);
                Para(f, "How heavy dead bodies are when Ragdolls & Physics is on. 100% is the weight of the Halo Box3D physics addition; lower is lighter: bodies flop more and explosions throw them further.", 24, 52, w0 - 48, 44, PageMuted);
                TrackBar[] bars = new TrackBar[all.Length];
                for (int i = 0; i < all.Length; i++)
                {
                    BodyWeight w = all[i];
                    int y = top0 + i * rowH;
                    Label name = L(f, w.Name, 24, y + 6, 10f, PageInk, false); name.Font = RowFont;
                    Label val = L(f, "", w0 - 24 - 56, y + 6, 10f, PageInk, true); val.AutoSize = false; val.SetBounds(w0 - 24 - 56, y + 6, 56, 24); val.TextAlign = ContentAlignment.TopRight;
                    TrackBar tb = new TrackBar();
                    tb.Minimum = BodyWeight.Min; tb.Maximum = BodyWeight.Max; tb.TickFrequency = 20; tb.SmallChange = 1; tb.LargeChange = 10;
                    tb.AutoSize = false; tb.SetBounds(230, y, w0 - 230 - 24 - 64, 34); tb.BackColor = PageColor; tb.Cursor = Cursors.Hand;
                    tb.Value = BodyWeight.Get(set, w);
                    val.Text = tb.Value + "%";
                    tb.ValueChanged += delegate { set.Set(w.Key, tb.Value.ToString()); val.Text = tb.Value + "%"; };
                    f.Controls.Add(tb); bars[i] = tb;
                }
                int by = top0 + all.Length * rowH + 20;
                Button reset = B(f, "Reset to Default", 24, by, 170, 34, false);
                reset.Click += delegate { for (int i = 0; i < all.Length; i++) bars[i].Value = all[i].Default; };
                Button ok = B(f, "Close", w0 - 24 - 110, by, 110, 34, false); ok.DialogResult = DialogResult.OK; f.AcceptButton = ok; f.CancelButton = ok;
                f.ShowDialog(this);
            }
        }
        void ShowControllerLayout()
        {
            string name = set.Get("pad_preset");
            string txt = ControlPresets.Describe(name);
            if (txt == "") { MessageBox.Show(this, "\"" + ControlPresets.Keep + "\" is chosen: the launcher leaves your controller layout as you set it in Halo.", "SPV3.4 - Controller layout"); return; }
            MessageBox.Show(this, txt + "\nSet on every launch. Only one controller can be in the profile: the first one connected is used.", "SPV3.4 - " + name + " controller layout");
        }
        void Opt(CheckBox c, string key) { optionChecks[key] = c; c.CheckedChanged += delegate { ShowPreset(); }; }
        void Opt(ComboBox d, string key) { optionCombos[key] = d; d.SelectedIndexChanged += delegate { ShowPreset(); }; }
        void LoadPreset(string name)
        {
            Game.ApplyPreset(set, name);
            loadingPreset = true;
            foreach (KeyValuePair<string, CheckBox> kv in optionChecks) kv.Value.Checked = set.On(kv.Key);
            foreach (KeyValuePair<string, ComboBox> kv in optionCombos)
            {
                int i = kv.Value.Items.IndexOf(set.Get(kv.Key));
                if (i >= 0) kv.Value.SelectedIndex = i;
            }
            loadingPreset = false;
            ShowPreset();
        }
        void ShowPreset()
        {
            if (loadingPreset || presetNote == null) return;
            string now = Game.MatchingPreset(set);
            set.Set("preset", now);
            foreach (Button b in presetButtons)
            {
                bool on = b.Text == now;
                b.BackColor = on ? Selected : BtnFace; b.ForeColor = on ? Color.White : PageInk; b.FlatAppearance.BorderColor = on ? Selected : BtnEdge;
            }
            presetNote.Text = now == "Custom" ? "Custom: the options don't match a preset." : now == "Very Low" ? "Very Low turns off VISR and thermal vision." : "";
        }

        Display.Monitor ChosenMonitor()
        {
            int n; if (!int.TryParse(set.Get("display"), out n)) n = 1;
            if (n < 1 || n > monitors.Count) n = 1;
            return monitors[n - 1];
        }
        Size NativeSize() { return ChosenMonitor().Bounds.Size; }
        string[] ResolutionItems()
        {
            List<string> res = new List<string>(); res.Add("Native");
            foreach (Size s in Display.Modes(ChosenMonitor().Device)) res.Add(s.Width + " x " + s.Height);
            res.Add("Custom");
            return res.ToArray();
        }
        // the chosen screen changed: list its own resolutions, keeping the choice if that screen has it too
        void FillResolutions()
        {
            if (resolutionBox == null) return;
            string keep = set.Get("resolution");
            string[] items = ResolutionItems();
            resolutionBox.Items.Clear(); resolutionBox.Items.AddRange(items);
            int i = Array.IndexOf(items, keep);
            resolutionBox.SelectedIndex = i >= 0 ? i : 0;
        }
        NumericUpDown SizeBox(Control parent, int x, int y, string key, int min, int max, int def)
        {
            NumericUpDown n = new NumericUpDown(); n.SetBounds(x, y, 62, 28); n.Minimum = min; n.Maximum = max; n.DecimalPlaces = 0;
            n.BackColor = Color.White; n.ForeColor = PageInk; n.Font = RowFont; n.BorderStyle = BorderStyle.FixedSingle;
            int v; n.Value = int.TryParse(set.Get(key), out v) && v >= min && v <= max ? v : def;
            set.Set(key, n.Value.ToString("0"));
            n.ValueChanged += delegate { set.Set(key, n.Value.ToString("0")); UpdateFov(); };
            parent.Controls.Add(n); return n;
        }
        void UpdateCustom()
        {
            if (customW == null || resolutionBox == null) return;
            bool on = Convert.ToString(resolutionBox.SelectedItem) == "Custom";
            customW.Enabled = on; customH.Enabled = on; customLabel.ForeColor = on ? PageInk : PageMuted;
        }
        Size ChosenResolution()
        {
            string r = Convert.ToString(resolutionBox == null ? set.Get("resolution") : resolutionBox.SelectedItem);
            if (r == "Custom")
            {
                int w, h;
                if (int.TryParse(set.Get("res_w"), out w) && int.TryParse(set.Get("res_h"), out h) && w >= 640 && h >= 480) return new Size(w, h);
                return NativeSize();
            }
            Match m = Regex.Match(r ?? "", @"^(\d+) x (\d+)$");
            if (m.Success) return new Size(int.Parse(m.Groups[1].Value), int.Parse(m.Groups[2].Value));
            return NativeSize();
        }
        decimal ManualFov()
        {
            double f;
            if (!double.TryParse(set.Get("fov"), System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out f)) f = 70;
            return (decimal)Math.Max(40, Math.Min(150, f));
        }
        double ChosenFov()
        {
            Size s = ChosenResolution();
            if (set.On("fov_auto")) return Game.CalculateFov(s.Width, s.Height);
            return (double)ManualFov();
        }
        // the Field of View box always shows the field of view the game will get: with Automatic ticked, the value worked
        // out for the chosen resolution (updated as the resolution, screen or display mode change)
        void UpdateFov()
        {
            if (fovLabel == null) return;
            Size s = ChosenResolution();
            double calc = Game.CalculateFov(s.Width, s.Height);
            fovUpdating = true;
            fovBox.Enabled = !fovAuto.Checked;
            fovBox.Value = fovAuto.Checked ? (decimal)Math.Max(40, Math.Min(150, calc)) : ManualFov();
            fovUpdating = false;
            fovLabel.Text = fovAuto.Checked
                ? "Worked out for " + s.Width + " x " + s.Height + " on Display " + ChosenMonitor().Number
                : FovTooHigh() ? "Above the calculated " + calc.ToString("0.00") + "\u00B0 - not recommended (point here)"
                : "Automatic would be " + calc.ToString("0.00") + "\u00B0 for " + s.Width + " x " + s.Height;
            fovLabel.ForeColor = FovTooHigh() ? Warn : PageMuted;
            tips.SetToolTip(fovLabel, FovTooHigh() ? FovWarningText : "");
        }
        const string FovWarningText = "Due to the way Halo was designed, increasing your FOV beyond the calculated value to match the original Xbox can result in poorer aiming, control and an increase in enemy difficulty. It is recommended you play at the calculated FOV, as Bungie intended the game to be played at.";
        bool fovWarned;   // shown once each time the FOV goes above the calculated value
        bool FovTooHigh()
        {
            if (fovAuto == null || fovAuto.Checked) return false;
            Size s = ChosenResolution();
            return (double)ManualFov() > Game.CalculateFov(s.Width, s.Height) + 0.05;
        }
        void FovWarning()
        {
            if (!FovTooHigh()) { fovWarned = false; return; }
            if (fovWarned) return;
            fovWarned = true;
            BeginInvoke((MethodInvoker)delegate { MessageBox.Show(this, FovWarningText, "SPV3.4 - Field of View", MessageBoxButtons.OK, MessageBoxIcon.Warning); });
        }
        // ---- Controller / keyboard navigation (Steam Deck). D-pad or left stick (or the arrow keys) move a highlight to the
        // nearest button, tick box or list in that direction; A (or Enter) presses it - on a list or number it opens it, the
        // D-pad then changes the value and A closes it; B (or Escape) goes back (closes a window, leaves a page; leaving
        // Settings saves). The controller is read with XInput, which Proton passes on from Steam Input.
        [StructLayout(LayoutKind.Sequential)]
        struct XINPUT_STATE { public uint dwPacketNumber; public ushort wButtons; public byte bLeftTrigger, bRightTrigger; public short sThumbLX, sThumbLY, sThumbRX, sThumbRY; }
        [DllImport("xinput1_4.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetState14(uint user, out XINPUT_STATE state);
        [DllImport("xinput9_1_0.dll", EntryPoint = "XInputGetState")] static extern uint XInputGetState910(uint user, out XINPUT_STATE state);
        [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
        [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr wnd, out uint pid);
        int xinputDll;                       // 0 = try 1_4, 1 = 9_1_0, 2 = none
        Timer padTimer;
        int padHeld; DateTime padNext;       // the direction / button held, and when it repeats
        Control navCur;                      // the highlighted control
        bool navEditing; int navEditStart;   // a list / number is open for changing
        Color navOldBack, navOldFore, navOldBorder; int navOldBorderSize;

        const int PadUp = 1, PadDown = 2, PadLeft = 4, PadRight = 8, PadA = 0x1000, PadB = 0x2000, PadScrollUp = 0x10000, PadScrollDown = 0x20000;
        Form bigForm;                        // the open update window (its Tag = the button to highlight first)
        Form NavForm() { return Form.ActiveForm ?? bigForm; }

        void StartPadNavigation()
        {
            padTimer = new Timer(); padTimer.Interval = 33;
            padTimer.Tick += delegate { PollPad(); };
            padTimer.Start();
        }
        bool ReadPad(out XINPUT_STATE st)
        {
            st = new XINPUT_STATE();
            for (uint i = 0; i < 4; i++)
            {
                try
                {
                    uint r = xinputDll == 0 ? XInputGetState14(i, out st) : xinputDll == 1 ? XInputGetState910(i, out st) : 1;
                    if (r == 0) return true;
                }
                catch (Exception) { if (xinputDll < 2) { xinputDll++; i--; } }
            }
            return false;
        }
        void PollPad()
        {
            XINPUT_STATE st;
            if (!ReadPad(out st)) { padHeld = 0; return; }
            int b = st.wButtons & (PadUp | PadDown | PadLeft | PadRight | PadA | PadB);
            if (st.sThumbLY > 16000) b |= PadUp; else if (st.sThumbLY < -16000) b |= PadDown;
            if (st.sThumbLX > 16000) b |= PadRight; else if (st.sThumbLX < -16000) b |= PadLeft;
            if (b == 0 && bigForm != null) b = st.sThumbRY > 16000 ? PadScrollUp : st.sThumbRY < -16000 ? PadScrollDown : 0;   // right stick: scroll the list
            int one = (b & (PadScrollUp | PadScrollDown)) != 0 ? b : (b & PadA) != 0 ? PadA : (b & PadB) != 0 ? PadB : (b & PadUp) != 0 ? PadUp : (b & PadDown) != 0 ? PadDown : (b & PadLeft) != 0 ? PadLeft : (b & PadRight) != 0 ? PadRight : 0;
            if (one == 0) { padHeld = 0; return; }
            DateTime now = DateTime.Now;
            if (one == padHeld && now < padNext) return;
            bool repeat = one == padHeld;
            bool scrolling = one == PadScrollUp || one == PadScrollDown || (bigForm != null && (navCur is ListView || navCur is TextBox));
            padNext = now.AddMilliseconds(repeat ? (scrolling ? 60 : 140) : 420); padHeld = one;
            if (repeat && (one == PadA || one == PadB)) { padNext = DateTime.MaxValue; return; }   // A / B don't repeat
            uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid);
            if (pid != (uint)Process.GetCurrentProcess().Id) return;                              // another program has the screen
            if (Form.ActiveForm == null)
            {
                if (one == PadScrollUp || one == PadScrollDown) return;
                // a Windows message box: A = its highlighted button, B = close, left / right = the other button
                SendKeys.SendWait(one == PadA ? "{ENTER}" : one == PadB ? "{ESC}" : one == PadLeft ? "{LEFT}" : one == PadRight ? "{RIGHT}" : one == PadUp ? "{UP}" : "{DOWN}");
                return;
            }
            NavInput(one);
        }
        protected override bool ProcessCmdKey(ref Message msg, Keys keyData)
        {
            ComboBox cb = ActiveControl as ComboBox;
            if (cb != null && cb.DroppedDown && !navEditing) return base.ProcessCmdKey(ref msg, keyData);
            int one = keyData == Keys.Up ? PadUp : keyData == Keys.Down ? PadDown : keyData == Keys.Left ? PadLeft : keyData == Keys.Right ? PadRight
                    : keyData == Keys.Enter ? PadA : keyData == Keys.Escape ? PadB : 0;
            if (one == PadA && navCur == null) return base.ProcessCmdKey(ref msg, keyData);       // Enter on a clicked control: as usual
            if (one != 0 && NavInput(one)) return true;
            return base.ProcessCmdKey(ref msg, keyData);
        }
        Control NavRoot()
        {
            Form f = NavForm();
            if (f != null && f != this) return f;
            foreach (KeyValuePair<string, Panel> kv in pages) if (kv.Value.Visible) return kv.Value;
            return this;
        }
        void NavReset() { NavMark(null); navEditing = false; }
        bool NavUsable(Control c)
        {
            if (!c.Visible || !c.Enabled) return false;
            if (c is Button || c is CheckBox || c is ComboBox || c is NumericUpDown || c is ListView) return true;
            if (c is TextBox) return c.Tag as string == "scroll";                                // text to read: up / down scroll it
            return c is Label && c.Cursor == Cursors.Hand;                                        // links
        }
        void NavCollect(Control parent, List<Control> into)
        {
            foreach (Control c in parent.Controls)
            {
                if (!c.Visible) continue;
                if (NavUsable(c)) into.Add(c); else if (!(c is NumericUpDown)) NavCollect(c, into);
            }
        }
        Rectangle NavRect(Control c) { return c.Parent.RectangleToScreen(c.Bounds); }
        bool NavInput(int one)
        {
            if (CreditsMenuInput(one)) return true;
            Control root = NavRoot();
            if (one == PadScrollUp || one == PadScrollDown)
            {
                if (bigForm != null) foreach (Control c in bigForm.Controls) if (c is ListView) NavScroll(c, one == PadScrollUp);
                return true;
            }
            if (navCur != null && (navCur.IsDisposed || !navCur.Visible || !navCur.Enabled || !IsInside(navCur, root))) NavReset();
            if (navEditing && navCur != null) { NavEdit(one); return true; }
            if (one == PadB)
            {
                Form f = NavForm();
                if (f != null && f != this) { if (f.CancelButton != null) f.CancelButton.PerformClick(); else f.Close(); return true; }
                if (!pages["Home"].Visible) { Show("Home"); return true; }
                return false;
            }
            List<Control> all = new List<Control>(); NavCollect(root, all);
            if (all.Count == 0) return false;
            if (navCur == null)
            {
                // first press: highlight a sensible start (Play on the home page, else the top-left control)
                Control start = null;
                foreach (Control c in all) if (c.Text == "Play SPV3" || c == root.Tag) start = c;
                if (start == null) { start = all[0]; foreach (Control c in all) { Rectangle a = NavRect(c), z = NavRect(start); if (a.Y + a.X / 4 < z.Y + z.X / 4) start = c; } }
                NavMark(start);
                return true;
            }
            if (one == PadA) { NavActivate(navCur); return true; }
            if ((one == PadUp || one == PadDown) && NavScroll(navCur, one == PadUp)) return true;   // a list or text scrolls to its end first
            Rectangle cr = NavRect(navCur);
            Point c0 = new Point(cr.X + cr.Width / 2, cr.Y + cr.Height / 2);
            Control best = null; double bestScore = double.MaxValue;
            foreach (Control c in all)
            {
                if (c == navCur) continue;
                Rectangle r = NavRect(c);
                Point p = new Point(r.X + r.Width / 2, r.Y + r.Height / 2);
                int along = one == PadUp ? c0.Y - p.Y : one == PadDown ? p.Y - c0.Y : one == PadLeft ? c0.X - p.X : p.X - c0.X;
                int across = one == PadUp || one == PadDown ? Math.Abs(p.X - c0.X) : Math.Abs(p.Y - c0.Y);
                if (along < 6) continue;
                double score = along + across * 2.5;
                if (score < bestScore) { bestScore = score; best = c; }
            }
            if (one == PadDown && navCur is ListView && best is Button && root.Tag is Button && all.Contains((Control)root.Tag)) best = (Control)root.Tag;   // from the list: the main button
            if (best != null) NavMark(best);
            return true;
        }
        [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr wnd, int msg, IntPtr w, IntPtr l);
        // moves one row / two lines; false when it is already at that end (or isn't something that scrolls)
        bool NavScroll(Control c, bool up)
        {
            ListView v = c as ListView; TextBox t = c as TextBox;
            if (v != null)
            {
                int n = v.Items.Count, at = v.SelectedIndices.Count > 0 ? v.SelectedIndices[0] : -1, to = at < 0 ? 0 : at + (up ? -1 : 1);
                if (to < 0 || to >= n) return false;
                if (at >= 0) v.Items[at].Selected = false;
                v.Items[to].Selected = true; v.Items[to].Focused = true; v.EnsureVisible(to);
                return true;
            }
            if (t == null) return false;
            int first = (int)SendMessage(t.Handle, 0xCE, IntPtr.Zero, IntPtr.Zero);                  // EM_GETFIRSTVISIBLELINE
            SendMessage(t.Handle, 0xB6, IntPtr.Zero, (IntPtr)(up ? -2 : 2));                         // EM_LINESCROLL
            return (int)SendMessage(t.Handle, 0xCE, IntPtr.Zero, IntPtr.Zero) != first;
        }
        static bool IsInside(Control c, Control root) { for (Control p = c; p != null; p = p.Parent) if (p == root) return true; return false; }
        void NavActivate(Control c)
        {
            if (c is Button) ((Button)c).PerformClick();
            else if (c is CheckBox) ((CheckBox)c).Checked = !((CheckBox)c).Checked;
            else if (c is TextBox) { }
            else if (c is ListView) typeof(ListView).GetMethod("OnDoubleClick", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic).Invoke(c, new object[] { EventArgs.Empty });
            else if (c is ComboBox) { ComboBox d = (ComboBox)c; navEditing = true; navEditStart = d.SelectedIndex; d.Focus(); d.DroppedDown = true; }
            else if (c is NumericUpDown) { NumericUpDown n = (NumericUpDown)c; navEditing = true; navEditStart = (int)n.Value; n.Focus(); n.BackColor = Accent; }
            else typeof(Control).GetMethod("OnClick", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic).Invoke(c, new object[] { EventArgs.Empty });
        }
        void NavEdit(int one)
        {
            ComboBox d = navCur as ComboBox; NumericUpDown n = navCur as NumericUpDown;
            int step = one == PadUp || one == PadRight ? -1 : one == PadDown || one == PadLeft ? 1 : 0;
            if (d != null)
            {
                if (step != 0 && d.Items.Count > 0) d.SelectedIndex = Math.Max(0, Math.Min(d.Items.Count - 1, d.SelectedIndex + step));
                if (one == PadB && navEditStart >= 0 && navEditStart < d.Items.Count) d.SelectedIndex = navEditStart;
                if (one == PadA || one == PadB) { d.DroppedDown = false; navEditing = false; }
            }
            else if (n != null)
            {
                if (step != 0) n.Value = Math.Max(n.Minimum, Math.Min(n.Maximum, n.Value - step));
                if (one == PadB) n.Value = Math.Max(n.Minimum, Math.Min(n.Maximum, navEditStart));
                if (one == PadA || one == PadB) { navEditing = false; n.BackColor = Color.FromArgb(0xD6, 0xE6, 0xF5); }
            }
            else navEditing = false;
        }
        // the highlight: an orange frame on buttons (dark on orange ones), a light blue band behind tick boxes, lists and numbers, orange link text
        void NavMark(Control c)
        {
            Control old = navCur;
            if (old != null && !old.IsDisposed)
            {
                Button ob = old as Button;
                if (ob != null) { ob.FlatAppearance.BorderColor = navOldBorder; ob.FlatAppearance.BorderSize = navOldBorderSize; }
                else if (old is Label) old.ForeColor = navOldFore;
                else old.BackColor = navOldBack;
            }
            navCur = c;
            if (barNote != null) { string t = c == null ? null : tips.GetToolTip(c); barNote.Text = string.IsNullOrEmpty(t) ? BarNoteText : t; }
            if (c == null) return;
            Button b = c as Button;
            if (b != null)
            {
                navOldBorder = b.FlatAppearance.BorderColor; navOldBorderSize = b.FlatAppearance.BorderSize;
                bool orange = b.BackColor == Accent; b.FlatAppearance.BorderColor = orange ? PageInk : Accent; b.FlatAppearance.BorderSize = orange ? 5 : 4;   // orange buttons: a dark frame
            }
            else if (c is Label) { navOldFore = c.ForeColor; c.ForeColor = Accent; }
            else { navOldBack = c.BackColor; c.BackColor = Color.FromArgb(0xD6, 0xE6, 0xF5); }
            if (c.CanFocus && !(c is ComboBox)) c.Focus();
            else { Form fm = c.FindForm(); if (fm != null) fm.ActiveControl = null; }
        }

        void SaveSettings()
        {
            try { set.Save(); Game.WriteInitc(app, set, Resume.Lines(app, ProfileDir)); }
            catch (Exception e) { MessageBox.Show("Settings could not be saved: " + e.Message, "SPV3.4"); }
        }

        // ---- Install to MCC (0.28): puts SPV3 into Halo: The Master Chief Collection from the kit in this folder's mcc\
        Label mccInfo, mccState;
        TextBox mccLog;
        Button mccInstall, mccRemove, mccPlay, mccChange;
        Panel mccPage; bool mccBusy; int mccShopX; string mccShopShown = ""; readonly List<Button> mccShop = new List<Button>();
        readonly List<Label> mccRows = new List<Label>();
        void BuildMcc()
        {
            Panel p = Page("Install to MCC");
            int x1 = 56, x2 = 56 + ColW + ColGap, x3 = 56 + 2 * (ColW + ColGap);
            Heading(p, "Install to MCC", x1, 26);
            Para(p, "Adds SPV3 to MCC's Campaigns menu. Install downloads what it needs and puts it into your MCC folder. Keep this SPV3 folder: MCC plays the maps from it.", x1, 76, ColW, 92, PageInk).Font = RowFont;
            L(p, "MCC folder", x1, 176, 10f, PageInk, true);
            mccChange = B(p, "Change", x1 + ColW - 84, 170, 84, 26, false);
            mccChange.Click += delegate { MccPick(); };
            mccInfo = Para(p, "", x1, 200, ColW, 40, PageMuted);
            L(p, "Status", x1, 246, 10f, PageInk, true);
            mccState = Para(p, "", x1, 268, ColW, 60, PageInk);
            mccLog = new TextBox(); mccLog.Multiline = true; mccLog.ReadOnly = true; mccLog.ScrollBars = ScrollBars.Vertical;
            mccLog.SetBounds(x1, 336, ColW, 300); mccLog.Font = new Font("Segoe UI", 9f); mccLog.BackColor = Color.White; mccLog.ForeColor = PageInk;
            mccLog.BorderStyle = BorderStyle.FixedSingle; p.Controls.Add(mccLog);

            Heading(p, "What Gets Installed", x2, 26);
            string[] what = { "SPV3 engine for MCC", "Campaigns menu entry", "Gold menus", "Link to the SPV3 maps" };
            for (int i = 0; i < what.Length; i++)
            {
                L(p, what[i], x2, 80 + i * 38, 10f, PageInk, false).Font = RowFont;
                Label st = L(p, "", x2 + ColW - 96, 80 + i * 38, 10f, PageMuted, false); mccRows.Add(st);
                Rule(p, x2, 108 + i * 38);
            }
            Para(p, "Play SPV3 in MCC with anti-cheat disabled: when you start MCC from Steam, choose \"Play Halo: MCC with anti-cheat disabled\". Remove puts MCC back exactly as it was, so you can play online again.", x2, 250, ColW, 110, PageMuted);


            Heading(p, "Steam Workshop", x3, 26);
            Para(p, "Subscribe to each of these once in Steam. They are small and only add SPV3 to MCC's list; the real maps come from this folder.", x3, 76, ColW, 92, PageInk).Font = RowFont;
            mccPage = p; mccShopX = x3;

            Panel bar = BottomBar(p);
            mccInstall = BarButton(bar, "Install", 56);
            mccRemove = BarButton(bar, "Remove", 56 + 152);
            mccPlay = BarButton(bar, "Start MCC", 56 + 2 * 152);
            BarButton(bar, "Back", 56 + 3 * 152).Click += delegate { Show("Home"); };
            L(bar, "Version " + Version, 56 + 4 * 152 + 24, BarH / 2 - 9, 9.5f, BarMuted, false);
            mccInstall.Click += delegate { MccRun(true); };
            mccRemove.Click += delegate
            {
                if (MessageBox.Show(this, "Remove SPV3 from MCC? MCC goes back to how it was before SPV3 was installed.", "SPV3.4 - MCC", MessageBoxButtons.OKCancel, MessageBoxIcon.Question) == DialogResult.OK) MccRun(false);
            };
            mccPlay.Click += delegate
            {
                OpenSteam("steam://rungameid/976730", null);
                mccLog.AppendText("Starting MCC through Steam. Choose \"anti-cheat disabled\" when Steam asks." + Environment.NewLine);
            };
            MccRefresh();
        }
        // the Workshop buttons: from the kit, or SPV3's three items before the kit is here
        void MccShop()
        {
            List<string[]> items = new List<string[]>();
            MccKit.Kit kit = MccKit.Load(app); if (kit != null) items.AddRange(kit.Workshop);
            if (items.Count == 0) { items.Add(new string[] { "3861751885", "SPV3 Campaign" }); items.Add(new string[] { "3861769564", "SPV3 Firefight" }); items.Add(new string[] { "3861745128", "SPV3 Lumoria" }); }
            string now = ""; foreach (string[] w in items) now += w[0] + "=" + w[1] + ";";
            if (now == mccShopShown) return;
            mccShopShown = now;
            foreach (Button o in mccShop) { mccPage.Controls.Remove(o); o.Dispose(); } mccShop.Clear();
            int wy = 180;
            foreach (string[] w in items)
            {
                string id = w[0];
                Button wb = B(mccPage, w[1], mccShopX, wy, ColW, 36, false); mccShop.Add(wb);
                wb.Click += delegate { OpenSteam("steam://url/CommunityFilePage/" + id, "https://steamcommunity.com/sharedfiles/filedetails/?id=" + id); };
                wy += 46;
            }
        }
        // the player shows where MCC is; returns the folder, or null when cancelled
        string MccPick()
        {
            string start = Checks.FindMcc();
            while (true)
                using (FolderBrowserDialog f = new FolderBrowserDialog())
                {
                    f.Description = "Choose your \"" + Checks.MccName + "\" folder. In Steam: right-click MCC, Manage, Browse local files shows where it is.";
                    f.ShowNewFolderButton = false; if (start != null) f.SelectedPath = start;
                    if (f.ShowDialog(this) != DialogResult.OK) return null;
                    string mcc = Checks.MccFrom(f.SelectedPath);
                    if (mcc != null) { set.Set("mcc_folder", mcc); set.Save(); MccRefresh(); return mcc; }
                    start = f.SelectedPath;
                    if (MessageBox.Show(this, "The Steam version of MCC is not in that folder:\n" + f.SelectedPath + "\n\nIn Steam, right-click Halo: The Master Chief Collection, then Manage, then Browse local files. That is the folder to choose.", "SPV3.4 - MCC", MessageBoxButtons.RetryCancel, MessageBoxIcon.Warning) != DialogResult.Retry) return null;
                }
        }
        void OpenSteam(string steamUrl, string webUrl)
        {
            try { Process.Start(steamUrl); }
            catch { if (webUrl != null) try { Process.Start(webUrl); } catch { } }
        }
        void MccRefresh()
        {
            if (mccInfo == null || mccBusy) return;
            Checks.MccChosen = set.Get("mcc_folder") ?? "";
            string mcc = Checks.FindMcc();
            MccShop();
            bool inst, work;
            mccInfo.Text = mcc ?? "Not found automatically. Press Change to show where it is.";
            mccState.Text = MccKit.Describe(app, mcc, out inst, out work);
            Dictionary<string, string> man = MccKit.Manifest(mcc);
            Func<string, bool> has = delegate (string rel) { return man != null && man.ContainsKey(rel); };
            bool gold = false; if (man != null) foreach (string k in man.Keys) if (k.IndexOf(@"gold\texturepacks", StringComparison.OrdinalIgnoreCase) >= 0) gold = true;
            bool[] on = { has(@"halo1\halo1.dll"), has(@"MCC\Binaries\Win64\version.dll"), gold, has(@"halo1\spv3mcc\spv3mcc.ini") };
            for (int i = 0; i < mccRows.Count; i++) { mccRows[i].Text = on[i] ? "Installed" : "Not installed"; mccRows[i].ForeColor = on[i] ? Good : PageMuted; }
            mccInstall.Text = inst ? "Update" : "Install";
            mccInstall.Enabled = mccChange.Enabled = true;
            mccRemove.Enabled = inst;
            mccPlay.Enabled = mcc != null;
            if (mccStatus != null) mccStatus.Text = mcc == null ? "MCC not found on this PC" : inst ? (work ? "MCC: SPV3 needs reinstalling" : "MCC: SPV3 installed") : "MCC found, SPV3 not installed";
        }
        // on a background thread: get the kit if it is missing or a newer one is out, then install it
        string MccInstall(string mcc, Action<string> log)
        {
            if (MccKit.Running()) return "MCC is running. Close it, then press Install again.";
            MccKit.Kit local = MccKit.Load(app);
            if (!DevFolder || local == null)   // a development folder uses the kit it was built with
            {
                string err; string text = NewsText(out err);
                MccKit.Online on = MccOnline(text);
                if (MccKit.WantOnline(local, on))
                {
                    string bad = !TrustedHost(on.Url) ? "their link is not on GitHub or MediaFire" : MccKit.Fetch(app, on, OpenDownload, log, delegate (long got, long all)
                    { try { BeginInvoke((MethodInvoker)delegate { if (mccBusy) mccState.Text = "Downloading: " + SizeText(got) + (all > 0 ? " of " + SizeText(all) : ""); }); } catch { } });
                    if (bad != null && local == null) return "The SPV3 for MCC files could not be downloaded: " + bad + "\n\nNothing was changed in MCC. Check your internet connection (and that your antivirus did not block it), then press Install again.";
                    if (bad != null) log("A newer set of MCC files could not be downloaded (" + bad + "); installing the one already here.");
                }
                else if (local == null) return text == null ? "The SPV3 for MCC files could not be downloaded: GitHub could not be reached. Check your internet connection, then press Install again." : "The SPV3 for MCC files are not available for download yet. Nothing was changed in MCC.";
            }
            return MccKit.Install(app, mcc, log);
        }
        static MccKit.Online MccOnline(string news)
        {
            try
            {
                Dictionary<string, object> d = new System.Web.Script.Serialization.JavaScriptSerializer().DeserializeObject(news) as Dictionary<string, object>;
                object o; Dictionary<string, object> k = d != null && d.TryGetValue("mcc_kit", out o) ? o as Dictionary<string, object> : null;
                if (k == null || Str(k, "url").Length == 0) return null;
                MccKit.Online on = new MccKit.Online(); on.Version = Str(k, "version"); on.Url = Str(k, "url"); on.Sha = Str(k, "sha256").ToLowerInvariant(); long.TryParse(Str(k, "size"), out on.Size);
                return on;
            }
            catch { return null; }
        }
        void MccRun(bool install)
        {
            if (mccBusy) return;
            string mcc = Checks.FindMcc();
            if (mcc == null && install) mcc = MccPick();
            if (mcc == null) return;
            mccBusy = true;
            mccInstall.Enabled = mccRemove.Enabled = mccChange.Enabled = false;
            mccLog.Text = (install ? "Installing SPV3 into " : "Removing SPV3 from ") + mcc + Environment.NewLine;
            Action<string> log = delegate (string s) { try { BeginInvoke((MethodInvoker)delegate { mccLog.AppendText(s + Environment.NewLine); }); } catch { } };
            System.Threading.Thread t = new System.Threading.Thread(delegate ()
            {
                string err;
                try { err = install ? MccInstall(mcc, log) : MccKit.Remove(mcc, log); }
                catch (Exception e) { err = "Stopped: " + e.Message + (e is UnauthorizedAccessException || e is IOException ? " (is MCC open, or Steam updating it? Close MCC and try again. If it keeps happening, right-click SPV3.4.exe and choose Run as administrator)" : ""); }
                try
                {
                    BeginInvoke((MethodInvoker)delegate
                    {
                        mccBusy = false;
                        if (err != null) { mccLog.AppendText(err + Environment.NewLine); MessageBox.Show(this, err, "SPV3.4 - MCC", MessageBoxButtons.OK, MessageBoxIcon.Warning); }
                        MccRefresh();
                    });
                }
                catch { }
            });
            t.IsBackground = true; t.Start();
        }

        // ---- News and updates. One public file in SPV3's GitHub repository, read when the launcher opens (if "Check for
        // News and Updates" is on): a message for the news bar and the SHA-256 of each released program file. Files that
        // differ from the release are listed; the player downloads them from the update page and saves them into the SPV3
        // folder themselves - the launcher never downloads or replaces anything. Nothing is sent but the request itself.
        // GitHub's file API gives the newest copy straight away; raw.githubusercontent.com (the fallback, e.g. when the API's
        // 60-an-hour limit is reached) can serve an older copy for up to 5 minutes after news.json is changed.
        // news_channel=test in spv3_launcher.ini reads news_test.json instead: a private channel for trying updates
        // before they go to everyone (letters, digits and _ only; anything else means the normal news.json)
        string NewsChannel { get { string c = (set.Get("news_channel") ?? "").Trim().ToLowerInvariant(); return Regex.IsMatch(c, "^[a-z0-9_]{1,20}$") && c != "main" ? c : ""; } }
        string NewsFile { get { return NewsChannel.Length > 0 ? "news_" + NewsChannel + ".json" : "news.json"; } }
        string NewsApiUrl { get { return "https://api.github.com/repos/Masterz1337/SPV3.4/contents/" + NewsFile + "?ref=main"; } }
        string NewsUrl { get { return "https://raw.githubusercontent.com/Masterz1337/SPV3.4/main/" + NewsFile; } }
        Label newsLabel, updatesLabel, updatesTag;
        Button manualBtn, autoBtn;
        ArtPanel artPanel;
        string newsLink = "", updatePage = "https://github.com/Masterz1337/SPV3.4/releases/latest", updateNotes = "", latestLauncher = "";
        List<string[]> releaseFiles = new List<string[]>();          // { path, sha256, url (optional: where to download it, or zip:<n>), size }
        List<string[]> packages = new List<string[]>();              // zips: { name (file name), url, sha256, size }; their files are in releaseFiles with url zip:<n>
        List<string> outdated = new List<string>();
        // news.json as text (null and the reason when GitHub can't be reached). Call on a background thread.
        string NewsText(out string err)
        {
            string text = null; err = null;
            try
            {
                System.Net.ServicePointManager.SecurityProtocol = (System.Net.SecurityProtocolType)3072;   // TLS 1.2
                using (System.Net.WebClient wc = new System.Net.WebClient())
                {
                    wc.Encoding = Encoding.UTF8;
                    wc.Headers[System.Net.HttpRequestHeader.UserAgent] = "SPV3.4-launcher";
                    wc.Headers[System.Net.HttpRequestHeader.Accept] = "application/vnd.github.raw";
                    text = wc.DownloadString(NewsApiUrl);
                }
            }
            catch (Exception e) { err = "API: " + e.Message; }
            if (text == null)
            {
                try
                {
                    using (System.Net.WebClient wc = new System.Net.WebClient())
                    {
                        wc.Encoding = Encoding.UTF8;
                        wc.Headers[System.Net.HttpRequestHeader.UserAgent] = "SPV3.4-launcher";
                        wc.Headers[System.Net.HttpRequestHeader.CacheControl] = "no-cache";
                        text = wc.DownloadString(NewsUrl);
                    }
                }
                catch (Exception e) { err = err + "; raw: " + e.GetType().Name + ": " + e.Message + (e.InnerException != null ? " (" + e.InnerException.Message + ")" : ""); }
            }
            return text;
        }
        void CheckNews()
        {
            System.Net.ServicePointManager.SecurityProtocol = (System.Net.SecurityProtocolType)3072;   // TLS 1.2
            System.Threading.Thread t = new System.Threading.Thread(delegate ()
            {
                string err; string text = NewsText(out err);
                for (int i = 0; i < 100 && !IsHandleCreated; i++) System.Threading.Thread.Sleep(100);
                try
                {
                    BeginInvoke((MethodInvoker)delegate
                    {
                        try { NewsArrived(text, err); }
                        catch (Exception e) { newsLabel.Text = "No news right now."; newsNote = "error reading the news: " + e.Message; tips.SetToolTip(newsLabel, newsNote); }
                    });
                }
                catch { }
            });
            t.IsBackground = true; t.Start();
        }
        static string Str(Dictionary<string, object> d, string k) { object o; return d != null && d.TryGetValue(k, out o) && o != null ? Convert.ToString(o) : ""; }
        void NewsArrived(string text, string err)
        {
            if (text == null) { newsLabel.Text = "No news right now (couldn't reach GitHub)."; newsNote = "not reached: " + err; tips.SetToolTip(newsLabel, newsNote); updatesLabel.Text = "Couldn't check for updates (GitHub not reached)."; return; }
            Dictionary<string, object> d = null;
            try { d = new System.Web.Script.Serialization.JavaScriptSerializer().DeserializeObject(text) as Dictionary<string, object>; } catch { }
            if (d == null) { newsLabel.Text = "No news right now."; newsNote = "news.json could not be read"; tips.SetToolTip(newsLabel, newsNote); updatesLabel.Text = "Couldn't check for updates."; return; }
            string msg = Str(d, "message");
            newsLabel.Text = (NewsChannel.Length > 0 ? "[" + NewsChannel + " channel] " : "") + (msg.Length > 0 ? msg : "No news right now.");
            newsLink = Str(d, "message_link");
            if (newsLink.Length > 0) { newsLabel.Cursor = Cursors.Hand; newsLabel.Click += delegate { Open(newsLink); }; tips.SetToolTip(newsLabel, newsLink); }
            if (Str(d, "update_page").Length > 0) updatePage = Str(d, "update_page");
            updateNotes = Str(d, "update_notes");
            latestLauncher = Str(d, "latest_launcher");
            releaseFiles.Clear();
            object fo; object[] fl = d.TryGetValue("files", out fo) ? fo as object[] : null;
            if (fl != null)
                foreach (object o in fl)
                {
                    Dictionary<string, object> f = o as Dictionary<string, object>;
                    if (f != null && Str(f, "path").Length > 0) releaseFiles.Add(new string[] { Str(f, "path"), Str(f, "sha256").ToLowerInvariant(), Str(f, "url"), Str(f, "size") });
                }
            // "packages": zips holding several files (one MediaFire upload for many maps). Each lists the files inside it,
            // which are compared one by one like any other file.
            packages.Clear();
            object po; object[] pk = d.TryGetValue("packages", out po) ? po as object[] : null;
            if (pk != null)
                foreach (object o in pk)
                {
                    Dictionary<string, object> z = o as Dictionary<string, object>;
                    if (z == null || Str(z, "name").Length == 0) continue;
                    object zfo; object[] zf = z.TryGetValue("files", out zfo) ? zfo as object[] : null;
                    if (zf == null) continue;
                    int n = packages.Count;
                    packages.Add(new string[] { Str(z, "name"), Str(z, "url"), Str(z, "sha256").ToLowerInvariant(), Str(z, "size") });
                    foreach (object fo2 in zf)
                    {
                        Dictionary<string, object> f = fo2 as Dictionary<string, object>;
                        if (f != null && Str(f, "path").Length > 0 && ReleaseFile(Str(f, "path")) == null)
                            releaseFiles.Add(new string[] { Str(f, "path"), Str(f, "sha256").ToLowerInvariant(), "zip:" + n, Str(f, "size") });
                    }
                }
            // comparing big maps takes a while: done in the background, with a cache of fingerprints in profile\
            System.Threading.Thread t = new System.Threading.Thread(delegate ()
            {
                List<string> o = FindOutdated();
                try { BeginInvoke((MethodInvoker)delegate { ShowOutdated(o); }); } catch { }
            });
            t.IsBackground = true; t.Start();
        }
        // "0.27.1" > "0.27": compared part by part (up to four parts), so a third number counts
        static long VersionNumber(string v)
        {
            Match m = Regex.Match(v ?? "", @"\d+(\.\d+)*"); if (!m.Success) return 0;
            string[] p = m.Value.Split('.'); long r = 0;
            for (int k = 0; k < 4; k++) { long n = 0; if (k < p.Length) long.TryParse(p[k], out n); r = r * 10000 + Math.Min(n, 9999); }
            return r;
        }
        bool DevFolder { get { return Directory.Exists(Path.Combine(app, "tags")); } }   // a development folder has newer files than the release
        // which released files differ from the player's (runs on a background thread)
        List<string> FindOutdated()
        {
            List<string> o = new List<string>();
            if (!DevFolder)
            {
                Dictionary<string, string> cache = LoadHashCache();
                foreach (string[] f in releaseFiles)
                {
                    string local = Path.Combine(app, f[0].Replace('/', '\\'));
                    if (!File.Exists(local)) { o.Add(f[0]); continue; }
                    long size; FileInfo fi = new FileInfo(local);
                    if (f[3].Length > 0 && long.TryParse(f[3], out size) && size != fi.Length) { o.Add(f[0]); continue; }   // different size: no need to read it
                    if (f[1].Length != 64) continue;
                    string key = f[0].ToLowerInvariant() + "|" + fi.Length + "|" + fi.LastWriteTimeUtc.Ticks, h;
                    if (!cache.TryGetValue(key, out h)) { h = Sha256(local); if (h.Length > 0) cache[key] = h; }
                    if (h != f[1]) o.Add(f[0]);
                }
                SaveHashCache(cache);
            }
            bool newerLauncher = latestLauncher.Length > 0 && VersionNumber(latestLauncher) > VersionNumber(Version);
            if (newerLauncher && !o.Contains("SPV3.4.exe")) o.Insert(0, "SPV3.4.exe");
            return o;
        }
        void ShowOutdated(List<string> o)
        {
            outdated = o;
            bool waiting = outdated.Count > 0;
            manualBtn.Visible = autoBtn.Visible = waiting;
            long bytes = 0; foreach (string x in outdated) bytes += ReleaseSize(x);
            updatesLabel.Text = DevFolder ? "Development folder: updates are not checked here."
                : waiting ? "Update available: " + outdated.Count + (outdated.Count == 1 ? " file" : " files") + (bytes > 0 ? " (" + SizeText(bytes) + ")" : "")
                : "Your SPV3 files are up to date.";
            tips.SetToolTip(updatesLabel, waiting ? string.Join("\n", outdated.ToArray()) : "");
            if (artPanel != null && artPanel.UpdateWaiting != waiting) { artPanel.UpdateWaiting = waiting; artPanel.Invalidate(new Rectangle(MenuW + 30, NewsY + 44, 100, 36)); }
            updatesTag.ForeColor = waiting ? AccentInk : NewsTag;
            newsNote = DevFolder ? "development folder: files not compared" : outdated.Count + " of " + releaseFiles.Count + " release files differ";
        }
        string HashCachePath { get { return Path.Combine(ProfileDir, "file_hashes.txt"); } }
        Dictionary<string, string> LoadHashCache()
        {
            Dictionary<string, string> c = new Dictionary<string, string>();
            try
            {
                if (File.Exists(HashCachePath))
                    foreach (string line in File.ReadAllLines(HashCachePath)) { int i = line.LastIndexOf('='); if (i > 0) c[line.Substring(0, i)] = line.Substring(i + 1); }
            }
            catch { }
            return c;
        }
        void SaveHashCache(Dictionary<string, string> c)
        {
            try
            {
                Directory.CreateDirectory(ProfileDir);
                List<string> lines = new List<string>();
                foreach (KeyValuePair<string, string> kv in c) lines.Add(kv.Key + "=" + kv.Value);
                File.WriteAllLines(HashCachePath, lines.ToArray());
            }
            catch { }
        }
        string[] ReleaseFile(string path) { foreach (string[] f in releaseFiles) if (f[0] == path) return f; return null; }
        // where a file is downloaded: its own link (big maps are on MediaFire) or the GitHub release page
        string DownloadUrl(string path)
        {
            int z = PackageOf(path); if (z >= 0) return packages[z][1].Length > 0 ? packages[z][1] : updatePage;
            string[] f = ReleaseFile(path); return f != null && f[2].Length > 0 ? f[2] : updatePage;
        }
        // which zip a file comes in (-1: a file of its own)
        int PackageOf(string path)
        {
            string[] f = ReleaseFile(path); int n;
            return f != null && f[2].StartsWith("zip:") && int.TryParse(f[2].Substring(4), out n) && n >= 0 && n < packages.Count ? n : -1;
        }
        string newsNote = "not checked";
        static string Sha256(string path)
        {
            try
            {
                using (System.Security.Cryptography.SHA256 h = System.Security.Cryptography.SHA256.Create())
                using (FileStream fs = File.OpenRead(path))
                    return BitConverter.ToString(h.ComputeHash(fs)).Replace("-", "").ToLowerInvariant();
            }
            catch { return ""; }
        }
        // ---- the update windows (0.32): large text and buttons, everything reachable with a controller. On a small screen
        // (Steam Deck) they fill it. D-pad / left stick move, up and down scroll the notes and the list, the right stick
        // scrolls the list from anywhere, A presses, B goes back.
        Form BigDialog(string caption, string heading)
        {
            Form f = new Form();
            f.Text = caption; f.Icon = Icon; f.BackColor = PageColor; f.ForeColor = PageInk; f.Font = Font; f.MaximizeBox = false; f.MinimizeBox = false;
            if (smallScreen.Width > 0) { f.FormBorderStyle = FormBorderStyle.None; f.StartPosition = FormStartPosition.Manual; f.Bounds = smallScreen; }
            else { f.FormBorderStyle = FormBorderStyle.FixedDialog; f.StartPosition = FormStartPosition.CenterParent; f.ClientSize = new Size(1040, 720); }
            L(f, heading, 30, 18, 20f, PageHead, true);
            f.Shown += delegate
            {
                XINPUT_STATE st;
                if (Checks.WineVersion() != null || ReadPad(out st)) { NavReset(); NavMark(f.Tag as Control); }
            };
            f.FormClosed += delegate { NavReset(); bigForm = null; };
            bigForm = f;
            return f;
        }
        Button BigButton(Form f, string text, int x, int w, bool main)
        {
            Button b = B(f, text, x, f.ClientSize.Height - 74, w, 52, false); b.Font = new Font(main ? "Segoe UI Semibold" : "Segoe UI", main ? 14f : 12f);
            if (main) { b.BackColor = Accent; b.ForeColor = AccentInk; b.FlatAppearance.BorderColor = Accent; b.FlatAppearance.MouseOverBackColor = Color.FromArgb(0xF7, 0xB9, 0x5E); f.Tag = b; }
            return b;
        }
        TextBox BigText(Form f, string text, int y, int h)
        {
            TextBox t = new TextBox(); t.Multiline = true; t.ReadOnly = true; t.WordWrap = true; t.ScrollBars = ScrollBars.Vertical; t.Tag = "scroll"; t.TabStop = false;
            t.BackColor = Color.White; t.ForeColor = PageInk; t.BorderStyle = BorderStyle.FixedSingle; t.Font = new Font("Segoe UI", 12f);
            t.SetBounds(30, y, f.ClientSize.Width - 60, h); t.Text = text.Replace("\r", "").Replace("\n", "\r\n"); f.Controls.Add(t); return t;
        }
        ListView BigList(Form f, int y, int h, string[] heads, int[] percent)
        {
            ListView v = new ListView(); v.SetBounds(30, y, f.ClientSize.Width - 60, h); v.View = View.Details; v.FullRowSelect = true; v.MultiSelect = false; v.HideSelection = false;
            v.HeaderStyle = ColumnHeaderStyle.Nonclickable; v.Font = new Font("Segoe UI", 12f); v.BorderStyle = BorderStyle.FixedSingle; v.ShowItemToolTips = true;
            ImageList tall = new ImageList(); tall.ImageSize = new Size(1, 30); v.SmallImageList = tall;     // taller rows
            int room = f.ClientSize.Width - 60 - SystemInformation.VerticalScrollBarWidth - 4;
            for (int i = 0; i < heads.Length; i++) v.Columns.Add(heads[i], room * percent[i] / 100, heads[i] == "Size" ? HorizontalAlignment.Right : HorizontalAlignment.Left);
            f.Controls.Add(v); return v;
        }
        static string FolderText(string rel) { int i = rel.Replace('/', '\\').LastIndexOf('\\'); return i < 0 ? "SPV3 folder" : "SPV3 folder \\ " + rel.Replace('/', '\\').Substring(0, i); }
        static string FromText(string u) { return u.IndexOf("mediafire", StringComparison.OrdinalIgnoreCase) >= 0 ? "MediaFire" : u.IndexOf("github", StringComparison.OrdinalIgnoreCase) >= 0 ? "GitHub" : "download page"; }

        // install by hand
        void ShowUpdate()
        {
            bool auto = false;
            using (Form f = BigDialog("SPV3.4 - Install update by hand", "Install by hand"))
            {
                int W = f.ClientSize.Width, H = f.ClientSize.Height;
                Button toAuto = B(f, "Install it for me instead", W - 30 - 260, 18, 260, 44, false); toAuto.Font = new Font("Segoe UI Semibold", 12f);
                toAuto.BackColor = Accent; toAuto.ForeColor = AccentInk; toAuto.FlatAppearance.BorderColor = Accent;
                toAuto.Click += delegate { auto = true; f.Close(); };
                BigText(f, "1. Close SPV3. Download each file below: choose it in the list and press Download, or press Enter / A on it.\n" +
                           "2. A .zip: unpack it into your SPV3 folder. Any other file: save it in the folder shown, replacing the old one.\n" +
                           "3. If SPV3.4.exe is replaced, close this launcher first, then open it again.\n" + (updateNotes.Length > 0 ? "\nWhat's new: " + updateNotes : ""), 76, 132);
                ListView lv = BigList(f, 220, H - 220 - 92, new string[] { "File", "Size", "Goes in", "Download" }, new int[] { 34, 12, 26, 28 });
                List<string> rows = new List<string>();
                MethodInvoker fill = delegate
                {
                    lv.Items.Clear(); rows.Clear();
                    foreach (string o in outdated)
                    {
                        int z = PackageOf(o); long sz = ReleaseSize(o);
                        ListViewItem it = new ListViewItem(new string[] { Path.GetFileName(o.Replace('/', '\\')), sz > 0 ? SizeText(sz) : "", FolderText(o), FromText(DownloadUrl(o)) + (z >= 0 ? " (zip)" : "") });
                        it.ToolTipText = z >= 0 ? "In " + packages[z][0] : o; lv.Items.Add(it); rows.Add(o);
                    }
                    if (lv.Items.Count > 0) lv.Items[0].Selected = true;
                };
                fill();
                MethodInvoker one = delegate { if (lv.SelectedIndices.Count > 0) Open(DownloadUrl(rows[lv.SelectedIndices[0]])); };
                lv.DoubleClick += delegate { one(); };
                lv.KeyDown += delegate (object o, KeyEventArgs e) { if (e.KeyCode == Keys.Enter) { e.Handled = true; one(); } };
                Button dl = BigButton(f, "Download", 30, 170, true); dl.Click += delegate { one(); };
                Button all = BigButton(f, "Download All", 212, 170, false);
                all.Click += delegate
                {
                    List<string> urls = new List<string>();
                    foreach (string o in outdated) { string u = DownloadUrl(o); if (!urls.Contains(u)) urls.Add(u); }
                    if (urls.Count > 4 && MessageBox.Show(f, "This opens " + urls.Count + " pages in your browser, one for each download. Go on?", "SPV3.4", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
                    foreach (string u in urls) Open(u);
                };
                BigButton(f, "Open SPV3 Folder", 394, 190, false).Click += delegate { Open(app); };
                BigButton(f, "Check Again", 596, 160, false).Click += delegate
                {
                    Cursor = Cursors.WaitCursor; f.Cursor = Cursors.WaitCursor;
                    ShowOutdated(FindOutdated());
                    f.Cursor = Cursors.Default; Cursor = Cursors.Default;
                    fill();
                    if (outdated.Count == 0) { MessageBox.Show(f, "All your SPV3 files are up to date.", "SPV3.4"); f.Close(); }
                };
                Button close = BigButton(f, "Close", W - 30 - 150, 150, false); close.DialogResult = DialogResult.Cancel; f.CancelButton = close;
                f.ShowDialog(this);
            }
            if (auto) BeginInvoke((MethodInvoker)delegate { ShowAutoInstall(); });
        }

        // ---- Automatic install of the files news.json lists as updated
        // Every file is downloaded into _update_tmp\, its size and SHA-256 checked against news.json, and only when ALL of them
        // check out are they moved into place. Files they replace go to _update_backup\<date time>\ first. The launcher itself
        // can't be overwritten while it runs, but Windows lets it be renamed: SPV3.4.exe -> SPV3.4.exe.old (deleted next start).
        long ReleaseSize(string path) { string[] f = ReleaseFile(path); long n; return f != null && long.TryParse(f[3], out n) ? n : 0; }
        static string SizeText(long b)
        {
            if (b >= 1L << 30) return (b / (double)(1L << 30)).ToString("0.0") + " GB";
            if (b >= 1L << 20) return (b / (double)(1L << 20)).ToString("0.0") + " MB";
            if (b >= 1L << 10) return (b / 1024.0).ToString("0") + " KB";
            return b + " bytes";
        }
        // where a release file goes in the SPV3 folder; null if news.json names a place outside it
        string SafeDest(string rel)
        {
            if (string.IsNullOrEmpty(rel) || rel.Contains("..") || rel.Contains(":") || rel.StartsWith("/") || rel.StartsWith("\\")) return null;
            try
            {
                string root = Path.GetFullPath(app).TrimEnd('\\') + "\\";
                string full = Path.GetFullPath(Path.Combine(root, rel.Replace('/', '\\')));
                return full.StartsWith(root, StringComparison.OrdinalIgnoreCase) ? full : null;
            }
            catch { return null; }
        }
        const string GitHubLatest = "https://github.com/Masterz1337/SPV3.4/releases/latest/download/";
        // a file's own link, or (none given) the file of the same name attached to the latest GitHub release
        string AutoUrl(string rel)
        {
            int z = PackageOf(rel);
            if (z >= 0) return packages[z][1].Length > 0 ? packages[z][1] : GitHubLatest + Uri.EscapeDataString(packages[z][0]);
            string[] f = ReleaseFile(rel); return f != null && f[2].Length > 0 ? f[2] : GitHubLatest + Uri.EscapeDataString(Path.GetFileName(rel.Replace('/', '\\')));
        }
        long PackageSize(int z) { long n; return z >= 0 && long.TryParse(packages[z][3], out n) ? n : 0; }
        static bool TrustedHost(string url)
        {
            Uri u; if (!Uri.TryCreate(url, UriKind.Absolute, out u) || u.Scheme != "https") return false;
            string h = u.Host.ToLowerInvariant();
            return h == "github.com" || h.EndsWith(".githubusercontent.com") || h == "mediafire.com" || h.EndsWith(".mediafire.com");
        }
        static System.Net.WebClient Web()
        {
            System.Net.ServicePointManager.SecurityProtocol = (System.Net.SecurityProtocolType)3072;   // TLS 1.2
            System.Net.WebClient wc = new System.Net.WebClient();
            wc.Headers[System.Net.HttpRequestHeader.UserAgent] = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) SPV3.4-launcher";
            return wc;
        }
        // Opens a file's download. A MediaFire link can be the file's page (the real link is its download button) or a
        // direct link (MediaFire Pro "file_premium" links send the file straight away), so the answer decides which.
        System.Net.WebResponse OpenDownload(string url)
        {
            System.Net.ServicePointManager.SecurityProtocol = (System.Net.SecurityProtocolType)3072;   // TLS 1.2
            for (int hop = 0; hop < 2; hop++)
            {
                System.Net.HttpWebRequest rq = (System.Net.HttpWebRequest)System.Net.WebRequest.Create(url);
                rq.UserAgent = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) SPV3.4-launcher"; rq.AllowAutoRedirect = true; rq.Timeout = 60000; rq.ReadWriteTimeout = 120000;
                System.Net.WebResponse rs = rq.GetResponse();
                if (!(rs.ContentType ?? "").StartsWith("text/html", StringComparison.OrdinalIgnoreCase)) return rs;   // the file itself
                string page;
                using (rs) using (StreamReader rd = new StreamReader(rs.GetResponseStream(), Encoding.UTF8)) page = rd.ReadToEnd();
                string h = rq.RequestUri.Host.ToLowerInvariant();
                if (hop == 0 && (h == "mediafire.com" || h.EndsWith(".mediafire.com")))
                {
                    string link = null;
                    Match m = Regex.Match(page, "href=\"(https://download[^\"]*\\.mediafire\\.com/[^\"]+)\"");
                    if (m.Success) link = System.Net.WebUtility.HtmlDecode(m.Groups[1].Value);
                    else
                    {
                        m = Regex.Match(page, "data-scrambled-url=\"([^\"]+)\"");
                        if (m.Success) { try { string d = Encoding.UTF8.GetString(Convert.FromBase64String(m.Groups[1].Value)); if (d.StartsWith("https://")) link = d; } catch { } }
                    }
                    if (link != null && TrustedHost(link)) { url = link; continue; }
                }
                try { Directory.CreateDirectory(ProfileDir); File.WriteAllText(Path.Combine(ProfileDir, "update_last_page.html"), page); } catch { }
                throw new Exception("got a web page instead of the file (saved as profile\\update_last_page.html)");
            }
            throw new Exception("too many redirects");
        }

        void ShowAutoInstall()
        {
            if (outdated.Count == 0) { MessageBox.Show(this, "All your SPV3 files are up to date.", "SPV3.4"); return; }
            if (Process.GetProcessesByName("haloce").Length > 0) { MessageBox.Show(this, "Close SPV3 first: files the game is using can't be replaced.", "SPV3.4"); return; }
            // what will happen to each file
            List<string[]> plan = new List<string[]>();   // { release path, full destination, url, problem or "" }
            foreach (string o in outdated)
            {
                string[] rf = ReleaseFile(o);
                string dest = SafeDest(o), url = AutoUrl(o), problem = "";
                if (rf == null) problem = "not listed in news.json";
                else if (dest == null) problem = "news.json gives a place outside your SPV3 folder";
                else if (rf[1].Length != 64) problem = "no fingerprint (sha256) in news.json, so it can't be checked";
                else if (PackageOf(o) >= 0 && packages[PackageOf(o)][2].Length != 64) problem = "its zip has no fingerprint (sha256) in news.json, so it can't be checked";
                else if (!TrustedHost(url)) problem = "its link is not on GitHub or MediaFire";
                plan.Add(new string[] { o, dest ?? "", url, problem });
            }
            bool byHand = false;
            using (Form f = BigDialog("SPV3.4 - Install update", "Update SPV3"))
            {
                int W = f.ClientSize.Width, H = f.ClientSize.Height;
                long total = 0, unpacked = 0, replaced = 0, bigZip = 0; int ok = 0; List<int> zips = new List<int>();
                foreach (string[] pl in plan) if (pl[3].Length == 0)
                    {
                        ok++; int z = PackageOf(pl[0]); unpacked += ReleaseSize(pl[0]);
                        try { if (File.Exists(pl[1])) replaced += new FileInfo(pl[1]).Length; } catch { }
                        if (z < 0) total += ReleaseSize(pl[0]); else if (!zips.Contains(z)) { zips.Add(z); total += PackageSize(z); bigZip = Math.Max(bigZip, PackageSize(z)); }
                    }
                // room needed while it works: the unpacked files, the zip being unpacked, and the kept copies of replaced files
                long need = unpacked + bigZip + replaced, free = -1;
                try { free = new DriveInfo(Path.GetPathRoot(app)).AvailableFreeSpace; } catch { }
                bool tight = free >= 0 && free < need;
                Label sum = Para(f, ok + (ok == 1 ? " file, " : " files, ") + SizeText(total) + " to download. Needs about " + SizeText(need) + " free on the drive" + (free >= 0 ? " (" + SizeText(free) + " free now)" : "") + ".\n" +
                        "Installs into " + app + ". Replaced files are kept in its _update_backup folder.", 32, 62, W - 64, 48, tight ? Warn : PageInk);
                sum.Font = new Font("Segoe UI", 11.5f); sum.AutoEllipsis = true;
                int ly = 118;
                if (updateNotes.Length > 0) { BigText(f, updateNotes, ly, 112); ly += 124; }
                ListView lv = BigList(f, ly, H - ly - 172, new string[] { "File", "Size", "Installs to", "Status" }, new int[] { 37, 13, 29, 21 });
                foreach (string[] pl in plan)
                {
                    long sz = ReleaseSize(pl[0]);
                    ListViewItem it = new ListViewItem(new string[] { Path.GetFileName(pl[0].Replace('/', '\\')), sz > 0 ? SizeText(sz) : "", FolderText(pl[0]),
                        pl[3].Length > 0 ? "by hand only" : File.Exists(pl[1]) ? "replaces old" : "new file" });
                    it.ToolTipText = pl[3].Length > 0 ? pl[3] : pl[1] + "\nfrom " + FromText(pl[2]) + (PackageOf(pl[0]) >= 0 ? " (zip)" : "");
                    if (pl[3].Length > 0) it.ForeColor = Warn;
                    lv.Items.Add(it);
                }
                Label status = Para(f, tight ? "There may not be enough free space for this update." : ok < plan.Count ? (plan.Count - ok) + " file(s) can only be installed by hand." : "Close SPV3 before installing. Big maps can take a while.", 32, H - 164, W - 64, 46, tight ? Warn : PageMuted);
                status.Font = new Font("Segoe UI", 12f); status.TextAlign = ContentAlignment.MiddleLeft; status.AutoEllipsis = true;
                ProgressBar bar = new ProgressBar(); bar.SetBounds(30, H - 112, W - 60, 22); bar.Visible = false; f.Controls.Add(bar);
                Button go = BigButton(f, "Install " + ok + (ok == 1 ? " file" : " files"), 30, 270, true); go.Enabled = ok > 0;
                Button hand = BigButton(f, "Install by hand...", 312, 200, false); hand.Click += delegate { byHand = true; f.Close(); };
                Button close = BigButton(f, "Not now", W - 30 - 180, 180, false); close.DialogResult = DialogResult.Cancel; f.CancelButton = close;
                if (ok == 0) f.Tag = hand;
                bool busy = false, cancel = false, installing = false, launcherReplaced = false;
                f.FormClosing += delegate (object o, FormClosingEventArgs e)
                {
                    if (!busy) return;
                    e.Cancel = true;
                    if (cancel) return;
                    if (installing) { status.Text = "Putting the files in place - this can't be stopped now."; return; }
                    if (MessageBox.Show(f, "Stop the update? What has been downloaded so far is thrown away, and your SPV3 files stay as they are.", "SPV3.4", MessageBoxButtons.YesNo, MessageBoxIcon.Question, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
                    if (busy && !installing) { cancel = true; status.Text = "Stopping..."; }
                };
                go.Click += delegate
                {
                    if (Process.GetProcessesByName("haloce").Length > 0) { MessageBox.Show(f, "Close SPV3 first: files the game is using can't be replaced.", "SPV3.4"); return; }
                    if (tight && MessageBox.Show(f, "This update needs about " + SizeText(need) + " free, and the drive has " + SizeText(free) + ". Try anyway?", "SPV3.4", MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes) return;
                    bool marked = navCur == go; if (marked) NavReset();
                    busy = true; go.Enabled = false; hand.Visible = false; close.Text = "Stop"; bar.Visible = true; bar.Maximum = 1000; f.Tag = lv; status.ForeColor = PageInk;
                    if (marked) NavMark(lv);                                                    // not on Stop: a second press of A must not stop it
                    System.Threading.Thread t = new System.Threading.Thread(delegate ()
                    {
                        string stamp = DateTime.Now.ToString("yyyy-MM-dd HHmm");
                        string tmp = Path.Combine(app, "_update_tmp"), backup = Path.Combine(Path.Combine(app, "_update_backup"), stamp);
                        List<string> log = new List<string>(); List<int> ready = new List<int>();
                        Action<string, int> show = delegate (string text, int pv) { try { f.BeginInvoke((MethodInvoker)delegate { status.Text = text; if (pv >= 0) bar.Value = Math.Min(1000, pv); }); } catch { } };
                        Action<int, string> mark = delegate (int i, string text) { try { f.BeginInvoke((MethodInvoker)delegate { lv.Items[i].SubItems[3].Text = text; lv.EnsureVisible(i); }); } catch { } };
                        long done = 0;
                        // the bar counts every stage: downloading, unpacking files out of zips, and installing (backing up
                        // the old file and moving the new one in); each counts by size
                        long unpackTotal = 0, installTotal = 0;
                        foreach (string[] pl0 in plan) if (pl0[3].Length == 0) { long sz0 = ReleaseSize(pl0[0]); installTotal += sz0; if (PackageOf(pl0[0]) >= 0) unpackTotal += sz0; }
                        long work = Math.Max(1, total + unpackTotal + installTotal), worked = 0;   // worked: unpacked + installed so far
                        Func<long, int> prog = delegate (long extra) { return (int)Math.Min(1000, (done + worked + extra) * 1000 / work); };
                        // downloads one link to a file, showing progress (throws on any problem)
                        Action<string, string, long, string> fetch = delegate (string url, string to, long size, string label)
                        {
                            Directory.CreateDirectory(Path.GetDirectoryName(to));
                            using (System.Net.WebResponse rs = OpenDownload(url))
                            using (Stream src = rs.GetResponseStream())
                            using (FileStream dst = File.Create(to))
                            {
                                byte[] buf = new byte[1 << 16]; int n; long got = 0; int tick = Environment.TickCount;
                                while ((n = src.Read(buf, 0, buf.Length)) > 0)
                                {
                                    if (cancel) throw new OperationCanceledException();
                                    dst.Write(buf, 0, n); got += n;
                                    if (Environment.TickCount - tick > 250) { tick = Environment.TickCount; show("Downloading " + label + " - " + SizeText(got) + (size > 0 ? " of " + SizeText(size) : ""), prog(got)); }
                                }
                            }
                        };
                        // 1. download and check every file of its own
                        for (int i = 0; i < plan.Count && !cancel; i++)
                        {
                            string[] pl = plan[i]; if (pl[3].Length > 0 || PackageOf(pl[0]) >= 0) continue;
                            string[] rf = ReleaseFile(pl[0]); string part = Path.Combine(tmp, pl[0].Replace('/', '\\')) + ".part";
                            long size = ReleaseSize(pl[0]);
                            try
                            {
                                mark(i, "downloading");
                                fetch(pl[2], part, size, pl[0]);
                                mark(i, "checking"); show("Checking " + pl[0], prog(0));
                                long len = new FileInfo(part).Length;
                                if (size > 0 && len != size) throw new Exception("downloaded " + SizeText(len) + ", expected " + SizeText(size));
                                if (Sha256(part) != rf[1]) throw new Exception("fingerprint does not match news.json");
                                ready.Add(i); done += size; mark(i, "downloaded"); log.Add("checked  " + pl[0]);
                            }
                            catch (OperationCanceledException) { mark(i, "stopped"); }
                            catch (Exception e) { mark(i, "failed"); log.Add("FAILED   " + pl[0] + ": " + e.Message); try { File.Delete(part); } catch { } }
                        }
                        // 1b. each zip: download, check, then take out and check the files it holds that are needed
                        foreach (int z in zips)
                        {
                            if (cancel) break;
                            List<int> rows = new List<int>();
                            for (int i = 0; i < plan.Count; i++) if (plan[i][3].Length == 0 && PackageOf(plan[i][0]) == z) rows.Add(i);
                            string zipPath = Path.Combine(tmp, "_zip" + z + ".zip");
                            long zsize = PackageSize(z);
                            try
                            {
                                foreach (int i in rows) mark(i, "downloading zip");
                                fetch(AutoUrl(plan[rows[0]][0]), zipPath, zsize, packages[z][0]);
                                foreach (int i in rows) mark(i, "checking zip");
                                long len = new FileInfo(zipPath).Length;
                                if (zsize > 0 && len != zsize) throw new Exception("downloaded " + SizeText(len) + ", expected " + SizeText(zsize));
                                if (Sha256(zipPath) != packages[z][2]) throw new Exception("the zip's fingerprint does not match news.json");
                                done += zsize; log.Add("checked  " + packages[z][0]);
                                using (System.IO.Compression.ZipArchive za = new System.IO.Compression.ZipArchive(File.OpenRead(zipPath), System.IO.Compression.ZipArchiveMode.Read))
                                {
                                    foreach (int i in rows)
                                    {
                                        string[] pl = plan[i]; string want = pl[0].Replace('\\', '/').TrimStart('/');
                                        string part = Path.Combine(tmp, pl[0].Replace('/', '\\')) + ".part";
                                        try
                                        {
                                            if (cancel) break;
                                            // the file at that path in the zip, or under one top folder (e.g. SPV3.4/maps/a10.map)
                                            System.IO.Compression.ZipArchiveEntry ze = null;
                                            foreach (System.IO.Compression.ZipArchiveEntry e2 in za.Entries)
                                            {
                                                string en = e2.FullName.Replace('\\', '/').TrimStart('/');
                                                if (string.Equals(en, want, StringComparison.OrdinalIgnoreCase)) { ze = e2; break; }
                                                if (ze == null && en.EndsWith("/" + want, StringComparison.OrdinalIgnoreCase) && en.IndexOf('/') == en.Length - want.Length - 1) ze = e2;
                                            }
                                            if (ze == null) throw new Exception("not found in " + packages[z][0]);
                                            mark(i, "unpacking");
                                            long size = ReleaseSize(pl[0]);
                                            Directory.CreateDirectory(Path.GetDirectoryName(part));
                                            using (Stream src = ze.Open()) using (FileStream dst = File.Create(part))
                                            {
                                                byte[] ub = new byte[1 << 16]; int un; long uget = 0; int ut = Environment.TickCount;
                                                show("Unpacking " + pl[0], prog(0));
                                                while ((un = src.Read(ub, 0, ub.Length)) > 0)
                                                {
                                                    if (cancel) throw new OperationCanceledException();
                                                    dst.Write(ub, 0, un); uget += un;
                                                    if (Environment.TickCount - ut > 250) { ut = Environment.TickCount; show("Unpacking " + pl[0] + " - " + SizeText(uget) + (size > 0 ? " of " + SizeText(size) : ""), prog(Math.Min(uget, size > 0 ? size : uget))); }
                                                }
                                            }
                                            worked += size;
                                            show("Checking " + pl[0], prog(0));
                                            long plen = new FileInfo(part).Length;
                                            if (size > 0 && plen != size) throw new Exception("unpacked " + SizeText(plen) + ", expected " + SizeText(size));
                                            if (Sha256(part) != ReleaseFile(pl[0])[1]) throw new Exception("fingerprint does not match news.json");
                                            ready.Add(i); mark(i, "downloaded"); log.Add("checked  " + pl[0] + " (from " + packages[z][0] + ")");
                                        }
                                        catch (Exception e) { mark(i, "failed"); log.Add("FAILED   " + pl[0] + ": " + e.Message); try { File.Delete(part); } catch { } }
                                    }
                                }
                            }
                            catch (OperationCanceledException) { foreach (int i in rows) mark(i, "stopped"); }
                            catch (Exception e) { foreach (int i in rows) mark(i, "failed"); log.Add("FAILED   " + packages[z][0] + ": " + e.Message); }
                            try { File.Delete(zipPath); } catch { }
                        }
                        // 2. install what checked out (nothing is replaced if the player stopped it)
                        int installed = 0;
                        installing = true;
                        if (!cancel)
                            foreach (int i in ready)
                            {
                                string[] pl = plan[i]; string part = Path.Combine(tmp, pl[0].Replace('/', '\\')) + ".part";
                                try
                                {
                                    show("Installing " + pl[0], prog(0));
                                    Directory.CreateDirectory(Path.GetDirectoryName(pl[1]));
                                    if (File.Exists(pl[1]))
                                    {
                                        string bk = Path.Combine(backup, pl[0].Replace('/', '\\'));
                                        Directory.CreateDirectory(Path.GetDirectoryName(bk));
                                        File.Copy(pl[1], bk, true);
                                        if (string.Equals(pl[1], Application.ExecutablePath, StringComparison.OrdinalIgnoreCase))
                                        {
                                            string old = pl[1] + ".old"; if (File.Exists(old)) File.Delete(old);
                                            File.Move(pl[1], old); launcherReplaced = true;
                                        }
                                        else File.Delete(pl[1]);
                                    }
                                    File.Move(part, pl[1]);
                                    worked += ReleaseSize(pl[0]); show("Installed " + pl[0], prog(0));
                                    installed++; mark(i, "installed"); log.Add("installed " + pl[0] + " -> " + pl[1]);
                                }
                                catch (Exception e) { mark(i, "failed"); log.Add("FAILED   " + pl[0] + " (install): " + e.Message); }
                            }
                        try { Directory.Delete(tmp, true); } catch { }
                        try
                        {
                            Directory.CreateDirectory(ProfileDir);
                            File.AppendAllText(Path.Combine(ProfileDir, "update_log.txt"), "---- " + stamp + "\r\n" + Privacy.Clean(string.Join("\r\n", log.ToArray())) + "\r\n");
                        }
                        catch { }
                        List<string> still = FindOutdated();
                        int failed = 0; foreach (string l in log) if (l.StartsWith("FAILED")) failed++;
                        try
                        {
                            f.BeginInvoke((MethodInvoker)delegate
                            {
                                busy = false; bar.Value = 1000; close.Text = "Close"; Button next = close;
                                ShowOutdated(still);
                                status.Text = cancel && installed == 0 ? "Stopped. Nothing was replaced." :
                                    installed + (installed == 1 ? " file installed. " : " files installed. ") + (failed > 0 ? failed + " failed (see profile\\update_log.txt). " : "") +
                                    (launcherReplaced ? "The launcher was updated: press Restart Launcher." : still.Count == 0 ? "SPV3 is up to date." : still.Count + " file(s) still need updating.");
                                status.ForeColor = failed > 0 ? Warn : Color.FromArgb(0x1E, 0x7B, 0x47);
                                if (launcherReplaced)
                                {
                                    go.Visible = false; Button rs = BigButton(f, "Restart Launcher", 30, 270, true); next = rs;
                                    rs.Click += delegate { try { Process.Start(Application.ExecutablePath); } catch { } f.Close(); Close(); };
                                }
                                f.Tag = next; if (navCur != null) { NavReset(); NavMark(next); }
                            });
                        }
                        catch { }
                    });
                    t.IsBackground = true; t.Start();
                };
                f.ShowDialog(this);
            }
            if (byHand) BeginInvoke((MethodInvoker)delegate { ShowUpdate(); });
        }

        // ---- Community
        void BuildCommunity()
        {
            Panel p = Page("Community");
            int x1 = 56, x2 = 56 + ColW + ColGap, x3 = 56 + 2 * (ColW + ColGap);
            Heading(p, "SPV3", x1, 26);
            int y = LinkList(p, x1, 74, new string[] { "Subreddit|reddit.com/r/halospv3|https://www.reddit.com/r/halospv3", "Discord|discord.gg/B3DHXpm|https://discord.gg/B3DHXpm",
                "Wiki|halo-spv3.fandom.com|https://halo-spv3.fandom.com/wiki/Halo_SPV3_Wiki", "Twitter|@halo_legacies|https://x.com/halo_legacies" });
            Heading(p, "Documents", x1, y + 20);
            List<string> docs = new List<string>();
            string[,] pdfs = { { "Readme", "readme.pdf" }, { "Changelog", "changelog.pdf" } };
            for (int i = 0; i < pdfs.GetLength(0); i++)
            {
                string f = Path.Combine(app, pdfs[i, 1]);
                docs.Add(pdfs[i, 0] + "|" + (File.Exists(f) ? pdfs[i, 1] : "not found") + "|" + (File.Exists(f) ? f : ""));
            }
            docs.Add("Credits \u25BE|SPV3, SPV3.3, SPV3.4|" + CreditsMenuKey);
            LinkList(p, x1, y + 68, docs.ToArray());
            Heading(p, "Halo Legacies", x2, 26);
            LinkList(p, x2, 74, new string[] { "Blog|halo-legacies.blogspot.com|https://halo-legacies.blogspot.com", "Instagram|@halo_legacies|https://www.instagram.com/halo_legacies",
                "Bluesky|@halo-legacies.bsky.social|https://bsky.app/profile/halo-legacies.bsky.social", "Threads|@halo_legacies|https://www.threads.com/@halo_legacies" });
            Heading(p, "Associated Projects", x3, 26);
            y = LinkList(p, x3, 74, new string[] { "Recreation|by SOI|https://steamcommunity.com/sharedfiles/filedetails/?id=3402885215",
                "Halo 4 Genesong Cut|by SOI|https://steamcommunity.com/sharedfiles/filedetails/?id=3148457676",
                "SOI's Singleplayer Adventure V3|by SOI|https://steamcommunity.com/sharedfiles/filedetails/?id=2906165512" });
            Heading(p, "Source Code", x3, y + 20);
            LinkList(p, x3, y + 68, new string[] { "SPV3 on GitHub|link not set yet|" });
            Panel bar = BottomBar(p);
            BarButton(bar, "Back", 56).Click += delegate { Show("Home"); };
            L(bar, "Version " + Version, 56 + 152 + 24, BarH / 2 - 9, 9.5f, BarMuted, false);
        }
        int LinkList(Panel p, int x, int y, string[] items)
        {
            foreach (string item in items)
            {
                string[] f = item.Split('|');
                string url = f[2];
                Label name = L(p, f[0], x, y + 8, 10f, url.Length > 0 ? PageInk : PageMuted, false); name.Font = RowFont;
                Label sub = L(p, f[1], x, y + 8, 8.5f, PageMuted, false); sub.Left = x + ColW - sub.PreferredWidth;
                if (url.Length > 0)
                {
                    foreach (Label l in new Label[] { name, sub })
                    {
                        l.Cursor = Cursors.Hand;
                        if (url == CreditsMenuKey) { Hint(l, "Credits"); l.Click += delegate { ShowCreditsMenu(name); }; }
                        else l.Click += delegate { Open(url); };
                    }
                    name.MouseEnter += delegate { name.ForeColor = Selected; };
                    name.MouseLeave += delegate { name.ForeColor = PageInk; };
                }
                Rule(p, x, y + 38);
                y += 40;
            }
            return y;
        }

        // ---- Play
        void Play()
        {
            SaveSettings();
            if (!Checks.HaloCeInstalled() && !AskForHaloCe()) return;
            if (!File.Exists(Exe)) { MessageBox.Show("haloce.exe was not found in\n" + app + "\n\nPut this program in the SPV3 game folder.", "SPV3.4"); return; }
            if (Process.GetProcessesByName("haloce").Length > 0) { MessageBox.Show("The game is already running.", "SPV3.4"); return; }
            // Halo can't open a window as big as the screen (the window frame doesn't fit), so it falls back to a 640 x 480
            // window. In that case start full screen this time and say why.
            string modeName = set.Get("display_mode");
            bool windowed = modeName == "Windowed", borderless = modeName == "Borderless";
            // Borderless: a frameless window the size of the screen. Halo can't do that by itself; controls\spv3_borderless.dll
            // makes it possible, and only acts when the launcher asks for it (SPV3_BORDERLESS=1, for the game only).
            if (borderless && !File.Exists(Path.Combine(app, @"controls\spv3_borderless.dll")))
            {
                if (MessageBox.Show(this, "Borderless mode needs controls\\spv3_borderless.dll, which is missing from the SPV3 folder.\n\nSPV3 will start in full screen mode instead.",
                    "SPV3.4 - starting in full screen", MessageBoxButtons.OKCancel, MessageBoxIcon.Information) != DialogResult.OK) return;
                borderless = false;
            }
            Display.Monitor mon = ChosenMonitor();
            Size want = ChosenResolution(), screen = mon.Bounds.Size;
            if (windowed && (want.Width >= screen.Width || want.Height >= screen.Height))
            {
                DialogResult r = MessageBox.Show(this,
                    "Windowed mode needs a resolution smaller than your screen (" + screen.Width + " x " + screen.Height + ").\n\n" +
                    "At " + want.Width + " x " + want.Height + " Halo would open in a small 640 x 480 window, so SPV3 will start in full screen mode instead.\n\n" +
                    "To play in a window, choose a lower resolution in Settings, or choose Display Mode \"Borderless\" to fill the screen without a frame.",
                    "SPV3.4 - starting in full screen", MessageBoxButtons.OKCancel, MessageBoxIcon.Information);
                if (r != DialogResult.OK) return;
                windowed = false;
            }
            try
            {
                Directory.CreateDirectory(Path.Combine(ProfileDir, "OpenSauce"));
                EnsureProfile();
                Game.WriteInitc(app, set, Resume.Lines(app, ProfileDir));
                Game.WriteChimera(ProfileDir, set);
                try { BodyWeight.WriteExtrasIni(app, set); } catch { }   // ragdoll on/off and body weights (SPV3.4 Extras)
                SetEnhancedAudio(set.On("eax_audio"));
                File.WriteAllText(Path.Combine(ProfileDir, @"OpenSauce\OS_Settings.User.xml"), Game.OpenSauceXml(set, ChosenFov(), app), new UTF8Encoding(false));
                Game.ApplyGpuPreference(Exe, set.On("gpu_high"));

                Size s = ChosenResolution();
                StringBuilder a = new StringBuilder();
                if (set.On("console")) a.Append("-console ");
                if (set.On("devmode")) a.Append("-devmode ");
                if (windowed || borderless) a.Append("-window ");
                a.Append("-vidmode " + s.Width + "," + s.Height + " ");
                if (mon.Number > 1) a.Append("-adapter " + mon.Number + " ");      // Halo counts screens from 1
                a.Append("-path \"" + ProfileDir + "\" ");

                docsBefore = Directory.Exists(Checks.DocumentsHalo());
                programDataBefore = Directory.Exists(Checks.ProgramDataOs());
                started = DateTime.Now;
                ProcessStartInfo psi = new ProcessStartInfo();
                psi.FileName = Exe; psi.WorkingDirectory = app; psi.Arguments = a.ToString().Trim(); psi.UseShellExecute = false;
                if (borderless) psi.EnvironmentVariables["SPV3_BORDERLESS"] = "1";
                Process proc = Process.Start(psi);
                lastArgs = psi.Arguments;
                // borderless below the screen's size: the frameless window is stretched to fill the screen (Direct3D scales the
                // picture to the window); on another screen the window is moved there
                if ((windowed || borderless) && (!mon.Primary || (borderless && s != mon.Bounds.Size))) MoveGameWindow(proc, mon, borderless, s);
                playNote.Text = "The game is running. A test report is written when it closes.";
                proc.EnableRaisingEvents = true;
                proc.Exited += delegate
                {
                    int code = 0; try { code = proc.ExitCode; } catch { }
                    string summary = "Game run: started " + started.ToString("yyyy-MM-dd HH:mm:ss") + ", ran " + (int)(DateTime.Now - started).TotalSeconds + " seconds, exit code " + code + ".";
                    try { BeginInvoke((MethodInvoker)delegate { WriteReport(summary); playNote.Text = "Game closed. SPV3_test_report.txt was updated."; RefreshStatus(); }); } catch { }
                };
            }
            catch (Exception e)
            {
                MessageBox.Show("The game could not be started.\n\n" + e.Message, "SPV3.4");
                try { WriteReport("Start failed: " + e); } catch { }
            }
        }
        string lastArgs = "(game not started yet in this session)";

        // Halo puts its window in the middle of the main screen. For Windowed / Borderless on another screen, move it there
        // once it appears (borderless: fill that screen; windowed: centred on it).
        [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr wnd, IntPtr after, int x, int y, int w, int h, uint flags);
        [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr wnd, out RECT r);
        [DllImport("user32.dll")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr ctx);
        [StructLayout(LayoutKind.Sequential)] struct RECT { public int Left, Top, Right, Bottom; }
        void MoveGameWindow(Process proc, Display.Monitor mon, bool borderless, Size size)
        {
            System.Threading.Thread t = new System.Threading.Thread(delegate ()
            {
                try { SetThreadDpiAwarenessContext(new IntPtr(-4)); } catch { }       // real pixels (Windows 10 and later)
                for (int i = 0; i < 300; i++)
                {
                    System.Threading.Thread.Sleep(200);
                    try
                    {
                        proc.Refresh();
                        if (proc.HasExited) return;
                        IntPtr w = proc.MainWindowHandle;
                        if (w == IntPtr.Zero) continue;
                        RECT r; GetWindowRect(w, out r);
                        int ww = r.Right - r.Left, wh = r.Bottom - r.Top;
                        if (ww <= 0 || wh <= 0) continue;
                        Rectangle b = mon.Bounds;
                        if (borderless) SetWindowPos(w, IntPtr.Zero, b.X, b.Y, b.Width, b.Height, 0x0004 | 0x0010);
                        else SetWindowPos(w, IntPtr.Zero, b.X + Math.Max(0, (b.Width - ww) / 2), b.Y + Math.Max(0, (b.Height - wh) / 2), 0, 0, 0x0001 | 0x0004 | 0x0010);
                        return;
                    }
                    catch { }
                }
            });
            t.IsBackground = true; t.Start();
        }

        // ---- player profile: on a first run, give the player the ready-made "SPV3" profile (SPV3 controller layout on all
        // four gamepad slots, made from the old SPV3 loader's preset) and point the game at it. A profile the player already
        // has is never touched; if lastprof.txt points at a profile that is gone, the first profile found is used instead.
        void EnsureProfile()
        {
            try
            {
                string saves = Path.Combine(ProfileDir, "savegames");
                Directory.CreateDirectory(saves);
                string lastprof = Path.Combine(ProfileDir, "lastprof.txt");
                if (File.Exists(lastprof))
                {
                    byte[] b = File.ReadAllBytes(lastprof);
                    int end = Array.IndexOf(b, (byte)0); if (end < 0) end = b.Length;
                    string dir = Encoding.Default.GetString(b, 0, end).TrimEnd('\\');
                    // only a profile inside this SPV3 folder counts: a folder copied from another PC (or another SPV3 folder on
                    // this one) can carry a lastprof.txt that points somewhere else, and the game would then use that profile
                    bool inside = false;
                    try { inside = dir.Length > 0 && Path.GetFullPath(dir).TrimEnd('\\').StartsWith(Path.GetFullPath(saves).TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase); } catch { }
                    if (inside && File.Exists(Path.Combine(dir, "blam.sav"))) { profileNote = "profile: " + Path.GetFileName(dir) + AddControls(Path.Combine(dir, "blam.sav")); return; }
                    if (dir.Length > 0 && !inside) lastprofNote = " (lastprof.txt pointed outside this SPV3 folder, at " + dir + " - reset)";
                }
                string chosen = null;
                foreach (string d in Directory.GetDirectories(saves))
                    if (File.Exists(Path.Combine(d, "blam.sav"))) { chosen = d; break; }
                if (chosen == null)
                {
                    using (Stream st = System.Reflection.Assembly.GetExecutingAssembly().GetManifestResourceStream("spv3_profile.sav"))
                    {
                        if (st == null) return;
                        chosen = Path.Combine(saves, "SPV3");
                        Directory.CreateDirectory(chosen);
                        using (FileStream fs = File.Create(Path.Combine(chosen, "blam.sav"))) st.CopyTo(fs);
                    }
                    File.WriteAllText(Path.Combine(chosen, "SPV3"), Path.Combine(chosen, "SPV3"), Encoding.Default);
                }
                byte[] pathBytes = Encoding.Default.GetBytes(chosen.TrimEnd('\\') + "\\");
                byte[] outb = new byte[256];
                int n = Math.Min(pathBytes.Length, 256 - 9);
                Array.Copy(pathBytes, outb, n);
                outb[n] = 0;
                Encoding.ASCII.GetBytes("lam.sav", 0, 7, outb, n + 1);
                File.WriteAllBytes(lastprof, outb);
                profileNote = "profile: " + Path.GetFileName(chosen) + " (set as the game's profile by the launcher)" + lastprofNote + AddControls(Path.Combine(chosen, "blam.sav"));
            }
            catch (Exception e) { profileNote = "profile could not be set up: " + e.Message; }
        }
        string profileNote = "profile: not checked yet";
        string lastprofNote = "";

        // Every launch, like the old SPV3 loader, the active profile gets: the chosen frame rate (default uncapped - a new Halo
        // profile is locked to 30 FPS), high audio quality and variety, and EAX / hardware audio when the DSOAL sound files are
        // there. With "SPV3 controller layout" on (default) it also gets the controller plugged in now, alone in slot 1, with
        // the SPV3 layout (see PadLayout); off: the controller part of the profile is left exactly as the player set it.
        // A backup of the profile as it was before the launcher first changed it is kept once as blam.sav.cl_bak.
        string AddControls(string sav)
        {
            try
            {
                byte[] b = File.ReadAllBytes(sav);
                if (b.Length != 8192) return ", profile file has an unexpected size, left alone";
                string bak = sav + ".cl_bak";
                if (!File.Exists(bak)) File.Copy(sav, bak);
                string fr = set.Get("frame_rate");
                b[0x0A6F] = (byte)(fr == "V-Sync" ? 1 : fr == "30 FPS" ? 2 : 0);   // 60 / 90 FPS: V-Sync off, capped by Chimera
                b[0x0B7D] = 2; b[0x0B7F] = 2;
                bool dsoal = set.On("eax_audio") && File.Exists(Path.Combine(app, "dsoal-aldrv.dll")) && File.Exists(Path.Combine(app, "dsound.dll"));
                b[0x0B7B] = (byte)(dsoal ? 1 : 0); b[0x0B7C] = (byte)(dsoal ? 1 : 0);
                string msg = ", frame rate " + (fr == "" ? "60 FPS" : fr) + ", audio high" + (dsoal ? " with EAX" : "");
                string kbm = set.Get("kbm_preset");
                if (ControlPresets.ApplyKbm(b, kbm)) msg += ", keys: " + kbm;
                string padName = set.Get("pad_preset");
                if (padName == "") padName = set.On("pad_layout") ? "SPV3" : ControlPresets.Keep;
                int[] layout = ControlPresets.Pad(padName);
                if (layout == null)
                {
                    PadLayout.FixChecksum(b);
                    File.WriteAllBytes(sav, b);
                    return msg + ", controller layout: kept as the player set it";
                }
                string before = PadLayout.Describe(b);
                List<string> notes = new List<string>();
                List<PadDevice> pads = Pads.Connected(notes);
                PadDevice use = pads.Count > 0 ? pads[0] : null;
                PadLayout.Apply(b, use, layout);
                File.WriteAllBytes(sav, b);
                msg += ", controllers plugged in: " + pads.Count + ", before: " + before + ", now: " + PadLayout.Describe(b)
                    + (use != null ? " with the " + padName + " layout" : "");
                if (pads.Count > 1) msg += " (only the first is used - more than one in a profile can crash the game)";
                foreach (string n in notes) msg += "; " + n;
                return msg;
            }
            catch (Exception e) { return ", profile could not be updated: " + e.Message; }
        }

        // ---- test report
        string WriteReport(string runLine)
        {
            StringBuilder r = new StringBuilder();
            r.AppendLine("SPV3.4 launcher test report - " + DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss"));
            r.AppendLine("Launcher version: " + Version);
            r.AppendLine("News and updates" + (NewsChannel.Length > 0 ? " (" + NewsFile + ")" : "") + ": " + (set.On("check_news") ? newsNote : "turned off") + (outdated.Count > 0 ? " (" + string.Join(", ", outdated.ToArray()) + ")" : ""));
            r.AppendLine();
            r.AppendLine("== This PC");
            r.AppendLine("Windows: " + Environment.OSVersion.VersionString + (Environment.Is64BitOperatingSystem ? " (64-bit)" : " (32-bit)"));
            r.AppendLine(".NET Framework: " + Checks.DotNet());
            r.AppendLine("Graphics: " + Checks.Gpus());
            Size n = Display.Native();
            r.AppendLine("Screen: " + n.Width + " x " + n.Height);
            foreach (Display.Monitor m in Display.Monitors()) r.AppendLine("  " + m.Label + " at " + m.Bounds.X + "," + m.Bounds.Y + " (" + m.Name + ", " + m.Device + ")");
            r.AppendLine("Chosen: Display " + set.Get("display") + ", resolution " + set.Get("resolution") + (set.Get("resolution") == "Custom" ? " " + set.Get("res_w") + " x " + set.Get("res_h") : "") + ", interpolation " + set.Get("interp_level"));
            r.AppendLine("Game folder: " + app);
            r.AppendLine();
            r.AppendLine("== Game files");
            List<string> missing = Checks.MissingFiles(app);
            r.AppendLine(missing.Count == 0 ? "All " + (Checks.RequiredFiles.Length + 1) + " checked files are present." : "MISSING: " + string.Join(", ", missing.ToArray()));
            string maps = Path.Combine(app, "maps");
            if (Directory.Exists(maps))
                r.AppendLine("Maps folder: " + Directory.GetFiles(maps, "*.yelo").Length + " .yelo, " + Directory.GetFiles(maps, "*.map").Length + " .map");
            string dll = Path.Combine(app, "dinput8.dll");
            if (File.Exists(dll))
                r.AppendLine("OpenSauce DLL: " + (Checks.FileContains(dll, "<Path>$(CommonAppData)") ? "INSTALLER build (reads its data from ProgramData) - the portable build is needed for this test" : "portable build (reads its data from the game folder)"));
            if (File.Exists(Exe))
                r.AppendLine("haloce.exe GPU marker: " + (Checks.FileContains(Exe, "NvOptimusEnablement") ? "present" : "not present"));
            r.AppendLine();
            r.AppendLine("== Outside the game folder");
            bool docsNow = Directory.Exists(Checks.DocumentsHalo()), pdNow = Directory.Exists(Checks.ProgramDataOs());
            r.AppendLine("Documents\\My Games\\Halo CE: " + (docsNow ? "EXISTS" : "does not exist") + (started != DateTime.MinValue ? " (before this run: " + (docsBefore ? "existed" : "did not exist") + ")" : ""));
            r.AppendLine("ProgramData\\Kornner Studios: " + (pdNow ? "EXISTS" : "does not exist") + (started != DateTime.MinValue ? " (before this run: " + (programDataBefore ? "existed" : "did not exist") + ")" : ""));
            r.AppendLine("Halo CE registry entry: " + Checks.HaloCeRegistry());
            r.AppendLine("Windows GPU preference for haloce.exe: " + Game.ReadGpuPreference(Exe));
            r.AppendLine("Linux / Steam Deck: " + (Checks.WineVersion() ?? "no (Windows)") + ", WINEDLLOVERRIDES=" + (Environment.GetEnvironmentVariable("WINEDLLOVERRIDES") ?? "(not set)"));
            string mcc = Checks.FindMcc();
            r.AppendLine("MCC: " + (mcc == null ? "not found" : mcc));
            r.AppendLine();
            r.AppendLine("== Last run");
            r.AppendLine(runLine);
            r.AppendLine("Launch options: " + lastArgs);
            r.AppendLine("Player " + profileNote);
            r.AppendLine("Campaign resume: " + Resume.LastNote);
            r.AppendLine();
            r.AppendLine("== Profile folder (" + ProfileDir + ")");
            if (Directory.Exists(ProfileDir))
            {
                string[] files = Directory.GetFiles(ProfileDir, "*", SearchOption.AllDirectories);
                Array.Sort(files, StringComparer.OrdinalIgnoreCase);
                int shown = 0;
                foreach (string f in files)
                {
                    if (shown++ >= 80) { r.AppendLine("  ... and " + (files.Length - 80) + " more"); break; }
                    FileInfo fi = new FileInfo(f);
                    r.AppendLine("  " + f.Substring(ProfileDir.Length + 1) + "  (" + fi.Length + " bytes, " + fi.LastWriteTime.ToString("HH:mm:ss") + ")");
                }
                if (files.Length == 0) r.AppendLine("  (empty)");
            }
            else r.AppendLine("  (not created yet)");
            r.AppendLine();
            r.AppendLine("== Settings used");
            string ini = Path.Combine(app, "spv3_launcher.ini");
            if (File.Exists(ini)) r.AppendLine(File.ReadAllText(ini));
            string outPath = Path.Combine(app, "SPV3_test_report.txt");
            File.WriteAllText(outPath, Privacy.Clean(r.ToString()));
            return outPath;
        }
    }
}
