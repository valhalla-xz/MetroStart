using System;
using System.IO;
using System.Linq;
using System.Net;
using System.Text;
using System.Windows;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Web.Script.Serialization;
using System.Xml;
using System.Xml.Linq;
using System.Threading.Tasks;
using System.Collections.Generic;
using Microsoft.Win32;

partial class MetroApps : Window
{
    static class AppLanguage {
        internal static readonly bool Japanese = Read();
        static bool Read() {
            var value = Registry.GetValue(@"HKEY_CURRENT_USER\Software\valhalla-xz\MetroStart", "Language", 0);
            return Equals(value, 2) || (!Equals(value, 1) && System.Globalization.CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "ja");
        }
    }
    static string Tr(string en, string ja) => AppLanguage.Japanese ? ja : en;
    static string root = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "MetroStart");
    static string Local(string name) { return Path.Combine(root, name); }
    static readonly string[] cities = { Tr("Tokyo", "東京"), Tr("Osaka", "大阪"), Tr("Sapporo", "札幌"), Tr("Nagoya", "名古屋"), Tr("Fukuoka", "福岡"), Tr("Naha", "那覇") };
    static readonly string[] coords = { "35.68,139.76", "34.69,135.50", "43.06,141.35", "35.18,136.91", "33.59,130.40", "26.21,127.68" };
    static readonly string[] conditions = { Tr("Clear", "快晴"), Tr("Sunny", "晴れ"), Tr("Partly-cloudy", "晴れ時々曇り"), Tr("Cloudy", "曇り") };
    static string Condition(int c) { return c < 4 && c >= 0 ? conditions[c] : c >= 95 ? Tr("Thunderstorms", "雷雨") : c >= 85 ? Tr("Snow", "雪") : c >= 80 ? Tr("Showers", "にわか雨") : c >= 71 ? Tr("Snow", "雪") : c >= 51 ? Tr("Rain", "雨") : Tr("Fog", "霧"); }
    static void Save(string path, string value)
    {
        string tmp = path + Guid.NewGuid().ToString("N");
        File.WriteAllText(tmp, value, new UTF8Encoding(false));
        if (File.Exists(path)) File.Replace(tmp, path, null); else File.Move(tmp, path);
    }
    static async Task<string> Fetch(string url)
    {
        using (var client = new System.Net.Http.HttpClient())
        {
            client.Timeout = TimeSpan.FromSeconds(12); client.MaxResponseContentBufferSize = 2000000;
            return Encoding.UTF8.GetString(await client.GetByteArrayAsync(url));
        }
    }
    static async Task<string> Weather(int i)
    {
        var c = coords[i].Split(',');
        string json = await Fetch("https://api.open-meteo.com/v1/forecast?latitude=" + c[0] + "&longitude=" + c[1] + "&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min,weather_code&timezone=Asia%2FTokyo");
        var data = (Dictionary<string, object>)new JavaScriptSerializer().DeserializeObject(json);
        var now = (Dictionary<string, object>)data["current"];
        var days = (Dictionary<string, object>)data["daily"];
        var text = new StringBuilder();
        text.AppendLine(cities[i] + "  " + now["temperature_2m"] + "°  " + Condition(Convert.ToInt32(now["weather_code"])));
        text.AppendLine(now["time"].ToString().Replace("T", "  ") + " JST     Open-Meteo");
        for (int j = 0; j < 7; j++) text.AppendLine(((object[])days["time"])[j] + "       " + Condition(Convert.ToInt32(((object[])days["weather_code"])[j])) + "       " + ((object[])days["temperature_2m_max"])[j] + "° / " + ((object[])days["temperature_2m_min"])[j] + "°");
        return text.ToString();
    }
    static async Task<string> News(string section = "top-picks")
    {
        string xml = await Fetch("https://news.yahoo.co.jp/rss/topics/" + section + ".xml");
        using (var reader = XmlReader.Create(new StringReader(xml), new XmlReaderSettings { DtdProcessing = DtdProcessing.Prohibit, XmlResolver = null }))
        {
            var items = XDocument.Load(reader).Descendants("item").Select(x => new { title = (string)x.Element("title"), link = (string)x.Element("link") });
            string result = string.Join("\n", items.Where(x => !string.IsNullOrWhiteSpace(x.title) && x.link != null && x.link.StartsWith("https://news.yahoo.co.jp/", StringComparison.OrdinalIgnoreCase)).Take(12).Select(x => x.title.Replace("\n", " ") + "\t" + x.link));
            if (result.Length == 0) throw new InvalidDataException();
            await FillPictures(result);
            return result;
        }
    }
    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool SetWindowPos(IntPtr hwnd, IntPtr after, int x, int y, int width, int height, int flags);
    [STAThread]
    static int Main(string[] args)
    {
        System.Globalization.CultureInfo.DefaultThreadCurrentCulture = new System.Globalization.CultureInfo(Tr("en-US", "ja-JP"));
        ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
        Directory.CreateDirectory(root);
        if (args.Length == 0) return 1;
        if (args[0] == "weather-test" || args[0] == "forecast-view")
        {
            try { return args[0] == "weather-test" ? CheckForecast() : CheckForecastView(); }
            catch (Exception e) { Console.WriteLine(e.GetType().Name + " " + e.Message); return 9; }
        }
        if (args[0] == "mail-test")
        {
            root = Path.Combine(Path.GetTempPath(), "MetroMail-" + Guid.NewGuid().ToString("N")); Directory.CreateDirectory(root);
            try { return VerifyMail().GetAwaiter().GetResult(); } catch (Exception ex) { Console.WriteLine(ex); return 9; }
        }
        if (args[0] == "verify")
        {
            root = Path.Combine(Path.GetTempPath(), "MetroApps-" + Guid.NewGuid().ToString("N")); Directory.CreateDirectory(root);
            var app = new Application { ShutdownMode = ShutdownMode.OnExplicitShutdown };
            app.Startup += async delegate
            {
                try { int rc = await VerifyApps(); app.Shutdown(rc); }
                catch (Exception ex) { Console.WriteLine(ex.Message); app.Shutdown(5); }
            };
            return app.Run();
        }
        if (args[0] == "refresh")
        {
            try
            {
                if (args.Contains("mail")) using (var timeout = new System.Threading.CancellationTokenSource(45000)) SyncTile(timeout.Token).GetAwaiter().GetResult();
                if (args.Contains("weather"))
                {
                    int idx = SelectedCity();
                    StoreForecast(idx, Weather(idx).GetAwaiter().GetResult());
                }
                if (args.Contains("news")) Save(Local("news.txt"), News().GetAwaiter().GetResult());
                return 0;
            }
            catch { return 2; }
        }
        if (args[0] == "test")
        {
            try { Console.WriteLine(Weather(0).GetAwaiter().GetResult().Split('\n').Length); Console.WriteLine(News().GetAwaiter().GetResult().Split('\n').Length); return 0; }
            catch (Exception e) { Console.WriteLine(e.Message); return 2; }
        }
        try
        {
            if (args.Contains("/roundtrip"))
            {
                root = Path.Combine(Path.GetTempPath(), "MetroRound-" + Guid.NewGuid().ToString("N"));
                Directory.CreateDirectory(root);
            }
            var app = new Application();
            app.Startup += delegate
            {
                var window = new MetroApps(args[0]);
                if (args.Length > 1 && args[1].StartsWith("MetroReady")) window.ContentRendered += delegate { Signal(args[1]); };
                if (args.Contains("/roundtrip")) window.ContentRendered += async delegate
                {
                    await Task.Delay(1350);
                    var source = PresentationSource.FromVisual(window);
                    if (source != null) window.RaiseEvent(new System.Windows.Input.KeyEventArgs(System.Windows.Input.Keyboard.PrimaryDevice, source, Environment.TickCount, System.Windows.Input.Key.Escape) { RoutedEvent = System.Windows.Input.Keyboard.PreviewKeyDownEvent });
                };
                if (args.Contains("/probe")) window.ContentRendered += async delegate
                {
                    for (int i = 0; i < 120 && window.busy; i++) await Task.Delay(200);
                    Console.WriteLine(args[0] + " ready=" + window.ready + " ui=" + window.Dispatcher.CheckAccess());
                    app.Shutdown(window.ready ? 0 : 8);
                };
                int b = Array.IndexOf(args, "/bounds");
                if (b >= 0 && args.Length > b + 4)
                {
                    var coords = args.Skip(b + 1).Take(4).Select(int.Parse).ToArray();
                    window.WindowState = WindowState.Normal;
                    window.SourceInitialized += delegate
                    {
                        SetWindowPos(new System.Windows.Interop.WindowInteropHelper(window).Handle, IntPtr.Zero, coords[0], coords[1], coords[2], coords[3], 0);
                    };
                }
                window.Show();
            };
            return app.Run();
        }
        catch (Exception e) { MessageBox.Show(e.Message, "MetroApps"); return 1; }
    }
}








