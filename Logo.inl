// Preserve transparency and internal contrast, including dark-on-light square icons.
shared_ptr<Bitmap> whiteLogo(Bitmap *source) {
    int w = source->GetWidth(), h = source->GetHeight();
    if (w < 1 || h < 1)
        return {};
    shared_ptr<Bitmap> result(source->Clone(0, 0, w, h, PixelFormat32bppPARGB));
    Rect bounds(0, 0, w, h);
    BitmapData data{};
    if (!result || result->LockBits(&bounds, ImageLockModeRead | ImageLockModeWrite,
                                    PixelFormat32bppPARGB, &data) != Ok)
        return {};
    int hist[256]{}, opaque = 0;
    vector<int> luma(w * h);
    auto row = [&](int y) { return (BYTE *)data.Scan0 + y * data.Stride; };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            BYTE *p = row(y) + 4 * x;
            int v = min(255, (p[0] * 18 + p[1] * 183 + p[2] * 55) / max(1, int(p[3])));
            luma[y * w + x] = v;
            if (p[3] > 150) {
                hist[v]++;
                opaque++;
            }
        }
    int lo = 0, hi = 255, a = 0, b = 0;
    while (lo < 254 && (a += hist[lo]) < opaque / 25)
        ++lo;
    while (hi > 0 && (b += hist[hi]) < opaque / 25)
        --hi;
    int light = 0, dark = 0;
    for (int i = lo; i <= hi; i++)
        (i > (hi + lo) / 2 ? light : dark) += hist[i];
    bool solid = opaque > w * h * .73;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            BYTE *p = row(y) + 4 * x;
            int v = luma[y * w + x], alpha = p[3];
            if (hi - lo > 22) {
                int value = clamp((v - lo) * 255 / (hi - lo), 0, 255);
                if ((solid && light > dark) || (!solid && light < dark))
                    value = 255 - value;
                int floor = solid ? 12 : 63;
                int detail = 0;
                if (x > 0)
                    detail = max(detail, abs(v - luma[y * w + x - 1]));
                if (y > 0)
                    detail = max(detail, abs(v - luma[y * w + x - w]));
                alpha =
                    alpha * max(min(255, detail * 2), floor + (255 - floor) * value / 255) / 255;
            }
            p[0] = p[1] = p[2] = p[3] = (BYTE)alpha;
        }
    result->UnlockBits(&data);
    return opaque ? result : shared_ptr<Bitmap>{};
}
