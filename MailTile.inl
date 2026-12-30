vector<pair<S, S>> letters;
void readLetters(const filesystem::path &path) {
    letters.clear();
    ifstream input(path, ios::binary | ios::ate);
    auto length = input.tellg();
    if (length <= 0 || length > 8192)
        return;
    vector<BYTE> bytes(static_cast<size_t>(length));
    if (!input.seekg(0).read((char *)bytes.data(), length))
        return;
    DATA_BLOB data{DWORD(bytes.size()), bytes.data()}, clear{};
    if (!CryptUnprotectData(&data, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                            &clear))
        return;
    wistringstream lines(S((wchar_t *)clear.pbData, clear.cbData / sizeof(wchar_t)));
    SecureZeroMemory(clear.pbData, clear.cbData);
    LocalFree(clear.pbData);
    S line;
    while (letters.size() < 3 && getline(lines, line)) {
        auto split = line.find(L'\t');
        if (split != S::npos)
            letters.emplace_back(line.substr(0, split), line.substr(split + 1));
    }
}
void mailPanel(Graphics &g, RectF r) {
    auto &entry = letters[slide % letters.size()];
    float x = r.X + 14, w = r.Width - 28;
    label(g, entry.first, {x, r.Y + 10, w, 34}, 24);
    label(g, entry.second, {x, r.Y + 44, w, 28}, 17, 0, L"Segoe UI");
    label(g, L"\uE715", {x, r.Y + r.Height - 38, 36, 32}, 23, 0, L"Segoe MDL2 Assets");
}
