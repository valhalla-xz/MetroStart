struct LaunchMotion {
    int id = -1;
    bool reverse = false;
    static constexpr int openMs = 365, closeMs = 295;
    void returnToTile(int app) {
        id = -1;
        reverse = false;
        if (reduced || !(app == 1 || app == 6 || app == 7 || app == 8))
            return;
        layout();
        origin = RectF(W * .47f, H * .5f, 94, 57);
        for (auto &b : boxes)
            if (tiles[b.i].app == app) {
                origin = b.r;
                break;
            }
        reverse = true;
        id = app;
        start = GetTickCount64();
        opened = start - 500;
        SetTimer(win, 2, 16, nullptr);
    }
    RectF origin;
    ULONGLONG start = 0;
    void begin(int tile) {
        reverse = false;
        int app = all ? tile : tiles[tile].app;
        if (test || reduced || !(app == 1 || app == 6 || app == 7 || app == 8)) {
            launchApp(app);
            return;
        }
        for (auto &box : boxes)
            if (box.i == tile) {
                id = app;
                origin = box.r;
                if (all)
                    origin.Width = origin.Height;
                start = GetTickCount64();
                SetTimer(win, 2, 16, nullptr);
                return;
            }
        launchApp(app);
    }
    void render(Graphics &g) {
        if (id < 0)
            return;
        float age = clamp(float(GetTickCount64() - start) / (reverse ? closeMs : openMs), 0.f, 1.f);
        float p = reverse ? 1 - age : age, t = ease(p);
        float angle = 3.14159265f * ease(min(1.f, p * 1.16f));
        float fold = abs(cosf(angle)), tilt = sinf(angle);
        float centerX = (origin.X + origin.Width / 2) * (1 - t) + W * .5f * t;
        float w = (origin.Width + (W - origin.Width) * t) * max(.012f, fold);
        float h = origin.Height + (H - origin.Height) * t;
        float x = centerX - w / 2, y = origin.Y * (1 - t);
        ARGB tint = id == 1 ? 0xff56369d : id == 6 ? 0xff0072c6 : id == 7 ? 0xff006793 : 0xffaf183a;
        SolidBrush brush{Color(tint)};
        float depth = tilt * h * .073f;
        PointF corners[] = {
            {x, y - depth}, {x + w, y + depth}, {x + w, y + h - depth}, {x, y + h + depth}};
        fill(g, {0, 0, W, H}, (ARGB(int(190 * t)) << 24));
        g.FillPolygon(&brush, corners, 4);
        float s = 100 + 175 * t;
        auto state = g.Save();
        g.TranslateTransform(centerX, y + h / 2);
        g.ScaleTransform(max(.012f, fold), 1);
        RectF center(-s * .5f, -s * .5f, s, s);
        if (id == 6 || id == 8)
            metroMark(g, center, id, tint);
        else
            label(g, id == 1 ? L"\uE787" : L"\uE706", center, s * .4f, 1, L"Segoe MDL2 Assets");
        g.Restore(state);
    }
} motion;
