#include "font.h"

namespace chv {

static FontData g_font;
FontData& font() { return g_font; }

// Transformada de distancia euclidiana 1D (Felzenszwalb)
static void edt1d(const float* f, int n, float* d, int* v, float* z) {
    int k = 0; v[0] = 0; z[0] = -1e20f; z[1] = 1e20f;
    for (int q = 1; q < n; q++) {
        float s = ((f[q] + float(q) * q) - (f[v[k]] + float(v[k]) * v[k])) / (2.f * q - 2.f * v[k]);
        while (s <= z[k]) {
            k--;
            s = ((f[q] + float(q) * q) - (f[v[k]] + float(v[k]) * v[k])) / (2.f * q - 2.f * v[k]);
        }
        k++; v[k] = q; z[k] = s; z[k + 1] = 1e20f;
    }
    k = 0;
    for (int q = 0; q < n; q++) {
        while (z[k + 1] < q) k++;
        float dq = float(q - v[k]);
        d[q] = dq * dq + f[v[k]];
    }
}

static void edt2d(std::vector<float>& g, int w, int h) {
    std::vector<float> tmp(std::max(w, h)), out(std::max(w, h)), z(std::max(w, h) + 2);
    std::vector<int> v(std::max(w, h));
    for (int x = 0; x < w; x++) {
        for (int y = 0; y < h; y++) tmp[y] = g[y * w + x];
        edt1d(tmp.data(), h, out.data(), v.data(), z.data());
        for (int y = 0; y < h; y++) g[y * w + x] = out[y];
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) tmp[x] = g[y * w + x];
        edt1d(tmp.data(), w, out.data(), v.data(), z.data());
        for (int x = 0; x < w; x++) g[y * w + x] = out[x];
    }
}

void setFontAtlas(const uint8_t* alpha, int w, int h, int cell, int pad, int baseline, float fontPx,
                  float capH, int cols, const int32_t* cps, const float* adv, int n) {
    FontData& F = g_font;
    F.ready = false;
    F.atlasW = w; F.atlasH = h; F.cell = cell; F.pad = pad; F.baseline = baseline;
    F.fontPx = fontPx; F.capH = capH > 0.3f ? capH : 0.72f; F.cols = cols;
    F.cps.assign(cps, cps + n);
    F.adv.assign(adv, adv + n);
    F.sdf.assign(size_t(w) * h, 0);
    const float spread = 8.f;
    const float INF = 1e10f;
    std::vector<float> gin(cell * cell), gout(cell * cell);
    for (int gi = 0; gi < n; gi++) {
        int cx = (gi % cols) * cell, cy = (gi / cols) * cell;
        for (int y = 0; y < cell; y++)
            for (int x = 0; x < cell; x++) {
                bool inside = alpha[size_t(cy + y) * w + (cx + x)] > 127;
                gin[y * cell + x] = inside ? INF : 0.f;    // distancia al pixel exterior
                gout[y * cell + x] = inside ? 0.f : INF;   // distancia al pixel interior
            }
        edt2d(gin, cell, cell); edt2d(gout, cell, cell);
        for (int y = 0; y < cell; y++)
            for (int x = 0; x < cell; x++) {
                float di = std::sqrt(std::min(gin[y * cell + x], INF));
                float dou = std::sqrt(std::min(gout[y * cell + x], INF));
                float s = (alpha[size_t(cy + y) * w + (cx + x)] > 127) ? (di - 0.5f) : -(dou - 0.5f);
                float v = 0.5f + s / (2.f * spread);
                v = std::min(1.f, std::max(0.f, v));
                F.sdf[size_t(cy + y) * w + (cx + x)] = uint8_t(v * 255.f + 0.5f);
            }
    }
    F.ready = true;
    F.dirty = true;
}

}  // namespace chv
