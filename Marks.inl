void metroMark(Graphics &g, RectF face, int i, ARGB tint) {
    auto state = g.Save();
    float s = std::min(face.Width, face.Height) * (i == 6 ? .47f : i == 8 ? .45f : .31f);
    g.TranslateTransform(face.X + face.Width / 2,
                         face.Y + face.Height / 2 - (face.Width < 100 ? 0 : 6));
    g.ScaleTransform(s / 100, s / 100);
    SolidBrush fg{Color(white)}, cut{Color(tint)};
    Pen seam(Color(tint), 5.f);
    if (i == 6) {
        g.FillRectangle(&fg, RectF(-41, -28, 82, 56));
        g.DrawLine(&seam, -42, -26, 0, 2);
        g.DrawLine(&seam, 0, 2, 42, -26);
    } else if (i == 8) {
        g.FillRectangle(&fg, RectF(-45, -32, 90, 64));
        g.FillRectangle(&cut, RectF(-39, -25, 32, 30));
        for (int j = 0; j < 5; ++j)
            g.FillRectangle(&cut,
                            RectF(j < 3 ? 0.f : -39.f, -25.f + 11 * j, j < 3 ? 39.f : 78.f, 5));
    } else {
        Pen handle(Color(white), 5.f);
        g.DrawArc(&handle, RectF(-15, -47, 32, 39), 180.f, 180.f);
        PointF bag[] = {{-36, -22}, {33, -29}, {33, 45}, {-36, 36}};
        g.FillPolygon(&fg, bag, 4);
        g.FillRectangle(&fg, RectF(36, -25, 6, 68));
        for (int j = 0; j < 2; j++)
            for (int k = 0; k < 2; k++)
                g.FillRectangle(&cut, RectF(-19.f + 18 * j, -10.f + 18 * k, 16, 16));
    }
    g.Restore(state);
}

// White monochrome symbols, with the optional system icon for unrecognised desktop apps in Apps
// view.
bool glyph(Graphics &g, RectF f, const App &app, ARGB tint, bool list) {
    struct Spec {
        const wchar_t *id;
        const wchar_t *mark;
    };
    static constexpr Spec map[] = {{L"WindowsCamera_", L"\uE722"},
                                   {L"ScreenSketch_", L"\uE8C6"},
                                   {L"WindowsTerminal_", L"\uE756"},
                                   {L"SoundRecorder_", L"\uE720"},
                                   {L"WindowsAlarms_", L"\uE823"},
                                   {L"WindowsNotepad_", L"\uE70B"},
                                   {L"WindowsCalculator_", L"\uE8EF"},
                                   {L"Paint_", L"\uE790"},
                                   {L"Photos_", L"\uEB9F"},
                                   {L"ZuneMusic_", L"\uE768"},
                                   {L"ZuneVideo_", L"\uE714"},
                                   {L"OneDrive", L"\uE753"},
                                   {L"Music", L"\uE8D6"}};

    const wchar_t *symbol = nullptr;
    for (auto &entry : map)
        if (app.id.find(entry.id) != S::npos) {
            symbol = entry.mark;
            break;
        }
    if (list || !symbol)
        return false;
    auto save = g.Save();
    float s = min(f.Width, f.Height) * (f.Width < 100 ? .49f : .46f);
    g.TranslateTransform(f.X + f.Width / 2, f.Y + f.Height / 2 - (f.Width < 100 ? 0 : 6));
    g.ScaleTransform(s / 100, s / 100);
    SolidBrush fg{Color(white)}, cut{Color(tint)};
    if (app.id.find(L"Camera_") != S::npos) {
        g.FillRectangle(&fg, RectF(-44, -25, 88, 58));
        g.FillRectangle(&fg, RectF(-21, -34, 42, 12));
        g.FillEllipse(&cut, RectF(-23, -19, 46, 46));
        g.FillEllipse(&fg, RectF(-17, -13, 34, 34));
    } else if (app.id.find(L"ZuneMusic_") != S::npos) {
        Pen band{Color(white), 8};
        g.DrawArc(&band, RectF(-40, -42, 80, 88), 160.f, 220.f);
        for (float x : {-42.f, 24.f})
            g.FillRectangle(&fg, RectF(x, 1, 18, 36));
    } else if (app.id.find(L"Photos_") != S::npos) {
        g.FillRectangle(&fg, RectF(-45, -39, 90, 78));
        g.FillRectangle(&cut, RectF(-37, -31, 74, 62));
        g.FillEllipse(&fg, RectF(5, -24, 17, 17));
        PointF peaks[] = {{-38, 13}, {-21, -6}, {0, 12}, {13, 3}, {38, 20}, {38, 32}, {-38, 32}};
        g.FillPolygon(&fg, peaks, 7);
    } else if (symbol)
        label(g, symbol, {-67, -65, 134, 130}, 86, 1, L"Segoe MDL2 Assets");

    g.Restore(save);
    return true;
}

