using System;
using System.Linq;
using System.IO;
using System.Net;
using System.Net.Http;
using System.Threading;
using System.Threading.Tasks;
using System.Text.RegularExpressions;
using System.Windows.Media.Imaging;
using System.Windows.Media;

partial class MetroApps
{
    static readonly HttpClient pictures = new HttpClient(new HttpClientHandler { AllowAutoRedirect = false, UseCookies = false })
    {
        Timeout = TimeSpan.FromSeconds(6),
        MaxResponseContentBufferSize = 3000000
    };
    static readonly SemaphoreSlim fetchSlots = new SemaphoreSlim(4);
    static string PictureKey(string url)
    {
        var id = Regex.Match(url, @"^https://news\.yahoo\.co\.jp/pickup/([0-9]{5,14})(?:\?|$)");
        return id.Success ? "article-" + id.Groups[1].Value + ".jpg" : null;
    }
    static async Task CachePhoto(string url)
    {
        string key = PictureKey(url);
        if (key == null || File.Exists(Local(key))) return;
        await fetchSlots.WaitAsync().ConfigureAwait(false);
        string tmp = Local(Guid.NewGuid().ToString("N") + ".part");
        try
        {
            string html = await pictures.GetStringAsync(url).ConfigureAwait(false);
            var match = Regex.Match(html, "<meta[^>]*property=[\"']og:image[\"'][^>]*content=[\"']([^\"']+)", RegexOptions.IgnoreCase, TimeSpan.FromSeconds(1));
            Uri uri;
            if (!match.Success || !Uri.TryCreate(WebUtility.HtmlDecode(match.Groups[1].Value), UriKind.Absolute, out uri) ||
               uri.Scheme != "https" || uri.Host != "news-pctr.c.yimg.jp" || !uri.IsDefaultPort || !uri.AbsolutePath.StartsWith("/t/")) return;
            byte[] bytes = await pictures.GetByteArrayAsync(uri).ConfigureAwait(false);
            using (var input = new MemoryStream(bytes))
            {
                var frame = BitmapFrame.Create(input, BitmapCreateOptions.DelayCreation, BitmapCacheOption.None);
                if (frame.PixelWidth < 110 || frame.PixelHeight < 70 || (long)frame.PixelWidth * frame.PixelHeight > 24000000) return;
                input.Position = 0;
                var pic = new BitmapImage(); pic.BeginInit(); pic.StreamSource = input; pic.CacheOption = BitmapCacheOption.OnLoad;
                pic.DecodePixelWidth = Math.Min(800, frame.PixelWidth); pic.EndInit(); pic.Freeze();
                var encoder = new JpegBitmapEncoder { QualityLevel = 88 }; encoder.Frames.Add(BitmapFrame.Create(pic));
                using (var file = File.Create(tmp)) encoder.Save(file);
                File.Move(tmp, Local(key));
            }
        }
        catch (Exception e) { Console.WriteLine("Article image: " + e.GetType().Name); }
        finally { fetchSlots.Release(); try { if (File.Exists(tmp)) File.Delete(tmp); } catch (IOException) { } }
    }
    static ImageBrush ArticleImage(string url)
    {
        var key = PictureKey(url); if (key == null || !File.Exists(Local(key))) return null;
        try
        {
            var pic = new BitmapImage(); pic.BeginInit(); pic.CacheOption = BitmapCacheOption.OnLoad; pic.UriSource = new Uri(Local(key)); pic.EndInit(); pic.Freeze();
            return new ImageBrush(pic) { Stretch = Stretch.UniformToFill };
        }
        catch (Exception) { return null; }
    }
    static async Task FillPictures(string news)
    {
        await Task.WhenAll(news.Split('\n').Select(x => CachePhoto(x.Split('\t').Last()))).ConfigureAwait(false);
        try
        {
            foreach (string path in Directory.EnumerateFiles(root, "article-*.jpg"))
                if (File.GetLastWriteTimeUtc(path) < DateTime.UtcNow.AddDays(-3)) File.Delete(path);
        }
        catch (IOException) { }
        catch (UnauthorizedAccessException) { }
    }
}
