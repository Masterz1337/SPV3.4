// SPV3.4 launcher / configurator - test build 0.18 (Display Mode: Full Screen / Windowed / Borderless). First version Written by Claude, 2026-12-03.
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
    static class Program
    {
        [STAThread]
        static void Main()
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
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
            Def("gpu_high", "1"); Def("console", "0"); Def("devmode", "0"); Def("attract", "1");
            Def("cinema_bars", "0"); Def("preset", "High"); Def("pad_layout", "1"); Def("frame_rate", "60 FPS"); Def("eax_audio", "0");
            Def("interpolation", "1"); Def("anisotropic", "1"); Def("doom_mode", "0"); Def("photo_mode", "0");
            Def("gbuffer", "1"); Def("normal_maps", "1"); Def("detail_normal_maps", "1"); Def("specular_maps", "1"); Def("specular_lighting", "1");
            Def("motion_blur", "Low"); Def("mxao", "Low"); Def("dof", "Low");
            Def("bloom", "1"); Def("lens_dirt", "1"); Def("volumetric", "1"); Def("antialiasing", "0"); Def("hud_visor", "1");
            Def("film_grain", "1"); Def("ssr", "0"); Def("deband", "1"); Def("adaptive_hdr", "1");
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

        public static Size Native()
        {
            try
            {
                DEVMODE dm = new DEVMODE();
                dm.dmSize = (short)Marshal.SizeOf(typeof(DEVMODE));
                if (EnumDisplaySettingsA(null, -1, ref dm) && dm.dmPelsWidth > 0) return new Size(dm.dmPelsWidth, dm.dmPelsHeight);
            }
            catch { }
            return Screen.PrimaryScreen.Bounds.Size;
        }
        public static List<Size> Modes()
        {
            List<Size> list = new List<Size>();
            try
            {
                DEVMODE dm = new DEVMODE();
                dm.dmSize = (short)Marshal.SizeOf(typeof(DEVMODE));
                for (int i = 0; i < 2000 && EnumDisplaySettingsA(null, i, ref dm); i++)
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
            b[0x0F] = (byte)(s.On("interpolation") ? 8 : 0);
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

        // The six presets of the old SPV3 loader, with its Chimera lines (frame interpolation, anisotropic filtering).
        // Order: gbuffer, adaptive_hdr, hud_visor, film_grain, volumetric, lens_dirt, motion_blur, dof, mxao, ssr, deband,
        //        normal_maps, detail_normal_maps, specular_maps, specular_lighting, bloom, interpolation, anisotropic
        public static readonly string[] PresetNames = { "Very Low", "Low", "Medium", "High", "Very High", "Ultra" };
        static readonly string[] PresetKeys = { "gbuffer", "adaptive_hdr", "hud_visor", "film_grain", "volumetric", "lens_dirt", "motion_blur", "dof", "mxao", "ssr", "deband",
                                                "normal_maps", "detail_normal_maps", "specular_maps", "specular_lighting", "bloom", "interpolation", "anisotropic" };
        static readonly string[][] PresetValues = {
            new string[] { "0", "1", "0", "0", "0", "0", "Off",      "Off",  "Off",  "0", "0", "0", "0", "0", "0", "0", "0", "0" },
            new string[] { "1", "1", "0", "0", "1", "1", "Off",      "Off",  "Off",  "0", "0", "1", "0", "0", "1", "0", "1", "0" },
            new string[] { "1", "1", "1", "0", "1", "1", "Built-in", "Low",  "Off",  "0", "1", "1", "1", "1", "1", "1", "1", "1" },
            new string[] { "1", "1", "1", "1", "1", "1", "Low",      "Low",  "Low",  "0", "1", "1", "1", "1", "1", "1", "1", "1" },
            new string[] { "1", "1", "1", "1", "1", "1", "High",     "High", "High", "0", "1", "1", "1", "1", "1", "1", "1", "1" },
            new string[] { "1", "1", "1", "1", "1", "1", "High",     "High", "High", "1", "1", "1", "1", "1", "1", "1", "1", "1" } };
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
        public static string FindMcc()
        {
            try
            {
                List<string> libs = new List<string>();
                using (RegistryKey k = Registry.CurrentUser.OpenSubKey(@"Software\Valve\Steam"))
                {
                    object sp = k == null ? null : k.GetValue("SteamPath");
                    if (sp != null) libs.Add(sp.ToString().Replace('/', '\\'));
                }
                if (libs.Count > 0)
                {
                    string vdf = Path.Combine(libs[0], @"steamapps\libraryfolders.vdf");
                    if (File.Exists(vdf))
                        foreach (Match m in Regex.Matches(File.ReadAllText(vdf), "\"path\"\\s+\"([^\"]+)\""))
                            libs.Add(m.Groups[1].Value.Replace(@"\\", @"\"));
                }
                foreach (string lib in libs)
                {
                    string p = Path.Combine(lib, @"steamapps\common\Halo The Master Chief Collection");
                    if (File.Exists(Path.Combine(p, "mcclauncher.exe"))) return p;
                }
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
    class PadDevice { public string Name; public ushort Vid, Pid; }

    static class PadLayout
    {
        static readonly int[] PadOffsets = { 0x22A, 0x22C, 0x22E, 0x230, 0x232, 0x234, 0x236, 0x238, 0x23A, 0x23C, 0x23E, 0x26A, 0x26C, 0x26E, 0x270, 0x272, 0x274, 0x276, 0x278, 0x27A, 0x27C, 0x27E, 0x2AA, 0x2AC, 0x2AE, 0x2B0, 0x2B2, 0x2B4, 0x2B6, 0x2B8, 0x2BA, 0x2BC, 0x2BE, 0x2EA, 0x2EC, 0x2EE, 0x2F0, 0x2F2, 0x2F4, 0x2F6, 0x2F8, 0x2FA, 0x2FC, 0x2FE, 0x33A, 0x33C, 0x33E, 0x340, 0x342, 0x344, 0x346, 0x348, 0x34A, 0x34C, 0x34E, 0x350, 0x3BA, 0x3BC, 0x3BE, 0x3C0, 0x3C2, 0x3C4, 0x3C6, 0x3C8, 0x3CA, 0x3CC, 0x3CE, 0x3D0, 0x43A, 0x43C, 0x43E, 0x440, 0x442, 0x444, 0x446, 0x448, 0x44A, 0x44C, 0x44E, 0x450, 0x4BA, 0x4BC, 0x4BE, 0x4C0, 0x4C2, 0x4C4, 0x4C6, 0x4C8, 0x4CA, 0x4CC, 0x4CE, 0x4D0, 0x53A, 0x53E, 0x542, 0x546, 0x63A, 0x63E, 0x642, 0x646, 0x73A, 0x73E, 0x742, 0x746, 0x83A, 0x83E, 0x842, 0x846 };
        static readonly int[] Slot1Offsets = { 0x33C, 0x33A, 0x340, 0x33E, 0x23A, 0x53A, 0x22A, 0x22C, 0x22E, 0x230, 0x344, 0x342, 0x348, 0x346, 0x23C, 0x232, 0x34A, 0x234, 0x34C };
        static readonly ushort[] Slot1Values = { 0x13, 0x14, 0x15, 0x16, 0xA, 0xD, 0x0, 0x1, 0x2, 0x3, 0x17, 0x18, 0x19, 0x1A, 0xB, 0x6, 0x5, 0x4, 0x7 };
        const int RecordStart = 0x1108, RecordSize = 0x220, NameBytes = 0x20C;

        public static void Apply(byte[] sav, PadDevice dev)
        {
            foreach (int o in PadOffsets) Put(sav, o, 0x7FFF);                               // every controller binding: unbound
            for (int i = 0; i < 4; i++) { Put(sav, 0x32A + 4 * i, 0xFFFF); Put(sav, 0x32C + 4 * i, 0xFFFF); }   // menu accept / back
            Array.Clear(sav, RecordStart, RecordSize * 4);                                   // all four controller records: empty
            if (dev != null)
            {
                for (int i = 0; i < Slot1Offsets.Length; i++) Put(sav, Slot1Offsets[i], Slot1Values[i]);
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
                    LastNote = (map == "" ? "no checkpoint yet" : "last map " + map + " is not a campaign mission") + " - starts at the first mission on Legendary";
                    map = first; diff = "impossible";
                    if (!missions.TryGetValue(first, out value)) value = "2";
                }
                else LastNote = "resumes " + map + " on " + diff;
                return "\r\n;;; Campaign resume (from the profile's last checkpoint)\r\nset " + variable + " " + value + "\r\ngame_difficulty_set " + diff + "\r\n";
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
            using (var tag = new SolidBrush(Color.FromArgb(0xF4, 0xF6, 0xF9))) g.FillRectangle(tag, nx, ny, 72, 36);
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
        const string Version = "0.18 test build";

        readonly string app = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
        readonly Settings set;
        readonly Dictionary<string, Panel> pages = new Dictionary<string, Panel>();
        readonly Dictionary<string, Button> navButtons = new Dictionary<string, Button>();
        Label filesStatus, mccStatus, fovLabel, playNote;
        ComboBox resolutionBox;
        CheckBox fovAuto;
        NumericUpDown fovBox;
        bool docsBefore, programDataBefore;
        DateTime started;

        string Exe { get { return Path.Combine(app, "haloce.exe"); } }
        string ProfileDir { get { return Path.Combine(app, "profile"); } }

        public MainForm()
        {
            set = new Settings(Path.Combine(app, "spv3_launcher.ini"));
            Text = "SPV3.4";
            Icon = AppIcon();
            ClientSize = new Size(1120, 780);
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Ground; ForeColor = Ink;
            Font = new Font("Segoe UI", 9.5f);
            BuildHome(); BuildSettings(); BuildMcc(); BuildCommunity();
            Show("Home");
            RefreshStatus();
            HideGameExe();
            Shown += delegate { if (!Checks.HaloCeInstalled()) AskForHaloCe(); };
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
                Button dl = new Button(); dl.Text = "Download Halo Custom Edition"; dl.SetBounds(24, 108, 260, 36);
                dl.FlatStyle = FlatStyle.Flat; dl.BackColor = Selected; dl.ForeColor = Color.White; dl.FlatAppearance.BorderSize = 0;
                dl.Click += delegate { try { Process.Start(HaloCeDownload); } catch { } };
                f.Controls.Add(dl);
                Label k = new Label(); k.Text = "You do not need a physical Halo PC CD to run SPV3, just your Halo PC CD Key.";
                k.ForeColor = PageMuted; k.SetBounds(24, 156, 472, 40); f.Controls.Add(k);
                Button again = new Button(); again.Text = "Check again"; again.SetBounds(290, 214, 110, 34);
                again.FlatStyle = FlatStyle.Flat; again.FlatAppearance.BorderColor = BtnEdge; again.BackColor = BtnFace;
                again.Click += delegate
                {
                    if (Checks.HaloCeInstalled()) f.DialogResult = DialogResult.OK;
                    else MessageBox.Show(f, "Halo Custom Edition still isn't installed on this PC.", "SPV3.4");
                };
                f.Controls.Add(again);
                Button close = new Button(); close.Text = "Close"; close.SetBounds(406, 214, 90, 34);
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
        Button B(Control parent, string text, int x, int y, int w, int h, bool primary)
        {
            Button b = new Button();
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
            parent.Controls.Add(c); return c;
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
            return D(parent, x + ColW - w - 4, y, w, items, key);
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
        void Show(string name)
        {
            foreach (KeyValuePair<string, Panel> kv in pages) kv.Value.Visible = kv.Key == name;
            if (name == "Settings") settingsSnapshot = set.Snapshot();
        }
        static void Open(string url)
        {
            try { Process.Start(url); } catch (Exception e) { MessageBox.Show("Could not open " + url + "\n" + e.Message, "SPV3.4"); }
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
            links.Add(new string[] { "Twitter", "" });
            links.Add(new string[] { "Discord", "" });
            links.Add(new string[] { "Wikia", "" });
            links.Add(new string[] { "|", null });
            string[,] pdfs = { { "Readme", "readme.pdf" }, { "Changelog", "changelog.pdf" }, { "Credits", "credits.pdf" }, { "SPV3.3 Credits", "SPV3.3 Credits.pdf" } };
            for (int i = 0; i < pdfs.GetLength(0); i++)
            {
                string f = Path.Combine(app, pdfs[i, 1]);
                links.Add(new string[] { pdfs[i, 0], File.Exists(f) ? f : "" });
            }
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
                    l.Click += delegate { Open(url); };
                }
            }

            // news bar (the bar itself is drawn by ArtPanel)
            Label tag = L(p, "NEWS", MenuW + 30 + 12, NewsY + 6, 13f, NewsTag, false);
            Label news = L(p, "The news feed will appear here once the launcher reads it from GitHub.", MenuW + 30 + 84, NewsY + 9, 10.5f, Color.White, false);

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
            string mcc = Checks.FindMcc();
            mccStatus.Text = mcc == null ? "MCC not found on this PC" : "MCC found, SPV3 not installed";
            if (mccInfo != null) mccInfo.Text = mcc == null ? "MCC was not found on this PC." : mcc;
            pages["Home"].Invalidate();
        }

        // ---- Settings: three columns, as in the old loader
        readonly Dictionary<string, CheckBox> optionChecks = new Dictionary<string, CheckBox>();
        readonly Dictionary<string, ComboBox> optionCombos = new Dictionary<string, ComboBox>();
        readonly List<Button> presetButtons = new List<Button>();
        Dictionary<string, string> settingsSnapshot;
        Label presetNote;
        bool loadingPreset;

        void BuildSettings()
        {
            Panel p = Page("Settings");
            int top = 26, x1 = 56, x2 = 56 + ColW + ColGap, x3 = 56 + 2 * (ColW + ColGap), r = 31;

            // General
            Heading(p, "General Settings", x1, top);
            int y = top + 48;
            List<string> res = new List<string>(); res.Add("Native");
            foreach (Size s in Display.Modes()) res.Add(s.Width + " x " + s.Height);
            resolutionBox = DRow(p, "Resolution", x1, y, 140, res.ToArray(), "resolution"); y += r;
            resolutionBox.SelectedIndexChanged += delegate { UpdateFov(); };
            DRow(p, "Frame Rate", x1, y, 140, new string[] { "60 FPS", "90 FPS (VR)", "V-Sync", "30 FPS" }, "frame_rate"); y += r;
            ComboBox mode = DRow(p, "Display Mode", x1, y, 140, new string[] { "Full Screen", "Windowed", "Borderless" }, "display_mode"); y += r;
            mode.SelectedIndexChanged += delegate { resolutionBox.Enabled = set.Get("display_mode") != "Borderless"; UpdateFov(); };
            resolutionBox.Enabled = set.Get("display_mode") != "Borderless";
            fovAuto = C(p, "Automatic Field of View", x1, y, "fov_auto"); y += r;
            fovAuto.CheckedChanged += delegate { UpdateFov(); };
            L(p, "Field of View", x1, y + 4, 10f, PageInk, false).Font = RowFont;
            fovBox = new NumericUpDown(); fovBox.SetBounds(x1 + ColW - 74, y, 70, 28); fovBox.Minimum = 40; fovBox.Maximum = 120; fovBox.DecimalPlaces = 0;
            fovBox.BackColor = Color.White; fovBox.ForeColor = PageInk; fovBox.Font = RowFont; fovBox.BorderStyle = BorderStyle.FixedSingle;
            decimal fv; fovBox.Value = decimal.TryParse(set.Get("fov"), out fv) && fv >= 40 && fv <= 120 ? fv : 70;
            fovBox.ValueChanged += delegate { set.Set("fov", fovBox.Value.ToString("0")); UpdateFov(); };
            p.Controls.Add(fovBox); y += r;
            fovLabel = L(p, "", x1, y, 8.5f, PageMuted, false); y += 26;
            Rule(p, x1, y + 4); y += 14;
            C(p, "High-Performance GPU", x1, y, "gpu_high"); y += r;
            C(p, "SPV3 Controller Layout", x1, y, "pad_layout"); y += 26;
            Label view = L(p, "Set on every launch; untick to keep your own.  View layout", x1, y, 8.5f, PageMuted, false);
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
            Opt(C(p, "Frame Interpolation", x3, y, "interpolation"), "interpolation"); y += r;
            Opt(C(p, "Anisotropic Filtering", x3, y, "anisotropic"), "anisotropic"); y += r;
            Rule(p, x3, y + 6); y += 18;
            C(p, "Cinematic Bars", x3, y, "cinema_bars"); y += r;
            Para(p, "Saves and settings are kept in the \"profile\" folder beside this program, not in Documents.", x3, y + 16, ColW, 40, PageMuted).Font = new Font("Segoe UI", 8.5f);

            Panel bar = BottomBar(p);
            BarButton(bar, "Save", 56).Click += delegate { SaveSettings(); Show("Home"); };
            BarButton(bar, "Cancel", 56 + 152).Click += delegate { CancelSettings(); };
            L(bar, "Version " + Version, 56 + 2 * 152 + 24, BarH / 2 - 9, 9.5f, BarMuted, false);
            BarButton(bar, "Advanced", 1120 - 56 - 150).Click += delegate { ShowAdvanced(); };

            UpdateFov();
            ShowPreset();
        }
        void CancelSettings()
        {
            if (settingsSnapshot != null) set.Restore(settingsSnapshot);
            Panel old = pages["Settings"];
            Controls.Remove(old); old.Dispose();
            optionChecks.Clear(); optionCombos.Clear(); presetButtons.Clear();
            BuildSettings();
            Show("Home");
        }
        // developer options and the test report
        void ShowAdvanced()
        {
            using (Form f = new Form())
            {
                f.Text = "SPV3.4 - Advanced"; f.Icon = Icon; f.ClientSize = new Size(ColW + 80, 330);
                f.FormBorderStyle = FormBorderStyle.FixedDialog; f.MaximizeBox = false; f.MinimizeBox = false;
                f.StartPosition = FormStartPosition.CenterParent; f.BackColor = PageColor; f.Font = Font;
                Heading(f, "Advanced", 40, 16);
                int y = 62;
                C(f, "Play the Intro Video", 40, y, "attract"); y += 31;
                C(f, "Developer Console (~ key)", 40, y, "console"); y += 31;
                C(f, "Developer Mode", 40, y, "devmode"); y += 44;
                Button rep = B(f, "Write Test Report", 40, y, ColW, 34, false); y += 40;
                rep.Click += delegate { string file = WriteReport("Written on request (no game run)."); Open(file); };
                Button folder = B(f, "Open the SPV3 Folder", 40, y, ColW, 34, false); y += 50;
                folder.Click += delegate { Open(app); };
                Button ok = B(f, "Close", 40 + ColW - 110, y, 110, 34, false); ok.DialogResult = DialogResult.OK; f.AcceptButton = ok; f.CancelButton = ok;
                f.ShowDialog(this);
            }
        }
        void ShowControllerLayout()
        {
            Image img = Res("controller.png");
            using (Form f = new Form())
            {
                f.Text = "SPV3.4 - SPV3 controller layout"; f.Icon = Icon; f.ClientSize = new Size(820, 640);
                f.FormBorderStyle = FormBorderStyle.FixedDialog; f.MaximizeBox = false; f.MinimizeBox = false;
                f.StartPosition = FormStartPosition.CenterParent; f.BackColor = Color.White; f.Font = Font;
                if (img != null)
                {
                    PictureBox pb = new PictureBox(); pb.Image = img; pb.SizeMode = PictureBoxSizeMode.Zoom; pb.SetBounds(232, 120, 360, 276); f.Controls.Add(pb);
                }
                string[,] left = { { "Fire", "Right trigger" }, { "Throw grenade", "Left bumper" }, { "Melee", "Right bumper" }, { "Flashlight", "Left trigger" }, { "Zoom", "Right stick click" }, { "Crouch", "Left stick click" } };
                string[,] right = { { "Jump", "A" }, { "Switch grenade", "B" }, { "Action", "X" }, { "Switch weapon", "Y" }, { "Reload", "D-pad up" }, { "Move / look", "Left / right stick" } };
                for (int i = 0; i < left.GetLength(0); i++)
                {
                    L(f, left[i, 0], 24, 110 + i * 50, 10.5f, PageInk, true);
                    L(f, left[i, 1], 24, 132 + i * 50, 9f, PageMuted, false);
                    L(f, right[i, 0], 620, 110 + i * 50, 10.5f, PageInk, true);
                    L(f, right[i, 1], 620, 132 + i * 50, 9f, PageMuted, false);
                }
                Label t = L(f, "SPV3 controller layout", 24, 24, 15f, PageHead, true);
                Para(f, "Set on every launch while \"SPV3 Controller Layout\" is ticked. Only one controller can be in the profile: the first one connected is used.", 24, 60, 770, 40, PageMuted);
                Button ok = B(f, "Close", 820 - 24 - 110, 640 - 24 - 34, 110, 34, false); ok.DialogResult = DialogResult.OK; f.AcceptButton = ok; f.CancelButton = ok;
                f.ShowDialog(this);
            }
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

        Size ChosenResolution()
        {
            if (set.Get("display_mode") == "Borderless") return Display.Native();   // borderless always fills the screen
            string r = Convert.ToString(resolutionBox == null ? set.Get("resolution") : resolutionBox.SelectedItem);
            Match m = Regex.Match(r ?? "", @"^(\d+) x (\d+)$");
            if (m.Success) return new Size(int.Parse(m.Groups[1].Value), int.Parse(m.Groups[2].Value));
            return Display.Native();
        }
        double ChosenFov()
        {
            Size s = ChosenResolution();
            if (set.On("fov_auto")) return Game.CalculateFov(s.Width, s.Height);
            double f; return double.TryParse(set.Get("fov"), out f) ? f : 70;
        }
        void UpdateFov()
        {
            if (fovLabel == null) return;
            Size s = ChosenResolution();
            fovBox.Enabled = !fovAuto.Checked;
            fovLabel.Text = "Calculated: " + Game.CalculateFov(s.Width, s.Height).ToString("0.00") + "\u00B0 for " + s.Width + " x " + s.Height;
        }
        void SaveSettings()
        {
            try { set.Save(); Game.WriteInitc(app, set, Resume.Lines(app, ProfileDir)); }
            catch (Exception e) { MessageBox.Show("Settings could not be saved: " + e.Message, "SPV3.4"); }
        }

        // ---- MCC (not wired in this build)
        Label mccInfo;
        void BuildMcc()
        {
            Panel p = Page("Install to MCC");
            int x1 = 56, x2 = 56 + ColW + ColGap;
            Heading(p, "Install to MCC", x1, 26);
            Para(p, "Not part of this test build. This page will add SPV3 to Halo: The Master Chief Collection, then become MCC Settings.", x1, 80, ColW, 64, PageInk).Font = RowFont;
            L(p, "MCC folder", x1, 156, 10f, PageInk, true);
            string mcc = Checks.FindMcc();
            mccInfo = Para(p, mcc == null ? "MCC was not found on this PC." : mcc, x1, 180, ColW, 44, PageMuted);
            Heading(p, "What Gets Installed", x2, 26);
            string[] what = { "SPV3 game files", "SPV3 in the Campaigns menu", "SPV3 maps from the Steam Workshop" };
            for (int i = 0; i < what.Length; i++) { L(p, what[i], x2, 80 + i * 38, 10f, PageInk, false).Font = RowFont; L(p, "Not installed", x2 + ColW - 90, 80 + i * 38, 10f, PageMuted, false); Rule(p, x2, 108 + i * 38); }
            Panel bar = BottomBar(p);
            Button install = BarButton(bar, "Install", 56); install.Enabled = false;
            BarButton(bar, "Back", 56 + 152).Click += delegate { Show("Home"); };
            L(bar, "Version " + Version, 56 + 2 * 152 + 24, BarH / 2 - 9, 9.5f, BarMuted, false);
        }

        // ---- Community
        void BuildCommunity()
        {
            Panel p = Page("Community");
            int x1 = 56, x2 = 56 + ColW + ColGap, x3 = 56 + 2 * (ColW + ColGap);
            Heading(p, "SPV3", x1, 26);
            int y = LinkList(p, x1, 74, new string[] { "Subreddit|reddit.com/r/halospv3|https://www.reddit.com/r/halospv3", "Discord|link not set yet|", "Wikia|link not set yet|", "Twitter|link not set yet|" });
            Heading(p, "Documents", x1, y + 20);
            List<string> docs = new List<string>();
            string[,] pdfs = { { "Readme", "readme.pdf" }, { "Changelog", "changelog.pdf" }, { "Credits", "credits.pdf" }, { "SPV3.3 Credits", "SPV3.3 Credits.pdf" } };
            for (int i = 0; i < pdfs.GetLength(0); i++)
            {
                string f = Path.Combine(app, pdfs[i, 1]);
                docs.Add(pdfs[i, 0] + "|" + (File.Exists(f) ? pdfs[i, 1] : "not found") + "|" + (File.Exists(f) ? f : ""));
            }
            LinkList(p, x1, y + 68, docs.ToArray());
            Heading(p, "Halo Legacies", x2, 26);
            LinkList(p, x2, 74, new string[] { "Blog|halo-legacies.blogspot.com|https://halo-legacies.blogspot.com", "Instagram|link not set yet|", "Bluesky|link not set yet|", "Threads|link not set yet|", "TikTok|link not set yet|" });
            Heading(p, "Associated Projects", x3, 26);
            y = LinkList(p, x3, 74, new string[] { "SOI7's MCC projects|names and links not set yet|" });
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
                        l.Click += delegate { Open(url); };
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
            Size want = ChosenResolution(), screen = Display.Native();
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
                SetEnhancedAudio(set.On("eax_audio"));
                File.WriteAllText(Path.Combine(ProfileDir, @"OpenSauce\OS_Settings.User.xml"), Game.OpenSauceXml(set, ChosenFov(), app), new UTF8Encoding(false));
                Game.ApplyGpuPreference(Exe, set.On("gpu_high"));

                Size s = ChosenResolution();
                StringBuilder a = new StringBuilder();
                if (set.On("console")) a.Append("-console ");
                if (set.On("devmode")) a.Append("-devmode ");
                if (windowed || borderless) a.Append("-window ");
                a.Append("-vidmode " + s.Width + "," + s.Height + " ");
                a.Append("-path \"" + ProfileDir + "\" ");

                docsBefore = Directory.Exists(Checks.DocumentsHalo());
                programDataBefore = Directory.Exists(Checks.ProgramDataOs());
                started = DateTime.Now;
                ProcessStartInfo psi = new ProcessStartInfo();
                psi.FileName = Exe; psi.WorkingDirectory = app; psi.Arguments = a.ToString().Trim(); psi.UseShellExecute = false;
                if (borderless) psi.EnvironmentVariables["SPV3_BORDERLESS"] = "1";
                Process proc = Process.Start(psi);
                lastArgs = psi.Arguments;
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
                    if (dir.Length > 0 && File.Exists(Path.Combine(dir, "blam.sav"))) { profileNote = "profile: " + Path.GetFileName(dir) + AddControls(Path.Combine(dir, "blam.sav")); return; }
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
                profileNote = "profile: " + Path.GetFileName(chosen) + " (set as the game's profile by the launcher)" + AddControls(Path.Combine(chosen, "blam.sav"));
            }
            catch (Exception e) { profileNote = "profile could not be set up: " + e.Message; }
        }
        string profileNote = "profile: not checked yet";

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
                if (!set.On("pad_layout"))
                {
                    PadLayout.FixChecksum(b);
                    File.WriteAllBytes(sav, b);
                    return msg + ", controller layout: setting off, controllers left as they are";
                }
                string before = PadLayout.Describe(b);
                List<string> notes = new List<string>();
                List<PadDevice> pads = Pads.Connected(notes);
                PadDevice use = pads.Count > 0 ? pads[0] : null;
                PadLayout.Apply(b, use);
                File.WriteAllBytes(sav, b);
                msg += ", controllers plugged in: " + pads.Count + ", before: " + before + ", now: " + PadLayout.Describe(b)
                    + (use != null ? " with the SPV3 layout" : "");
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
            r.AppendLine();
            r.AppendLine("== This PC");
            r.AppendLine("Windows: " + Environment.OSVersion.VersionString + (Environment.Is64BitOperatingSystem ? " (64-bit)" : " (32-bit)"));
            r.AppendLine(".NET Framework: " + Checks.DotNet());
            r.AppendLine("Graphics: " + Checks.Gpus());
            Size n = Display.Native();
            r.AppendLine("Screen: " + n.Width + " x " + n.Height);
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
            File.WriteAllText(outPath, r.ToString());
            return outPath;
        }
    }
}
