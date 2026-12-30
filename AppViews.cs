
using System;
using System.IO;
using System.Linq;
using System.Windows;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Imaging;
using System.Windows.Controls;
using System.Windows.Controls.Primitives;
using System.Web.Script.Serialization;
using System.Threading.Tasks;
using Microsoft.Win32;

partial class MetroApps
{
    readonly Grid surface = new Grid(), body = new Grid();
    readonly TextBlock status = Label("", 14);
    readonly StackPanel bar = Row();
    Brush accent;
    string kind;
    int city, generation, category;
    static readonly string[] sections = { Tr("Top", "主要"), Tr("Japan", "国内"), Tr("World", "国際"), Tr("Business", "経済"), "IT", Tr("Sports", "スポーツ") };
    static readonly string[] feeds = { "top-picks", "domestic", "world", "business", "it", "sports" };
    bool busy, ready;
    DateTime selected = DateTime.Today;
    TextBox note, to, subject, message;
    Button saveButton;
    ScrollViewer panorama;
    static Brush B(string value) { return (Brush)new BrushConverter().ConvertFromString(value); }
    static StackPanel Row() { return new StackPanel { Orientation = Orientation.Horizontal }; }
    static TextBlock Label(string text, double size, string color = "#252525")
    {
        return new TextBlock { Text = text, Foreground = B(color), FontFamily = new FontFamily("Segoe UI Light, Yu Gothic UI Light"), FontWeight = FontWeights.Light, FontSize = size, TextWrapping = TextWrapping.Wrap, VerticalAlignment = VerticalAlignment.Center };
    }
    static Grid Layout(string columns, string rows)
    {
        var g = new Grid();
        Func<string, GridLength> length = s => s == "*" ? new GridLength(1, GridUnitType.Star) : s == "a" ? GridLength.Auto : new GridLength(int.Parse(s));
        foreach (string s in columns.Split(' ')) g.ColumnDefinitions.Add(new ColumnDefinition { Width = length(s) });
        foreach (string s in rows.Split(' ')) g.RowDefinitions.Add(new RowDefinition { Height = length(s) });
        return g;
    }
    static T Put<T>(Panel p, T child, int col = 0, int row = 0) where T : FrameworkElement
    {
        Grid.SetColumn(child, col); Grid.SetRow(child, row); p.Children.Add(child); return child;
    }
    static T Pad<T>(T child, double left, double top = 0, double right = 0, double bottom = 0) where T : FrameworkElement
    {
        child.Margin = new Thickness(left, top, right, bottom); return child;
    }
    Button Btn(Panel panel, object text, Action action, int col = 0, int row = 0)
    {
        var b = new Button { Content = text, FontSize = 17, Background = Brushes.Transparent, BorderThickness = new Thickness(0), Foreground = Brushes.White, HorizontalContentAlignment = HorizontalAlignment.Stretch, VerticalContentAlignment = VerticalAlignment.Stretch, Cursor = Cursors.Hand };
        var template = new ControlTemplate(typeof(Button));
        var edge = new FrameworkElementFactory(typeof(Border)); edge.SetValue(Border.BackgroundProperty, new TemplateBindingExtension(Button.BackgroundProperty));
        var content = new FrameworkElementFactory(typeof(ContentPresenter)); edge.AppendChild(content); template.VisualTree = edge;
        b.Template = template;
        b.GotKeyboardFocus += delegate { b.Opacity = .82; }; b.LostKeyboardFocus += delegate { b.Opacity = 1; };
        b.MouseEnter += delegate { b.Opacity = .76; }; b.MouseLeave += delegate { b.Opacity = 1; };
        b.PreviewMouseLeftButtonDown += delegate { b.RenderTransformOrigin = new Point(.5, .5); b.RenderTransform = new ScaleTransform(.97, .97); };
        b.LostMouseCapture += delegate { b.RenderTransform = Transform.Identity; };
        b.Click += delegate { try { action(); } catch (Exception e) { status.Text = e.Message; } };
        return Put(panel, b, col, row);
    }
    Button Command(Panel panel, string icon, string caption, Action action, string color = "White")
    {
        var stack = new StackPanel { VerticalAlignment = VerticalAlignment.Center, HorizontalAlignment = HorizontalAlignment.Center };
        var mark = Label(icon, 21, color); mark.FontFamily = new FontFamily("Segoe MDL2 Assets");
        GlyphTypeface face;
        if (new Typeface(mark.FontFamily, FontStyles.Normal, FontWeights.Normal, FontStretches.Normal).TryGetGlyphTypeface(out face) && !face.CharacterToGlyphMap.ContainsKey(icon[0]))
        {
            mark.FontFamily = new FontFamily("Segoe UI"); mark.Text = caption.Length > 0 ? caption.Substring(0, 1) : "←";
        }
        mark.HorizontalAlignment = HorizontalAlignment.Center;
        Put(stack, new Border { Width = 42, Height = 42, Child = mark, CornerRadius = new CornerRadius(21), BorderBrush = B(color), BorderThickness = new Thickness(2), HorizontalAlignment = HorizontalAlignment.Center });
        if (caption != "") { var title = Pad(Label(caption, 13, color), 0, 3); title.HorizontalAlignment = HorizontalAlignment.Center; Put(stack, title); }
        var b = Btn(panel, stack, action); b.MinWidth = caption == "" ? 56 : 82;
        System.Windows.Automation.AutomationProperties.SetName(b, caption == "" ? icon : caption); return b;
    }
    [System.Runtime.InteropServices.DllImport("dwmapi.dll")] static extern int DwmFlush();
    [System.Runtime.InteropServices.DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int bytes);
    static void Signal(string name)
    {
        if (string.IsNullOrEmpty(name)) return;
        try { DwmFlush(); using (var ev = System.Threading.EventWaitHandle.OpenExisting(name)) ev.Set(); } catch (System.Threading.WaitHandleCannotBeOpenedException) { }
    }
    void SurfaceMotion(bool entering)
    {
        if (!SystemParameters.ClientAreaAnimation) return;
        Background = accent;
        var scale = new ScaleTransform();
        surface.RenderTransformOrigin = new Point(.5, .5);
        surface.RenderTransform = scale;
        var duration = TimeSpan.FromMilliseconds(entering ? 245 : 165);
        var ease = new CubicEase { EasingMode = entering ? EasingMode.EaseOut : EasingMode.EaseIn };
        // Cache only during the full-screen scale, then restore native text rendering.
        if (RenderCapability.Tier >= 0x10000) surface.CacheMode = new BitmapCache();
        var fade = new DoubleAnimation(entering ? 0 : 1, entering ? 1 : 0, duration) { EasingFunction = ease };
        fade.Completed += delegate { if (surface.RenderTransform == scale) surface.CacheMode = null; };
        scale.BeginAnimation(ScaleTransform.ScaleXProperty, new DoubleAnimation(entering ? .9 : 1, entering ? 1 : .91, duration) { EasingFunction = ease });
        scale.BeginAnimation(ScaleTransform.ScaleYProperty, new DoubleAnimation(entering ? .94 : 1, entering ? 1 : .94, duration) { EasingFunction = ease });
        surface.BeginAnimation(OpacityProperty, fade);
    }
    bool returning;
    async void Start()
    {
        if (returning) return;
        returning = true;
        try
        {
            SurfaceMotion(false);
            if (SystemParameters.ClientAreaAnimation) await Task.Delay(165);
            string token = "MetroBack" + Guid.NewGuid().ToString("N") + (kind == "mail" ? "6" : kind == "calendar" ? "1" : kind == "news" ? "8" : "7");
            using (var ev = new System.Threading.EventWaitHandle(false, System.Threading.EventResetMode.AutoReset, token))
            {
                System.Diagnostics.Process.Start(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "MetroStart.exe"), "/back " + token);
                if (await Task.Run(() => ev.WaitOne(8000))) Close();
                else status.Text = Tr("Could not open Start", "スタート画面を開けませんでした");
            }
        }
        catch (Exception) { status.Text = Tr("Could not open Start", "スタート画面を開けませんでした"); }
        finally { returning = false; if (IsVisible) SurfaceMotion(true); }
    }
    void Animate(FrameworkElement target, double x, double y)
    {
        if (!SystemParameters.ClientAreaAnimation) return;
        var transform = new TranslateTransform(); target.RenderTransform = transform;
        var ease = new CubicEase { EasingMode = EasingMode.EaseOut };
        transform.BeginAnimation(TranslateTransform.XProperty, new DoubleAnimation(x, 0, TimeSpan.FromMilliseconds(360)) { EasingFunction = ease });
        transform.BeginAnimation(TranslateTransform.YProperty, new DoubleAnimation(y, 0, TimeSpan.FromMilliseconds(240)) { EasingFunction = ease });
    }
    void ToggleBar()
    {
        bar.Visibility = bar.IsVisible ? Visibility.Collapsed : Visibility.Visible;
        if (bar.Visibility == Visibility.Visible) Animate(bar, 0, 90);
    }
    MetroApps(string name)
    {
        kind = name; Title = kind == "weather" ? Tr("Weather", "天気") : kind == "news" ? Tr("News", "ニュース") : kind == "mail" ? Tr("Mail", "メール") : Tr("Calendar", "カレンダー");
        accent = B(kind == "weather" ? "#006793" : kind == "news" ? "#AF183A" : kind == "mail" ? "#0072C6" : "#5736A1");
        SourceInitialized += delegate { int disable = 1; DwmSetWindowAttribute(new System.Windows.Interop.WindowInteropHelper(this).Handle, 3, ref disable, 4); };
        WindowStyle = WindowStyle.None; WindowState = WindowState.Maximized; ResizeMode = ResizeMode.NoResize;
        FontFamily = new FontFamily("Segoe UI, Yu Gothic UI");
        surface.Background = Brushes.White; Content = surface; Put(surface, body);
        SizeChanged += delegate { double scale = Math.Min(1, Math.Min(ActualWidth / 1080, ActualHeight / 640)); if (scale > 0) surface.LayoutTransform = new ScaleTransform(scale, scale); };
        status.HorizontalAlignment = HorizontalAlignment.Right; status.VerticalAlignment = VerticalAlignment.Top;
        status.Margin = new Thickness(0, 12, 28, 0); status.Foreground = kind == "weather" ? Brushes.White : Brushes.Gray; status.IsHitTestVisible = false; Put(surface, status);
        var edge = Layout("* a", "*"); edge.Height = 42; edge.VerticalAlignment = VerticalAlignment.Top; edge.Background = B("#191919"); edge.Visibility = Visibility.Collapsed;
        Put(edge, Pad(Label(Title, 16, "White"), 20)); Btn(edge, Pad(Label("×", 26, "White"), 21, 0, 21), Start, 1).Background = B("#B51628");
        Put(surface, edge);
        MouseMove += delegate (object o, MouseEventArgs e) { double y = e.GetPosition(surface).Y; if (y <= 2) edge.Visibility = Visibility.Visible; else if (y > 44) edge.Visibility = Visibility.Collapsed; };
        bar.Background = accent; bar.Height = 92; bar.VerticalAlignment = VerticalAlignment.Bottom; bar.Visibility = Visibility.Collapsed; Put(surface, bar);
        Command(bar, "\uE72B", Tr("Start", "スタート"), Start);
        Command(bar, "\uE8BB", Tr("Close", "閉じる"), Start);
        double touchY = -1;
        PreviewTouchDown += delegate (object o, TouchEventArgs e) { touchY = e.GetTouchPoint(surface).Position.Y; };
        PreviewTouchMove += delegate (object o, TouchEventArgs e) { if (touchY > surface.ActualHeight - 44 && touchY - e.GetTouchPoint(surface).Position.Y > 38) { touchY = -1; if (!bar.IsVisible) ToggleBar(); e.Handled = true; } };
        PreviewMouseLeftButtonDown += delegate (object o, MouseButtonEventArgs e) { if (bar.IsVisible && !bar.IsMouseOver) { ToggleBar(); e.Handled = true; } };
        PreviewMouseRightButtonUp += delegate (object o, MouseButtonEventArgs e) { if (!(e.OriginalSource is TextBox) && !(Mouse.DirectlyOver is TextBox) && !(Keyboard.FocusedElement is TextBox && ((TextBox)Keyboard.FocusedElement).IsMouseOver)) { ToggleBar(); e.Handled = true; } };
        PreviewKeyDown += delegate (object o, KeyEventArgs e)
        {
            if (e.Key == Key.Escape) { if (accountOverlay != null && surface.Children.Contains(accountOverlay)) { if (!mailBusy) surface.Children.Remove(accountOverlay); } else if (bar.IsVisible) ToggleBar(); else if (note != null) { note = null; Month(); } else Start(); e.Handled = true; }
            if (e.Key == Key.F10) { ToggleBar(); e.Handled = true; }
            if (Keyboard.Modifiers == ModifierKeys.Control && e.Key == Key.S && saveButton != null) { saveButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent)); e.Handled = true; }
            if (kind == "calendar" && note == null && (e.Key == Key.PageDown || e.Key == Key.PageUp)) { ChangeMonth(e.Key == Key.PageDown ? 1 : -1); e.Handled = true; }
            if (panorama != null && (e.Key == Key.Right || e.Key == Key.Left)) panorama.ScrollToHorizontalOffset(panorama.HorizontalOffset + (e.Key == Key.Right ? 350 : -350));
        };
        if (kind == "calendar") { Month(); Command(bar, "\uE787", Tr("Today", "今日"), delegate { selected = DateTime.Today; Month(); ToggleBar(); }); }
        else if (kind == "mail") Mail();
        else
        {
            if (kind == "weather") city = SelectedCity();
            Command(bar, "\uE72C", Tr("Refresh", "更新"), delegate { Reload(); ToggleBar(); });
            if (kind == "weather") for (int i = 0; i < cities.Length; i++) { int id = i; Command(bar, "\uE707", cities[i], delegate { SelectCity(id); city = id; Reload(); ToggleBar(); }); }
            if (kind == "news") for (int i = 0; i < sections.Length; i++) { int id = i; Command(bar, new[] { "\uE8FD", "\uE80F", "\uE774", "\uE9D2", "\uE7F4", "\uE768" }[i], sections[i], delegate { category = id; Reload(); ToggleBar(); }); }
            Loaded += delegate { Reload(); };
        }
        Closed += delegate { ++generation; };
        Loaded += delegate { SurfaceMotion(true); Animate(body, 56, 0); };
    }
    static TextBox Edit(string value, int size, bool multi = false)
    {
        return new TextBox { FontFamily = new FontFamily("Segoe UI, Yu Gothic UI"), FontSize = size, Text = value, AcceptsReturn = multi, TextWrapping = TextWrapping.Wrap, VerticalScrollBarVisibility = multi ? ScrollBarVisibility.Auto : ScrollBarVisibility.Hidden, BorderThickness = new Thickness(0, 0, 0, multi ? 0 : 1), BorderBrush = Brushes.LightGray, Padding = new Thickness(8, 10, 8, 8), Background = Brushes.White };
    }
    string NotePath(DateTime dt) { return Local(dt.ToString("yyyyMMdd") + ".txt"); }
    void ChangeMonth(int delta) { selected = selected.AddMonths(delta); Month(); Animate(body, delta * 85, 0); }
    void Month()
    {
        note = null; saveButton = null; body.Children.Clear();
        var page = Put(body, Layout("*", "108 32 *")); page.Margin = new Thickness(65, 12, 65, 36);
        var top = Put(page, Layout("70 * a", "*"));
        Command(top, "\uE72B", "", Start, "#56369D");
        Put(top, Pad(Label(selected.ToString(Tr("MMMM yyyy", "yyyy年 M月")), 46, "#56369D"), 15), 1);
        var nav = Put(top, Row(), 2);
        Command(nav, "\uE76B", "", delegate { ChangeMonth(-1); }, "#56369D");
        Btn(nav, Pad(Label(Tr("Today", "今日"), 20, "#56369D"), 14, 0, 14), delegate { selected = DateTime.Today; Month(); });
        Command(nav, "\uE76C", "", delegate { ChangeMonth(1); }, "#56369D");
        var week = Put(page, new UniformGrid { Columns = 7 }, 0, 1);
        foreach (string c in System.Globalization.CultureInfo.CurrentCulture.DateTimeFormat.AbbreviatedDayNames) Put(week, Pad(Label(c, 15, "#646464"), 10));
        DateTime first = new DateTime(selected.Year, selected.Month, 1);
        int count = ((int)first.DayOfWeek + DateTime.DaysInMonth(selected.Year, selected.Month) + 6) / 7 * 7;
        var days = Put(page, new UniformGrid { Columns = 7, Background = B("#DCDCDC") }, 0, 2);
        for (int i = 0; i < count; i++)
        {
            DateTime d = first.AddDays(i - (int)first.DayOfWeek);
            bool today = d == DateTime.Today;
            var cell = Layout("*", "34 *");
            Put(cell, Pad(Label(d.Day.ToString(), 21, today ? "White" : d.Month == selected.Month ? "#262626" : "#999999"), 10));
            if (File.Exists(NotePath(d)))
            {
                string line = File.ReadLines(NotePath(d)).FirstOrDefault() ?? "";
                var item = Pad(Label(line, 14, today ? "White" : "#512A94"), 9, 1, 5, 4); item.VerticalAlignment = VerticalAlignment.Top; item.MaxHeight = 45;
                Put(cell, item, 0, 1);
            }
            var b = Btn(days, cell, delegate { selected = d; OpenDay(); }); b.Margin = new Thickness(0, 0, 1, 1); b.Background = today ? accent : d.Month == selected.Month ? Brushes.White : B("#F2F2F2");
        }
    }
    void OpenDay()
    {
        Month(); string path = NotePath(selected);
        var shade = Btn(body, "", delegate { Month(); }); shade.Background = B("#62000000");
        var page = Put(body, Layout("*", "110 70 * 85")); page.Width = 460; page.HorizontalAlignment = HorizontalAlignment.Right; page.Background = Brushes.White;
        Put(page, Pad(Label(selected.ToString(Tr("dddd, MMMM d", "M月d日 dddd")), 34, "#56369D"), 32));
        Put(page, Pad(Label(Tr("Events", "予定"), 24), 34), 0, 1);
        note = Put(page, Pad(Edit(File.Exists(path) ? File.ReadAllText(path) : "", 20, true), 24, 0, 24), 0, 2);
        var actions = Put(page, Row(), 0, 3); actions.Background = accent;
        saveButton = Command(actions, "\uE74E", Tr("Save", "保存"), delegate { if (note.Text.Trim().Length == 0) File.Delete(path); else Save(path, note.Text); Month(); status.Text = Tr("Saved", "保存しました"); });
        Command(actions, "\uE711", Tr("Cancel", "キャンセル"), Month); Animate(page, 460, 0); note.Focus();
    }


    void Mail()
    {
        var page = Put(body, Layout("88 315 *", "*"));
        var folders = Put(page, new StackPanel { Background = accent });
        var list = Put(page, new StackPanel { Background = B("#F0F0F0") }, 1);
        var reader = Put(page, Layout("*", "104 61 76 * 40"), 2); reader.Margin = new Thickness(42, 12, 44, 20);
        var header = Put(reader, Layout("* a", "*")); Put(header, Label(Tr("New message", "メッセージの作成"), 32, "#0072C6"));
        var tools = Put(header, Row(), 1);
        string path = Local("draft.json"); var json = new JavaScriptSerializer();
        string[] data = File.Exists(path) ? json.Deserialize<string[]>(File.ReadAllText(path)) : new[] { "", "", "" };
        to = Put(reader, Edit(data[0], 18), 0, 1); to.ToolTip = Tr("To", "宛先");
        subject = Put(reader, Edit(data[1], 25), 0, 2); subject.ToolTip = Tr("Subject", "件名");
        message = Put(reader, Edit(data[2], 18, true), 0, 3);
        Action<TextBox, string> hint = delegate (TextBox editor, string caption)
        {
            var placeholder = Pad(Label(caption, editor.FontSize, "#898989"), 9, 0, 0, 0); placeholder.IsHitTestVisible = false;
            Put(reader, placeholder, 0, Grid.GetRow(editor));
            Action check = delegate { placeholder.Visibility = editor.Text.Length == 0 && !editor.IsKeyboardFocused ? Visibility.Visible : Visibility.Collapsed; };
            editor.TextChanged += delegate { check(); }; editor.GotKeyboardFocus += delegate { check(); }; editor.LostKeyboardFocus += delegate { check(); }; check();
        };
        hint(to, Tr("To", "宛先")); hint(subject, Tr("Add a subject", "件名を追加"));
        Put(reader, Label(Tr("Drafts are saved on this PC", "下書きはこの PC に保存されます"), 14, "#777777"), 0, 4);
        var preview = Label("", 20, "#0072C6"); var excerpt = Label("", 15, "#555555");
        Action update = delegate { preview.Text = subject.Text == "" ? Tr("(No subject)", "(件名なし)") : subject.Text; excerpt.Text = message.Text.Substring(0, Math.Min(message.Text.Length, 84)); };
        update(); subject.TextChanged += delegate { update(); }; message.TextChanged += delegate { update(); };
        saveButton = Command(tools, "\uE74E", Tr("Save", "保存"), delegate { Save(path, json.Serialize(new[] { to.Text, subject.Text, message.Text })); status.Text = Tr("Saved", "保存しました"); }, "#0072C6");
        Pad(Command(folders, "\uE72B", Tr("Start", "スタート"), Start), 0, 32, 0, 46);
        SetupMail(page, folders, list, tools);
        Pad(Command(folders, "\uE70F", Tr("Drafts", "下書き"), ShowDraft), 0, 0, 0, 25);
        var inbox = Pad(new StackPanel(), 25, 40, 25); Put(list, inbox);
        Put(inbox, Label(Tr("Drafts", "下書き"), 38, "#0072C6")); Put(inbox, Pad(Label(Tr("Local", "ローカル"), 14, "#666666"), 0, 6, 0, 32));
        var item = new StackPanel { Background = B("#D3E8F7") }; Put(item, Pad(preview, 25, 18, 14)); Put(item, Pad(excerpt, 25, 5, 14, 24));
        Btn(list, item, delegate { message.Focus(); });
        Command(folders, "\uE715", Tr("Open", "開く"), delegate
        {
            var open = new OpenFileDialog { Filter = Tr("Mail|*.eml", "メール|*.eml") };
            if (open.ShowDialog() != true) return;
            if (new FileInfo(open.FileName).Length > 4000000) { status.Text = Tr("Choose a file up to 4 MB", "4 MB 以下のファイルを選んでください"); return; }
            var view = Put(body, Layout("*", "98 *"), 2); view.Background = Brushes.White; view.Margin = new Thickness(403, 0, 0, 0);
            var back = Put(view, Row()); Pad(Command(back, "\uE72B", "", delegate { body.Children.Remove(view); }, "#0072C6"), 32);
            Put(back, Label(Tr("Message body", "メール 本文"), 32, "#0072C6"));
            var raw = Put(view, Pad(Edit(Plain(MimeKit.MimeMessage.Load(open.FileName)), 17, true), 35, 0, 36, 30), 0, 1); raw.IsReadOnly = true; Animate(view, 80, 0);
        });
        Command(bar, "\uE74E", Tr("Save draft", "下書き保存"), delegate { saveButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent)); ToggleBar(); });
    }
    async void Reload()
    {
        int version = ++generation; bool weather = kind == "weather";
        string path = Local(weather ? "weather.txt" : category == 0 ? "news.txt" : "news-" + feeds[category] + ".txt");
        busy = true; status.Text = Tr("Updating…", "更新中…"); ready = false;
        bool cached = false;
        int requestedCity = city;
        try
        {
            body.Children.Clear();
            try
            {
                string saved = weather ? CachedForecast(requestedCity) : File.Exists(path) ? File.ReadAllText(path) : null;
                if (saved != null) { ShowData(saved); cached = true; }
            }
            catch { body.Children.Clear(); }
            if (body.Children.Count == 0) { body.Background = accent; var waiting = Put(body, Pad(Row(), 80)); Command(waiting, "\uE72B", "", Start); Put(waiting, Pad(Label(weather ? cities[requestedCity] + Tr(" Weather", "　天気") : Title, 54, "White"), 16)); }
            string data = weather ? await Weather(city) : await News(feeds[category]);
            Dispatcher.VerifyAccess();
            if (version != generation) return;
            if (weather) ForecastRows(data, requestedCity);
            ShowData(data);
            ready = true;
            try
            {
                if (weather) StoreForecast(requestedCity, data); else Save(path, data);
                status.Text = Tr("Refresh  ", "更新  ") + DateTime.Now.ToString("HH:mm");
            }
            catch (Exception) { status.Text = Tr("Updated, but could not save.", "更新しましたが、保存できませんでした。"); }
        }
        catch (Exception)
        {
            if (version != generation) return;
            status.Text = Tr("Update failed.", "更新できませんでした。") + (cached ? Tr("  Showing saved data", "  保存済みの情報を表示中") : Tr("  Right-click to retry", "  右クリックで再試行"));
        }
        finally { if (version == generation) busy = false; }
    }
    static string Symbol(string s)
    {
        return (s.Contains("雷") || s.Contains("Thunder")) ? "⚡" : (s.Contains("雨") || s.Contains("Rain") || s.Contains("Showers")) ? "☂" : (s.Contains("雪") || s.Contains("Snow")) ? "❄" : s.Contains("cloud") || s.Contains("Cloud") || s.Contains("曇") ? "☁" : "☀";
    }
    void ShowData(string data)
    {
        body.Children.Clear(); body.Background = Brushes.White;
        if (kind == "weather")
        {
            var rows = ForecastRows(data, city);
            var now = rows[0].Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries);
            var page = Put(body, Layout("*", "120 * 215"));
            page.Background = B("#135475");
            string path = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "Web", "Wallpaper", "ThemeC", (now[2].Contains("雨") || now[2].Contains("Rain") || now[2].Contains("Showers")) ? "img31.jpg" : "img28.jpg");
            if (File.Exists(path)) try
                {
                    var source = new BitmapImage(); source.BeginInit(); source.CacheOption = BitmapCacheOption.OnLoad; source.DecodePixelWidth = 1920; source.UriSource = new Uri(path); source.EndInit();
                    page.Background = new ImageBrush(source) { Stretch = Stretch.UniformToFill };
                }
                catch (Exception) { page.Background = B("#135475"); }
            var veil = Put(page, new Border { Background = new LinearGradientBrush(Color.FromArgb(155, 0, 23, 47), Color.FromArgb(22, 0, 30, 68), 0) }); Grid.SetRowSpan(veil, 3);
            var top = Put(page, Pad(Row(), 72, 22)); Command(top, "\uE72B", "", Start);
            Btn(top, Pad(Label(now[0] + "  ⌄", 45, "White"), 18), ToggleBar);
            var current = Put(page, Pad(new StackPanel { VerticalAlignment = VerticalAlignment.Center }, 99, 0, 0, 10), 0, 1);
            var temp = Put(current, Row()); Put(temp, Label(now[1], 129, "White"));
            var mark = Pad(Label(Symbol(now[2]), 83, "White"), 36); mark.FontFamily = new FontFamily("Segoe UI Symbol"); Put(temp, mark);
            Put(current, Pad(Label(now[2], 36, "White"), 7)); Put(current, Pad(Label(rows[1], 15, "White"), 8, 14));
            var days = Put(page, new UniformGrid { Rows = 1, Background = B("#B40B2235") }, 0, 2);
            for (int i = 2; i < rows.Length; i++)
            {
                var parts = rows[i].Split(new[] { "       " }, StringSplitOptions.None);
                if (parts.Length < 3) continue;
                DateTime date; if (!DateTime.TryParse(parts[0], out date)) continue; var card = new StackPanel { Margin = new Thickness(20, 18, 5, 0) };
                var today = DateTime.UtcNow.AddHours(9).Date;
                Put(card, Label(date == today ? Tr("Today", "今日") : date == today.AddDays(1) ? Tr("Tomorrow", "明日") : date.ToString("ddd  M/d"), 20, "White"));
                var icon = Pad(Label(Symbol(parts[1]), 39, "White"), 0, 14, 0, 8); icon.FontFamily = new FontFamily("Segoe UI Symbol"); Put(card, icon);
                Put(card, Label(parts[2], 20, "White")); Put(card, Pad(Label(parts[1], 15, "White"), 0, 6));
                var b = Btn(days, card, delegate { current.Children.Clear(); Put(current, Label(date.ToString(Tr("dddd, MMMM d", "M月d日 dddd")), 31, "White")); Put(current, Label(parts[2], 62, "White")); Put(current, Label(parts[1], 36, "White")); Btn(current, Pad(Label(Tr("Back to current weather", "現在の天気に戻る"), 18, "White"), 0, 19), delegate { ShowData(data); }); Animate(current, 48, 0); });
                b.Background = i == 2 ? B("#60008CD5") : Brushes.Transparent;
            }
        }
        else
        {
            var page = Put(body, Layout("*", "135 * 63"));
            var top = Put(page, Pad(Row(), 70, 20)); Command(top, "\uE72B", "", Start, "#AC1833"); Put(top, Pad(Label(Tr("News", "ニュース"), 49, "#AC1833"), 18));
            Btn(top, Pad(Label(sections[category] + Tr("Topics  ⌄", "トピックス  ⌄"), 20, "#555555"), 38, 16), ToggleBar);
            var articles = Row(); articles.Margin = new Thickness(85, 0, 100, 0);
            panorama = Put(page, new ScrollViewer { Content = articles, HorizontalScrollBarVisibility = ScrollBarVisibility.Hidden, VerticalScrollBarVisibility = ScrollBarVisibility.Disabled, PanningMode = PanningMode.HorizontalOnly }, 0, 1);
            panorama.PreviewMouseWheel += delegate (object o, MouseWheelEventArgs e) { panorama.ScrollToHorizontalOffset(panorama.HorizontalOffset - e.Delta * 2); e.Handled = true; };
            int number = 0; UniformGrid column = null;
            foreach (string row in data.Split('\n'))
            {
                var pair = row.Split('\t'); if (pair.Length != 2 || !pair[1].StartsWith("https://news.yahoo.co.jp/", StringComparison.OrdinalIgnoreCase)) continue;
                Action open = delegate { System.Diagnostics.Process.Start(pair[1]); };
                var photo = ArticleImage(pair[1]);
                if (number++ == 0)
                {
                    var cover = Layout("*", "* a"); cover.Width = Math.Max(540, surface.ActualWidth * .47); cover.Background = new LinearGradientBrush(Color.FromRgb(114, 4, 46), Color.FromRgb(202, 28, 49), 32);
                    var globe = Label("\uE774", 210, "#36FFFFFF"); globe.FontFamily = new FontFamily("Segoe MDL2 Assets"); globe.HorizontalAlignment = HorizontalAlignment.Center; if (photo == null) Put(cover, globe); else cover.Background = photo;
                    var caption = Put(cover, new StackPanel { Background = B("#D7920022") }, 0, 1);
                    Put(caption, Pad(Label(Tr("Top stories", "トップニュース"), 17, "White"), 25, 20)); Put(caption, Pad(Label(pair[0], 36, "White"), 24, 9, 24, 30));
                    Pad(Btn(articles, cover, open), 0, 0, 24);
                }
                else
                {
                    if ((number - 2) % 3 == 0) column = Put(articles, new UniformGrid { Columns = 1, Rows = 3, Width = 394, Margin = new Thickness(0, 0, 29, 0) });
                    var story = Layout("*", "a *"); Put(story, Pad(Label(sections[category] + "   /   " + number.ToString("00"), 14, "#AB1834"), 1, 10));
                    Put(story, Pad(Label(pair[0], 23), 0, 0, 8, 8), 0, 1);
                    if (photo != null) { var photoBox = Pad(new Border { Background = photo, Height = 100, Width = 130, HorizontalAlignment = HorizontalAlignment.Left }, 0, 0, 10, 0); var rowGrid = Layout("142 *", "*"); Put(rowGrid, photoBox); Put(rowGrid, story, 1); story = rowGrid; }
                    Btn(column, new Border { Child = story, BorderBrush = Brushes.LightGray, BorderThickness = new Thickness(0, 1, 0, 0) }, open);
                }
            }
            Put(page, Pad(Label(Tr("Yahoo! News Japan", "Yahoo!ニュース"), 15, "#666666"), 87), 0, 2);
        }
        Animate(body, 75, 0);
    }


    void Snapshot(string name)
    {
        surface.UpdateLayout();
        double ratio = 1152.0 / surface.ActualWidth;
        var image = new RenderTargetBitmap(1152, (int)(surface.ActualHeight * ratio), 96 * ratio, 96 * ratio, PixelFormats.Pbgra32);
        image.Render(surface);
        var png = new PngBitmapEncoder(); png.Frames.Add(BitmapFrame.Create(image));
        using (var file = File.Create(name + ".png")) png.Save(file);
    }
    static async Task<int> VerifyApps()
    {
        foreach (string key in new[] { "calendar", "mail", "weather", "news" })
        {
            MetroApps w = new MetroApps(key); w.Show();
            await Task.Delay(100);
            for (int i = 0; i < 120 && w.busy; i++) await Task.Delay(200);
            await Task.Delay(490); w.Snapshot(key);
            w.ToggleBar(); if (!w.bar.IsVisible) return 6;
            if (key == "news") { await Task.Delay(290); w.Snapshot("commands"); }
            w.ToggleBar();
            if (key == "calendar" || key == "mail")
            {
                if (key == "calendar") { w.ChangeMonth(1); w.ChangeMonth(-1); w.OpenDay(); }
                if (key == "mail") { w.Account(); await Task.Delay(450); w.Snapshot("account"); w.surface.Children.RemoveAt(w.surface.Children.Count - 1); }
                var field = key == "mail" ? w.message : w.note; field.Text = Tr("Test", "動作確認");
                w.saveButton.RaiseEvent(new RoutedEventArgs(Button.ClickEvent));
                var restored = new MetroApps(key); if (key == "calendar") restored.OpenDay();
                if ((key == "mail" ? restored.message : restored.note).Text != Tr("Test", "動作確認")) return 3;
                restored.Close();
            }
            else if (!w.ready) return 4;
            if (key == "news") { w.category = 1; w.ready = false; w.Reload(); for (int i = 0; i < 140 && w.busy; i++) await Task.Delay(200); if (!w.ready) return 7; }
            Console.WriteLine(key + " OK");
            w.Close();
        }
        return 0;
    }
}
