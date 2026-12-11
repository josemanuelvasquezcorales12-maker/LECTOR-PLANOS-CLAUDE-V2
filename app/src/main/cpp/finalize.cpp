#include "builder.h"

namespace chv {

static uint32_t part1by1(uint32_t x) {
    x &= 0xFFFF; x = (x | (x << 8)) & 0x00FF00FF; x = (x | (x << 4)) & 0x0F0F0F0F;
    x = (x | (x << 2)) & 0x33333333; x = (x | (x << 1)) & 0x55555555; return x;
}

void Builder::finalizeScene(Progress* prog) {
    Scene& S = *scene;
    // 1) origen robusto = mediana de una muestra de puntos
    std::vector<double> xs, ys;
    size_t total = 0;
    for (auto& L : S.layers) total += L.lines.size() + L.texts.size() + L.tris.size() / 3;
    size_t step = std::max<size_t>(1, total / 20000);
    size_t k = 0;
    for (auto& L : S.layers) {
        for (auto& l : L.lines) if ((k++ % step) == 0) { xs.push_back(l.x0); ys.push_back(l.y0); }
        for (auto& t : L.texts) if ((k++ % step) == 0) { xs.push_back(t.ox); ys.push_back(t.oy); }
        for (size_t i = 0; i < L.tris.size(); i += 3) if ((k++ % step) == 0) { xs.push_back(L.tris[i].x); ys.push_back(L.tris[i].y); }
    }
    if (xs.empty()) { S.hasGeometry = false; return; }
    auto med = [](std::vector<double>& v) { size_t m = v.size() / 2; std::nth_element(v.begin(), v.begin() + m, v.end()); return v[m]; };
    S.ox = med(xs); S.oy = med(ys);
    S.hasGeometry = true;
    S.minx = float(bminx_ - S.ox); S.maxx = float(bmaxx_ - S.ox);
    S.miny = float(bminy_ - S.oy); S.maxy = float(bmaxy_ - S.oy);
    float w = std::max(1e-6f, S.maxx - S.minx), h = std::max(1e-6f, S.maxy - S.miny);

    auto morton = [&](float x, float y) {
        uint32_t qx = uint32_t(std::min(65535.f, std::max(0.f, (x - S.minx) / w * 65535.f)));
        uint32_t qy = uint32_t(std::min(65535.f, std::max(0.f, (y - S.miny) / h * 65535.f)));
        return part1by1(qx) | (part1by1(qy) << 1);
    };

    // 2) convertir y trocear por capa (se descartan capas sin geometria)
    std::vector<SceneLayer> kept;
    std::vector<int> remap(S.layers.size(), -1);
    for (size_t li = 0; li < S.layers.size(); li++) {
        SceneLayer& L = S.layers[li];
        if (L.lines.empty() && L.tris.empty() && L.texts.empty()) continue;
        remap[li] = int(kept.size());
        // lineas
        {
            std::vector<LineInst> f(L.lines.size());
            std::vector<std::pair<uint32_t, uint32_t>> key(L.lines.size());
            for (size_t i = 0; i < L.lines.size(); i++) {
                const LineD& d = L.lines[i];
                f[i] = {float(d.x0 - S.ox), float(d.y0 - S.oy), float(d.x1 - S.ox), float(d.y1 - S.oy), d.col, d.lw, d.meta, d.phase, d.invLt, d.ww};
                key[i] = {morton((f[i].x0 + f[i].x1) * 0.5f, (f[i].y0 + f[i].y1) * 0.5f), uint32_t(i)};
            }
            std::sort(key.begin(), key.end());
            for (size_t s0 = 0; s0 < key.size(); s0 += kChunk) {
                size_t e0 = std::min(key.size(), s0 + kChunk);
                ChunkCPU<LineInst> ch; ch.data.reserve(e0 - s0);
                float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
                for (size_t i = s0; i < e0; i++) {
                    const LineInst& li = f[key[i].second]; ch.data.push_back(li);
                    float hw = li.ww * 0.5f;
                    bx0 = std::min(bx0, std::min(li.x0, li.x1) - hw); bx1 = std::max(bx1, std::max(li.x0, li.x1) + hw);
                    by0 = std::min(by0, std::min(li.y0, li.y1) - hw); by1 = std::max(by1, std::max(li.y0, li.y1) + hw);
                }
                ch.bb[0] = bx0; ch.bb[1] = by0; ch.bb[2] = bx1; ch.bb[3] = by1;
                L.lineChunks.push_back(std::move(ch));
            }
            std::vector<LineD>().swap(L.lines);
        }
        // triangulos (se conserva el orden en bloques multiplos de 3)
        {
            size_t nt = L.tris.size() / 3;
            std::vector<std::pair<uint32_t, uint32_t>> key(nt);
            for (size_t i = 0; i < nt; i++) key[i] = {morton(float(L.tris[i*3].x - S.ox), float(L.tris[i*3].y - S.oy)), uint32_t(i)};
            std::sort(key.begin(), key.end());
            size_t per = kChunk / 3 * 3 / 3;
            for (size_t s0 = 0; s0 < nt; s0 += per) {
                size_t e0 = std::min(nt, s0 + per);
                ChunkCPU<TriVert> ch; ch.data.reserve((e0 - s0) * 3);
                float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
                for (size_t i = s0; i < e0; i++) for (int v = 0; v < 3; v++) {
                    const TriD& d = L.tris[key[i].second * 3 + v];
                    TriVert tv{float(d.x - S.ox), float(d.y - S.oy), d.col}; ch.data.push_back(tv);
                    bx0 = std::min(bx0, tv.x); bx1 = std::max(bx1, tv.x); by0 = std::min(by0, tv.y); by1 = std::max(by1, tv.y);
                }
                ch.bb[0] = bx0; ch.bb[1] = by0; ch.bb[2] = bx1; ch.bb[3] = by1;
                L.triChunks.push_back(std::move(ch));
            }
            std::vector<TriD>().swap(L.tris);
        }
        // textos
        {
            const FontData& F = font();
            float cs = float(F.cell);
            std::vector<TextInst> f(L.texts.size());
            std::vector<std::pair<uint32_t, uint32_t>> key(L.texts.size());
            for (size_t i = 0; i < L.texts.size(); i++) {
                const TextD& d = L.texts[i];
                f[i] = {float(d.ox - S.ox), float(d.oy - S.oy), d.xx, d.xy, d.yx, d.yy, d.glyph, d.col};
                key[i] = {morton(f[i].ox, f[i].oy), uint32_t(i)};
            }
            std::sort(key.begin(), key.end());
            for (size_t s0 = 0; s0 < key.size(); s0 += kChunk) {
                size_t e0 = std::min(key.size(), s0 + kChunk);
                ChunkCPU<TextInst> ch; ch.data.reserve(e0 - s0);
                float bx0 = 1e30f, by0 = 1e30f, bx1 = -1e30f, by1 = -1e30f;
                for (size_t i = s0; i < e0; i++) {
                    const TextInst& t = f[key[i].second]; ch.data.push_back(t);
                    float ex = std::fabs(t.xx) * cs + std::fabs(t.yx) * cs, ey = std::fabs(t.xy) * cs + std::fabs(t.yy) * cs;
                    bx0 = std::min(bx0, t.ox - ex); bx1 = std::max(bx1, t.ox + ex);
                    by0 = std::min(by0, t.oy - ey); by1 = std::max(by1, t.oy + ey);
                }
                ch.bb[0] = bx0; ch.bb[1] = by0; ch.bb[2] = bx1; ch.bb[3] = by1;
                L.textChunks.push_back(std::move(ch));
            }
            std::vector<TextD>().swap(L.texts);
        }
        kept.push_back(std::move(L));
    }
    S.layers = std::move(kept);

    // patrones de linea para el shader: [e1..e4][e5,e6,n,total]
    S.pat.assign(256, 0.f);
    for (size_t i = 0; i < ltypes.size() && i < 31; i++) {
        const LType& t = ltypes[i];
        float tot = 0;
        for (int k = 0; k < t.n; k++) { S.pat[i * 8 + k + (k >= 4 ? 0 : 0)] = float(t.el[k]); tot += float(std::fabs(t.el[k])); }
        S.pat[i * 8 + 6] = float(t.n); S.pat[i * 8 + 7] = tot > 0 ? tot : 1.f;
    }
    // 3) puntos de snap + rejilla CSR
    S.snaps.clear(); S.snaps.reserve(snapsD.size());
    for (auto& s : snapsD) {
        int l = (s.layer >= 0 && size_t(s.layer) < remap.size()) ? remap[s.layer] : -1;
        if (l < 0) continue;
        S.snaps.push_back({float(s.x - S.ox), float(s.y - S.oy), s.type, l});
    }
    std::vector<SnapD>().swap(snapsD);
    int G = 512;
    S.gminx = S.minx; S.gminy = S.miny;
    S.gcell = std::max(w, h) / G; if (S.gcell <= 0) S.gcell = 1;
    S.gx = int(w / S.gcell) + 1; S.gy = int(h / S.gcell) + 1;
    size_t cells = size_t(S.gx) * S.gy;
    S.gstart.assign(cells + 1, 0);
    auto cellOf = [&](const SnapF& s) {
        int cx = std::min(S.gx - 1, std::max(0, int((s.x - S.gminx) / S.gcell)));
        int cy = std::min(S.gy - 1, std::max(0, int((s.y - S.gminy) / S.gcell)));
        return size_t(cy) * S.gx + cx;
    };
    for (auto& s : S.snaps) S.gstart[cellOf(s) + 1]++;
    for (size_t i = 0; i < cells; i++) S.gstart[i + 1] += S.gstart[i];
    S.gidx.assign(S.snaps.size(), 0);
    std::vector<uint32_t> fill(S.gstart.begin(), S.gstart.end() - 1);
    for (size_t i = 0; i < S.snaps.size(); i++) S.gidx[fill[cellOf(S.snaps[i])]++] = uint32_t(i);
    (void)prog;
}

}  // namespace chv
