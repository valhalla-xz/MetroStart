vector<unique_ptr<Bitmap>> photos;
#include <map>
vector<S> headlines, articleKeys;
map<S, shared_ptr<Bitmap>> articleImages;
void readStories(wifstream &stream, S line) {
    headlines.clear();
    articleKeys.clear();
    map<S, shared_ptr<Bitmap>> current;
    do {
        if (line.empty())
            continue;
        headlines.push_back(line.substr(0, line.find_first_of(L"\t\r")));
        auto pos = line.find(L"/pickup/");
        S key;
        if (pos != S::npos) {
            auto first = pos + 8;
            key = line.substr(first, line.find_first_not_of(L"0123456789", first) - first);
        }
        articleKeys.push_back(key);
        if (key.size() < 5 || key.size() > 14)
            continue;
        auto old = articleImages.find(key);
        if (old != articleImages.end()) {
            current[key] = old->second;
            continue;
        }
        auto path = file.parent_path() / (L"article-" + key + L".jpg");
        Image img(path.c_str());
        if (img.GetLastStatus() != Ok || !img.GetWidth())
            continue;
        int h = clamp(int(480. * img.GetHeight() / img.GetWidth()), 120, 840);
        auto copy = make_shared<Bitmap>(480, h, PixelFormat32bppPARGB);
        Graphics renderer(copy.get());
        if (renderer.DrawImage(&img, 0, 0, 480, h) == Ok)
            current[key] = copy;
    } while (headlines.size() < 12 && getline(stream, line));
    articleImages.swap(current);
}
ULONGLONG rotated = 0, nextSlide = 0;
unsigned slide = 0;
bool reduced = false;
void loadPhotos(decltype(photos) &output) {
    wchar_t folder[MAX_PATH]{};
    GetWindowsDirectory(folder, MAX_PATH);
    for (int index : {28, 29, 30, 31, 102}) {
        auto path = filesystem::path(folder) / L"Web" /
                    (index == 102 ? L"Screen" : L"Wallpaper/ThemeC") /
                    (L"img" + to_wstring(index) + L".jpg");
        Image image(path.c_str());
        if (image.GetLastStatus() != Ok || !image.GetHeight() || !image.GetWidth())
            continue;
        int width = 640,
            height = clamp(int(640.0 * image.GetHeight() / image.GetWidth()), 200, 1280);
        auto thumbnail = make_unique<Bitmap>(width, height, PixelFormat32bppPARGB);
        Graphics painter(thumbnail.get());
        painter.SetInterpolationMode(InterpolationModeHighQualityBilinear);
        if (painter.DrawImage(&image, 0, 0, width, height) == Ok)
            output.push_back(move(thumbnail));
    }
}
void photograph(Graphics &g, RectF r, unsigned index) {
    if (photos.empty())
        return;
    auto &pic = photos[index % photos.size()];
    float w = (float)pic->GetWidth(), h = (float)pic->GetHeight();
    float ratio = max(r.Width / w, r.Height / h), sw = r.Width / ratio, sh = r.Height / ratio;
    g.DrawImage(pic.get(), r, (w - sw) / 2, (h - sh) / 2, sw, sh, UnitPixel);
}
float ease(float x) {
    x = clamp(x, 0.f, 1.f);
    return x * x * (3 - 2 * x);
}
void livePanel(Graphics &g, RectF r, bool news, unsigned index) {
    if (!news) {
        photograph(g, r, index + 1);
        return;
    }
    if (headlines.empty())
        return;
    auto &line = headlines[index % headlines.size()];
    SolidBrush ink{Color(white)};
    auto photo = articleImages.find(articleKeys[index % headlines.size()]);
    if (photo != articleImages.end()) {
        auto img = photo->second.get();
        float w = float(img->GetWidth()), h = float(img->GetHeight());
        float caption = r.Width > 160 ? 48.f : 61.f;
        float height = r.Height - caption;
        float zoom = max(r.Width / w, height / h), sw = r.Width / zoom, sh = height / zoom;
        g.DrawImage(img, RectF(r.X, r.Y, r.Width, height), (w - sw) / 2, (h - sh) * .38f, sw, sh,
                    UnitPixel);
        fill(g, {r.X, r.Y + height, r.Width, caption}, 0xffb91d47);
        metroMark(g, {r.X + 2, r.Y + height + 8, 32, 32}, 8, 0xffb91d47);
        Font face(L"Yu Gothic UI", r.Width > 160 ? 14.f : 12.f, FontStyleRegular, UnitPixel);
        g.DrawString(line.c_str(), -1, &face,
                     RectF(r.X + 33, r.Y + height + 4, r.Width - 38, caption - 5), nullptr, &ink);
        return;
    }
    Font font(L"Yu Gothic UI", r.Width > 160 ? 18.f : 15.f, FontStyleRegular, UnitPixel);
    g.DrawString(line.c_str(), -1, &font, RectF(r.X + 12, r.Y + 12, r.Width - 24, r.Height - 45),
                 nullptr, &ink);
    metroMark(g, {r.X + 6, r.GetBottom() - 32, 30, 30}, 8, 0xffb91d47);
    label(g, tr(L"News", L"ニュース"), {r.X + 40, r.GetBottom() - 32, r.Width - 44, 30}, 13);
}
void rotatingPanel(Graphics &g, RectF r, bool news) {
    float d = reduced ? 1.f : ease((GetTickCount64() - rotated) / 500.f);
    if (slide && d < 1) {
        livePanel(g, {r.X, r.Y - r.Height * d, r.Width, r.Height}, news, slide - 1);
        r.Y += r.Height * (1 - d);
    }
    livePanel(g, r, news, slide);
}
void weatherPanel(Graphics &g, RectF r) {
    photograph(g, r, 0);
    LinearGradientBrush shade(r, Color(0xb8051427), Color(0x43001028), 8.f);
    g.FillRectangle(&shade, r);
    auto first = summary[7].find(L"  "), last = summary[7].rfind(L"  ");
    if (first == S::npos || first == last || r.Width < 200 || r.Height < 200) {
        label(g, summary[7], {r.X + 7, r.Y + 8, r.Width - 14, 54}, r.Width > 200 ? 23.f : 14.f);
        return;
    }
    label(g, summary[7].substr(first + 2, last - first - 2), {r.X + 6, r.Y - 3, r.Width - 9, 79},
          67);
    label(g, summary[7].substr(0, first) + L"    " + summary[7].substr(last + 2),
          {r.X + 10, r.Y + 69, r.Width - 12, 38}, 23);
    SolidBrush ink{Color(white)};
    Font font(L"Yu Gothic UI", 14, FontStyleRegular, UnitPixel);
    auto details = forecast;
    for (auto pos = details.find(L"       "); pos != S::npos; pos = details.find(L"       "))
        details.replace(pos, 7, L"  ");
    for (auto pos = details.find(L"\n\n"); pos != S::npos; pos = details.find(L"\n\n"))
        details.replace(pos, 2, L"\n");
    g.DrawString(details.c_str(), -1, &font,
                 RectF(r.X + 12, r.Y + 108, r.Width - 21, r.Height - 140), nullptr, &ink);
}
