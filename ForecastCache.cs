using System;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Threading;

partial class MetroApps
{
    static int SelectedCity()
    {
        try {
            string saved = File.ReadAllText(Local("city.txt")).Trim();
            var aliases = new[] { "Tokyo", "Osaka", "Sapporo", "Nagoya", "Fukuoka", "Naha",
                                  "東京", "大阪", "札幌", "名古屋", "福岡", "那覇" };
            return Math.Max(0, Array.IndexOf(aliases, saved)) % cities.Length;
        }
        catch (IOException) { return 0; }
        catch (UnauthorizedAccessException) { return 0; }
    }

    static string ForecastPath(int id) => Local("forecast-" + cities[id] + ".txt");

    static string[] ForecastRows(string data, int id)
    {
        if (string.IsNullOrWhiteSpace(data) || data.Length > 8192) throw new InvalidDataException();
        var rows = data.Replace("\r", "").Split(new[] { '\n' }, StringSplitOptions.RemoveEmptyEntries);
        if (rows.Length != 9) throw new InvalidDataException();
        var header = rows[0].Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
        if (header.Length != 3 || header[0] != cities[id] || !header[1].EndsWith("°") ||
            !rows[1].Contains("JST")) throw new InvalidDataException();
        for (int i = 2; i < rows.Length; i++)
        {
            var day = rows[i].Split(new[] { "       " }, StringSplitOptions.None);
            if (day.Length != 3 || day.Any(string.IsNullOrWhiteSpace) ||
                !DateTime.TryParseExact(day[0], "yyyy-MM-dd", CultureInfo.InvariantCulture, DateTimeStyles.None, out _))
                throw new InvalidDataException();
        }
        return rows;
    }

    static string CachedForecast(int id)
    {
        foreach (var path in new[] { ForecastPath(id), Local("weather.txt") })
        {
            try
            {
                var file = new FileInfo(path);
                if (!file.Exists || file.Length > 16384) continue;
                string data = File.ReadAllText(path);
                ForecastRows(data, id);
                return data;
            }
            catch (InvalidDataException) { }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
        return null;
    }

    // Serialize only the short commit, never the network request.
    static void CommitForecast(Action write)
    {
        using (var guard = new Mutex(false, @"Local\MetroStart81.Forecast"))
        {
            try { if (!guard.WaitOne(350)) throw new IOException(Tr("Saving weather data.", "天気の保存中です。")); }
            catch (AbandonedMutexException) { }
            try { write(); }
            finally { guard.ReleaseMutex(); }
        }
    }

    static void SelectCity(int id)
    {
        CommitForecast(() =>
        {
            int previous = SelectedCity();
            var old = CachedForecast(previous);
            if (old != null && previous != id) Save(ForecastPath(previous), old);
            var next = CachedForecast(id);
            Save(Local("city.txt"), cities[id]);
            if (next == null) File.Delete(Local("weather.txt"));
            else Save(Local("weather.txt"), next);
        });
    }

    static void StoreForecast(int id, string data)
    {
        ForecastRows(data, id);
        CommitForecast(() =>
        {
            Save(ForecastPath(id), data);
            if (id == SelectedCity()) Save(Local("weather.txt"), data);
        });
    }

    static int CheckForecastView()
    {
        root = Path.Combine(Path.GetTempPath(), "MetroForecast-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        string data = Weather(0).GetAwaiter().GetResult();
        StoreForecast(0, data);
        var window = new MetroApps("weather");
        window.ShowData(CachedForecast(0));
        window.surface.Measure(new System.Windows.Size(1280, 720));
        window.surface.Arrange(new System.Windows.Rect(0, 0, 1280, 720));
        window.surface.UpdateLayout();
        if (window.body.Children.Count == 0) return 8;
        window.Snapshot("forecast-test");
        window.Close();
        Console.WriteLine("Live response, saved cache and offscreen WPF layout OK");
        return 0;
    }
    static int CheckForecast()
    {
        root = Path.Combine(Path.GetTempPath(), "MetroWeather-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(root);
        string Sample(int id) => cities[id] + Tr("  10°  Sunny\n2026-01-01  10:00 JST\n", "  10°  晴れ\n2026-01-01  10:00 JST\n") +
            string.Join("\n", Enumerable.Range(1, 7).Select(i => "2026-01-0" + i + Tr("       Sunny       10° / 4°", "       晴れ       10° / 4°")));
        Save(Local("weather.txt"), Sample(0));
        if (CachedForecast(0) != Sample(0) || CachedForecast(1) != null) return 1;
        SelectCity(1);
        if (File.Exists(Local("weather.txt"))) return 2;
        StoreForecast(1, Sample(1));
        StoreForecast(0, Sample(0));
        if (File.ReadAllText(Local("weather.txt")) != Sample(1)) return 3;
        Save(ForecastPath(1), Tr("Osaka", "大阪"));
        if (CachedForecast(1) != Sample(1)) return 4;
        try { StoreForecast(1, Tr("Osaka\n", "大阪\n")); return 5; } catch (InvalidDataException) { }
        if (File.ReadAllText(Local("weather.txt")) != Sample(1)) return 6;
        SelectCity(0);
        if (File.ReadAllText(Local("weather.txt")) != Sample(0)) return 7;
        Console.WriteLine("Legacy cache, city switch, late response, damaged cache and offline restore OK");
        return 0;
    }
}
