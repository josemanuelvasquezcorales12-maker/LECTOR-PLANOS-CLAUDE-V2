#include "builder.h"

namespace chv {

// ---------------------------------------------------------------- utilidades
static std::string up(const std::string& s) {
    std::string r = s;
    for (auto& ch : r) if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
    return r;
}

uint32_t aciRGB(int i) {
    static uint32_t tab[256]; static bool init = false;
    if (!init) {
        init = true;
        const uint32_t base[10] = {0x000000, 0xFF0000, 0xFFFF00, 0x00FF00, 0x00FFFF, 0x0000FF, 0xFF00FF, 0xFFFFFF, 0x808080, 0xC0C0C0};
        for (int k = 0; k < 10; k++) tab[k] = base[k];
        const double vlev[5] = {1.0, 0.8, 0.6, 0.5, 0.3};
        for (int n = 0; n < 240; n++) {
            double hue = (n / 10) * 15.0; int k = n % 10;
            double v = vlev[k / 2], s = (k % 2) ? 0.5 : 1.0;
            double h6 = hue / 60.0; int hi = int(std::floor(h6)) % 6; double f = h6 - std::floor(h6);
            double p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
            double r, g, b;
            switch (hi) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break;
                          case 2: r = p; g = v; b = t; break; case 3: r = p; g = q; b = v; break;
                          case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; break; }
            auto c8 = [](double x) { return uint32_t(std::min(255.0, std::floor(x * 255.0 + 1e-6))); };
            tab[10 + n] = (c8(r) << 16) | (c8(g) << 8) | c8(b);
        }
        const uint32_t gr[6] = {0x333333, 0x5B5B5B, 0x848484, 0xADADAD, 0xD6D6D6, 0xFFFFFF};
        for (int k = 0; k < 6; k++) tab[250 + k] = gr[k];
    }
    if (i < 0) i = -i;
    return tab[i & 255];
}

void appendUtf8Decode(const std::string& in, std::vector<uint32_t>& out) {
    static const uint16_t cp1252[32] = {0x20AC,0x81,0x201A,0x192,0x201E,0x2026,0x2020,0x2021,0x2C6,0x2030,0x160,0x2039,0x152,0x8D,0x17D,0x8F,
                                        0x90,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x2DC,0x2122,0x161,0x203A,0x153,0x9D,0x17E,0x178};
    size_t i = 0, n = in.size();
    while (i < n) {
        unsigned char c = (unsigned char)in[i];
        if (c < 0x80) { out.push_back(c); i++; continue; }
        int len = (c >= 0xF0 && c < 0xF8) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC2 && c < 0xE0) ? 2 : 0;
        bool ok = len > 0 && i + len <= n;
        uint32_t cp = 0;
        if (ok) {
            cp = (len == 2) ? (c & 0x1F) : (len == 3) ? (c & 0x0F) : (c & 0x07);
            for (int k = 1; k < len; k++) {
                unsigned char cc = (unsigned char)in[i + k];
                if ((cc & 0xC0) != 0x80) { ok = false; break; }
                cp = (cp << 6) | (cc & 0x3F);
            }
        }
        if (ok) { out.push_back(cp); i += len; }
        else { out.push_back(c >= 0x80 && c < 0xA0 ? cp1252[c - 0x80] : c); i++; }   // CP1252/Latin-1
    }
}

static Mat mTranslate(double x, double y, double z) { Mat r; r.m[3] = x; r.m[7] = y; r.m[11] = z; return r; }
static Mat mCols(const V3& a, const V3& b, const V3& c) {
    Mat r; r.m[0] = a.x; r.m[4] = a.y; r.m[8] = a.z; r.m[1] = b.x; r.m[5] = b.y; r.m[9] = b.z;
    r.m[2] = c.x; r.m[6] = c.y; r.m[10] = c.z; return r;
}
static V3 cross(const V3& a, const V3& b) { return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x}; }
static V3 norm(const V3& a) { double l = std::sqrt(a.x*a.x + a.y*a.y + a.z*a.z); if (l < 1e-15) return {0, 0, 1}; return {a.x/l, a.y/l, a.z/l}; }

// ---------------------------------------------------------------- Builder
Builder::Builder(Scene* s) : scene(s) {
    layerIndex("0");
    zeroLayer_ = 0;
}

int Builder::findLayer(const std::string& name) const {
    auto it = layerMap.find(up(name));
    return it == layerMap.end() ? -1 : it->second;
}
int Builder::layerIndex(const std::string& name) {
    std::string k = up(name);
    auto it = layerMap.find(k);
    if (it != layerMap.end()) return it->second;
    LayerInfo L; L.name = name;
    layers.push_back(L);
    layerMap[k] = int(layers.size()) - 1;
    return int(layers.size()) - 1;
}
int Builder::patternIndex(const std::string& name) const {
    std::string k = up(name);
    if (k.empty() || k == "CONTINUOUS" || k == "BYLAYER" || k == "BYBLOCK") return 0;
    auto it = ltMap.find(k);
    if (it == ltMap.end()) return 0;
    int idx = it->second;
    if (idx > 31) return 0;
    const LType& t = ltypes[idx - 1];
    if (t.n <= 0 || t.total <= 1e-12) return 0;
    return idx;
}
void Builder::finishTables() {
    for (auto& t : ltypes) { double sum = 0; for (int k = 0; k < t.n; k++) sum += std::fabs(t.el[k]); t.total = sum; }
    for (auto& L : layers) L.pat = patternIndex(L.ltype);
    if (dimScale <= 0) dimScale = 1;
    if (globalLt <= 0) globalLt = 1;
}
Ctx Builder::rootCtx() const {
    Ctx c; c.insCol = rgba(255, 255, 255, 254); c.insAci = 7; c.insLayer = 0; return c;
}
uint32_t Builder::aciColor(int aci) const {
    aci = std::abs(aci);
    if (aci == 7) return rgba(255, 255, 255, 254);          // color 7 automatico
    uint32_t c = aciRGB(aci);
    return rgba((c >> 16) & 255, (c >> 8) & 255, c & 255, 255);
}
int Builder::sceneSlot(int li) {
    if (li < 0) li = 0;
    if (slot_.size() < layers.size()) slot_.resize(layers.size(), -1);
    if (slot_[li] < 0) {
        SceneLayer sl; sl.name = layers[li].name;
        scene->layers.push_back(std::move(sl));
        slot_[li] = int(scene->layers.size()) - 1;
    }
    return slot_[li];
}
void Builder::track(double x, double y) {
    if (x < bminx_) bminx_ = x;
    if (x > bmaxx_) bmaxx_ = x;
    if (y < bminy_) bminy_ = y;
    if (y > bmaxy_) bmaxy_ = y;
}

Style Builder::resolve(const Ent& e, const Ctx& c, int& eff) const {
    int li = e.layer < 0 ? zeroLayer_ : e.layer;
    if (c.inBlock && li == zeroLayer_) li = c.insLayer;
    eff = li;
    const LayerInfo& L = layers[li];
    Style s;
    if (e.tc >= 0) {
        s.col = rgba(int((e.tc >> 16) & 255), int((e.tc >> 8) & 255), int(e.tc & 255));
        s.aci = (e.aci >= 1 && e.aci <= 255) ? e.aci : L.aci;
    } else if (e.aci == 256) {
        if (L.tc >= 0) s.col = rgba(int((L.tc >> 16) & 255), int((L.tc >> 8) & 255), int(L.tc & 255));
        else s.col = aciColor(L.aci);
        s.aci = std::abs(L.aci);
    } else if (e.aci == 0) {
        if (c.inBlock) { s.col = c.insCol; s.aci = c.insAci; }
        else { s.col = aciColor(7); s.aci = 7; }
    } else { s.col = aciColor(e.aci); s.aci = std::abs(e.aci); }
    if (s.aci < 1 || s.aci > 255) s.aci = 7;
    int lw = e.lw;
    if (lw == -1) lw = L.lw;
    if (lw == -2 && !c.inBlock) lw = -3;
    if (e.lw == -2) s.lw = c.inBlock ? c.insLw : 0.f;
    else s.lw = lw >= 0 ? float(lw) / 100.f : 0.f;
    const std::string& lt = e.ltype;
    if (lt.empty() || up(lt) == "BYLAYER") s.pat = L.pat;
    else if (up(lt) == "BYBLOCK") s.pat = c.inBlock ? c.insPat : 0;
    else s.pat = patternIndex(lt);
    s.ltscale = e.ltscale > 0 ? e.ltscale : 1.0;
    return s;
}

// ---------------------------------------------------------------- emision
void Builder::addLine(int sl, const V3& a, const V3& b, const Style& st, double ww, double phaseWorld) {
    if (!okPt(a.x, a.y) || !okPt(b.x, b.y)) return;
    if (a.x == b.x && a.y == b.y) return;
    LineD L;
    L.x0 = a.x; L.y0 = a.y; L.x1 = b.x; L.y1 = b.y; L.col = st.col; L.lw = st.lw;
    L.meta = float(st.aci + 256 * st.pat); L.ww = float(ww);
    if (st.pat > 0) {
        double unit = globalLt * st.ltscale;
        double tot = ltypes[st.pat - 1].total;
        double ph = std::fmod(phaseWorld / unit, tot);
        L.phase = float(ph); L.invLt = float(1.0 / unit);
    } else { L.phase = 0; L.invLt = 0; }
    scene->layers[sl].lines.push_back(L);
    scene->nLines++;
    track(a.x, a.y); track(b.x, b.y);
}
void Builder::addTri(int sl, const V3& a, const V3& b, const V3& c, uint32_t col) {
    if (!okPt(a.x, a.y) || !okPt(b.x, b.y) || !okPt(c.x, c.y)) return;
    auto& t = scene->layers[sl].tris;
    t.push_back({a.x, a.y, col}); t.push_back({b.x, b.y, col}); t.push_back({c.x, c.y, col});
    scene->nTris++;
    track(a.x, a.y); track(b.x, b.y); track(c.x, c.y);
}
void Builder::addSnap(int sl, const V3& p, uint8_t type) {
    if (!okPt(p.x, p.y)) return;
    snapsD.push_back({p.x, p.y, type, sl});
}
void Builder::emitPath(int sl, const Style& st, const std::vector<V3>& pts, const std::vector<double>* segW, bool closed, bool snaps) {
    size_t n = pts.size();
    if (n < 2) return;
    double cum = 0;
    size_t segs = closed ? n : n - 1;
    for (size_t i = 0; i < segs; i++) {
        const V3& a = pts[i]; const V3& b = pts[(i + 1) % n];
        double ww = segW ? (*segW)[i] : 0.0;
        addLine(sl, a, b, st, ww, cum);
        cum += std::hypot(b.x - a.x, b.y - a.y);
        if (snaps) { addSnap(sl, a, 1); addSnap(sl, {(a.x + b.x) * .5, (a.y + b.y) * .5, 0}, 2); }
    }
    if (snaps && !closed) addSnap(sl, pts[n - 1], 1);
}

Ocs Builder::makeOcs(const V3& n0) const {
    Ocs o;
    V3 n = norm(n0);
    if (std::fabs(n.x) < 1e-9 && std::fabs(n.y) < 1e-9 && n.z > 0) return o;
    o.ident = false; o.n = n;
    V3 ax = (std::fabs(n.x) < 1.0 / 64 && std::fabs(n.y) < 1.0 / 64) ? cross({0, 1, 0}, n) : cross({0, 0, 1}, n);
    o.ax = norm(ax); o.ay = norm(cross(n, o.ax));
    return o;
}

int Builder::arcSegs(double rWorld, double sweep) const {
    double Rpx = std::max(1.0, rWorld / std::max(diag, 1e-9) * 75000.0);
    double eps = std::min(0.5, 0.25 / Rpx);
    double dth = 2.0 * std::acos(1.0 - eps);
    int n = int(std::ceil(sweep / dth));
    int minN = std::max(2, int(std::ceil(sweep / (kPi / 6))));
    int maxN = std::max(minN, int(std::ceil(sweep / (2 * kPi) * 1024)));
    return std::min(std::max(n, minN), maxN);
}
// ---------------------------------------------------------------- conversion
void Builder::convertTop(const Ent& e) { convert(e, rootCtx()); }

void Builder::convert(const Ent& e, const Ctx& c) {
    if (e.invisible) return;
    int li; Style st = resolve(e, c, li);
    if (!layers[li].visible) return;
    int sl = -1;
    auto S = [&]() { if (sl < 0) sl = sceneSlot(li); return sl; };
    switch (e.type) {
        case E_LINE: doLine(e, c, S(), st); break;
        case E_LWPOLY: doLwPoly(e, c, S(), st); break;
        case E_POLYLINE: doPolyline(e, c, S(), st); break;
        case E_CIRCLE: doCircle(e, c, S(), st, false); break;
        case E_ARC: doCircle(e, c, S(), st, true); break;
        case E_ELLIPSE: doEllipse(e, c, S(), st); break;
        case E_SPLINE: doSpline(e, c, S(), st); break;
        case E_SOLID: doSolid(e, c, S(), st, false); break;
        case E_3DFACE: doSolid(e, c, S(), st, true); break;
        case E_TEXT: case E_ATTRIB: doText(e, c, S(), st); break;
        case E_MTEXT: doMText(e, c, S(), st); break;
        case E_INSERT: doInsert(e, c, li, st); break;
        case E_DIMENSION: doBlockRef(e.name, {0, 0, 0}, nullptr, c, li, st); break;
        case E_ACADTABLE: doBlockRef(e.name, e.p[0], nullptr, c, li, st); break;
        case E_LEADER: doLeader(e, c, S(), st); break;
        case E_MLEADER: doMLeader(e, c, S(), st); break;
        default: return;
    }
    scene->nEntities++;
}

void Builder::doLine(const Ent& e, const Ctx& c, int sl, const Style& st) {
    V3 a = c.M.apply(e.p[0]), b = c.M.apply(e.p[1]);
    addLine(sl, a, b, st, 0, 0);
    addSnap(sl, a, 1); addSnap(sl, b, 1);
    addSnap(sl, {(a.x + b.x) * .5, (a.y + b.y) * .5, 0}, 2);
}

// Polilinea comun (LWPOLYLINE / POLYLINE 2D-3D) con arcos por bulge y anchos
static void bulgeArc(const PV& A, const PV& B, std::vector<std::pair<double, double>>& out, int (*)(double, double), double scale,
                     const std::function<int(double, double)>& segsFn, double* arcMid) {
    double dx = B.x - A.x, dy = B.y - A.y, ch = std::hypot(dx, dy);
    if (ch < 1e-12) return;
    double th = 4.0 * std::atan(A.bulge);
    double tn = std::tan(th / 2.0);
    if (std::fabs(tn) < 1e-12) return;
    double d = (ch / 2.0) / tn;
    double mx = (A.x + B.x) / 2, my = (A.y + B.y) / 2;
    double cx = mx + (-dy / ch) * d, cy = my + (dx / ch) * d;
    double r = std::hypot(A.x - cx, A.y - cy);
    double a0 = std::atan2(A.y - cy, A.x - cx);
    int n = segsFn(r * scale, std::fabs(th));
    for (int k = 1; k < n; k++) {
        double a = a0 + th * k / n;
        out.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
    }
    double am = a0 + th * 0.5;
    arcMid[0] = cx + r * std::cos(am); arcMid[1] = cy + r * std::sin(am);
}

static void polyCommon(Builder* B, const std::function<int(double, double)>& segsFn, const std::vector<PV>& v, bool closed, double defSw, double defEw,
                       const Ocs& o, const Mat& M, std::vector<V3>& pts, std::vector<double>& segW, std::vector<V3>& snapV, std::vector<V3>& snapM) {
    (void)B;
    size_t n = v.size();
    double sc = M.planarScale();
    size_t segs = closed ? n : n - 1;
    auto W = [&](double x, double y, double z) { return M.apply(o.pt({x, y, z})); };
    for (size_t i = 0; i < segs; i++) {
        const PV& A = v[i]; const PV& Bv = v[(i + 1) % n];
        double sw = A.sw >= 0 ? A.sw : defSw, ew = A.ew >= 0 ? A.ew : defEw;
        std::vector<std::pair<double, double>> mid;
        double am[2] = {0, 0};
        bool arc = std::fabs(A.bulge) > 1e-12;
        if (arc) bulgeArc(A, Bv, mid, nullptr, sc, segsFn, am);
        arc = arc && !mid.empty();
        size_t pieces = mid.size() + 1;
        pts.push_back(W(A.x, A.y, A.z));
        snapV.push_back(pts.back());
        for (size_t k = 0; k < pieces; k++) {
            double t0 = double(k) / pieces, t1 = double(k + 1) / pieces;
            double w0 = sw + (ew - sw) * t0, w1 = sw + (ew - sw) * t1;
            segW.push_back((w0 + w1) * 0.5 * sc);
            if (k + 1 < pieces) pts.push_back(W(mid[k].first, mid[k].second, A.z));
        }
        if (arc) snapM.push_back(W(am[0], am[1], A.z));
        else { V3 a = W(A.x, A.y, A.z), b = W(Bv.x, Bv.y, Bv.z); snapM.push_back({(a.x + b.x) * .5, (a.y + b.y) * .5, 0}); }
    }
    if (!closed) { pts.push_back(W(v[n - 1].x, v[n - 1].y, v[n - 1].z)); snapV.push_back(pts.back()); }
}

void Builder::doLwPoly(const Ent& e, const Ctx& c, int sl, const Style& st) {
    if (e.verts.size() < 2) return;
    Ocs o = makeOcs(e.ext);
    std::vector<PV> v = e.verts;
    for (auto& p : v) p.z = e.p[0].z;
    std::vector<V3> pts, sv, sm; std::vector<double> sw;
    auto fn = [this](double r, double sweep) { return arcSegs(r, sweep); };
    polyCommon(this, fn, v, (e.i70 & 1) != 0, e.d43, e.d43, o, c.M, pts, sw, sv, sm);
    bool any = false; for (double w : sw) if (w > 0) { any = true; break; }
    emitPath(sl, st, pts, any ? &sw : nullptr, (e.i70 & 1) != 0, false);
    for (auto& p : sv) addSnap(sl, p, 1);
    for (auto& p : sm) addSnap(sl, p, 2);
}

void Builder::doPolyline(const Ent& e, const Ctx& c, int sl, const Style& st) {
    auto fn = [this](double r, double sweep) { return arcSegs(r, sweep); };
    if (e.i70 & 64) {   // malla poliface
        std::vector<V3> pos;
        for (auto& v : e.verts) if ((v.flags & 64) && !(v.flags & 128)) pos.push_back(c.M.apply({v.x, v.y, v.z}));
        for (auto& v : e.verts) {
            if (!(v.flags & 128)) continue;
            int idx[4]; int n = 0;
            for (int k = 0; k < 4; k++) { if (v.f[k] != 0) idx[n++] = v.f[k]; }
            for (int k = 0; k < n; k++) {
                int a = idx[k], b = idx[(k + 1) % n];
                if (a < 0 || b < 0) continue;                 // arista invisible
                if (a < 1 || b < 1 || size_t(a) > pos.size() || size_t(b) > pos.size()) continue;
                addLine(sl, pos[a - 1], pos[b - 1], st, 0, 0);
            }
        }
        return;
    }
    if (e.i70 & 16) {   // malla M x N
        int M = e.i71, N = e.i72;
        if (M < 1 || N < 1 || size_t(M) * N > e.verts.size()) return;
        auto P = [&](int i, int j) { const PV& v = e.verts[size_t(i) * N + j]; return c.M.apply({v.x, v.y, v.z}); };
        for (int i = 0; i < M; i++) for (int j = 0; j + 1 < N; j++) addLine(sl, P(i, j), P(i, j + 1), st, 0, 0);
        for (int j = 0; j < N; j++) for (int i = 0; i + 1 < M; i++) addLine(sl, P(i, j), P(i + 1, j), st, 0, 0);
        return;
    }
    std::vector<PV> v;
    for (auto& p : e.verts) if (!(p.flags & 16)) v.push_back(p);       // descartar puntos de control de marco
    if (v.size() < 2) return;
    bool is3d = (e.i70 & 8) != 0;
    Ocs o = is3d ? Ocs() : makeOcs(e.ext);
    if (!is3d) for (auto& p : v) p.z = (p.z == 0 ? e.p[0].z : p.z);
    std::vector<V3> pts, sv, sm; std::vector<double> sw;
    bool closed = (e.i70 & 1) != 0;
    polyCommon(this, fn, v, closed, e.d40, e.d41, o, c.M, pts, sw, sv, sm);
    bool any = false; for (double w : sw) if (w > 0) { any = true; break; }
    emitPath(sl, st, pts, any ? &sw : nullptr, closed, false);
    for (auto& p : sv) addSnap(sl, p, 1);
    for (auto& p : sm) addSnap(sl, p, 2);
}

void Builder::doCircle(const Ent& e, const Ctx& c, int sl, const Style& st, bool arc) {
    double r = e.d40;
    if (!(r > 0)) return;
    Ocs o = makeOcs(e.ext);
    double a0 = 0, a1 = 2 * kPi;
    if (arc) {
        a0 = e.a50 * kDeg; a1 = e.a51 * kDeg;
        while (a1 <= a0) a1 += 2 * kPi;
        if (a1 - a0 > 2 * kPi) a1 = a0 + 2 * kPi;
    }
    double sweep = a1 - a0;
    int n = arcSegs(r * c.M.planarScale(), sweep);
    std::vector<V3> pts;
    int cnt = arc ? n + 1 : n;
    pts.reserve(cnt);
    for (int k = 0; k < cnt; k++) {
        double a = a0 + sweep * k / n;
        pts.push_back(c.M.apply(o.pt({e.p[0].x + r * std::cos(a), e.p[0].y + r * std::sin(a), e.p[0].z})));
    }
    emitPath(sl, st, pts, nullptr, !arc, false);
    if (arc) {
        addSnap(sl, pts.front(), 1); addSnap(sl, pts.back(), 1);
        double am = a0 + sweep * 0.5;
        addSnap(sl, c.M.apply(o.pt({e.p[0].x + r * std::cos(am), e.p[0].y + r * std::sin(am), e.p[0].z})), 2);
    }
}

void Builder::doEllipse(const Ent& e, const Ctx& c, int sl, const Style& st) {
    V3 maj = e.p[1];
    double ratio = e.d40;
    double mlen = std::sqrt(maj.x*maj.x + maj.y*maj.y + maj.z*maj.z);
    if (mlen < 1e-12 || ratio <= 0) return;
    V3 nrm = norm(e.ext);
    V3 mn = cross(nrm, maj); mn = {mn.x * ratio, mn.y * ratio, mn.z * ratio};
    double t0 = e.d41, t1 = e.d42;
    bool full = (std::fabs(t1 - t0) < 1e-9) || (std::fabs(t1 - t0 - 2 * kPi) < 1e-6);
    if (full) { t0 = 0; t1 = 2 * kPi; }
    while (t1 <= t0) t1 += 2 * kPi;
    double sweep = t1 - t0;
    int n = arcSegs(mlen * c.M.planarScale(), sweep);
    std::vector<V3> pts; int cnt = full ? n : n + 1;
    for (int k = 0; k < cnt; k++) {
        double t = t0 + sweep * k / n;
        pts.push_back(c.M.apply({e.p[0].x + maj.x*std::cos(t) + mn.x*std::sin(t), e.p[0].y + maj.y*std::cos(t) + mn.y*std::sin(t), e.p[0].z}));
    }
    emitPath(sl, st, pts, nullptr, full, false);
    if (!full) { addSnap(sl, pts.front(), 1); addSnap(sl, pts.back(), 1); }
}

// ---- NURBS
static int findSpan(int n, int p, double u, const std::vector<double>& U) {
    if (u >= U[n + 1]) return n;
    if (u <= U[p]) return p;
    int lo = p, hi = n + 1, mid = (lo + hi) / 2;
    while (u < U[mid] || u >= U[mid + 1]) { if (u < U[mid]) hi = mid; else lo = mid; mid = (lo + hi) / 2; }
    return mid;
}
static void basisFuns(int span, double u, int p, const std::vector<double>& U, double* N) {
    double left[16], right[16]; N[0] = 1.0;
    for (int j = 1; j <= p; j++) {
        left[j] = u - U[span + 1 - j]; right[j] = U[span + j] - u; double saved = 0;
        for (int r = 0; r < j; r++) {
            double den = right[r + 1] + left[j - r];
            double temp = den != 0 ? N[r] / den : 0;
            N[r] = saved + right[r + 1] * temp; saved = left[j - r] * temp;
        }
        N[j] = saved;
    }
}

void Builder::doSpline(const Ent& e, const Ctx& c, int sl, const Style& st) {
    std::vector<V3> pts;
    int p = std::min(9, std::max(1, e.i71));
    int nc = int(e.ctrl.size());
    if (nc >= p + 1) {
        std::vector<double> U = e.knots;
        if (int(U.size()) != nc + p + 1) {
            U.assign(nc + p + 1, 0.0);
            for (int i = 0; i < nc + p + 1; i++) U[i] = i <= p ? 0.0 : (i >= nc ? double(nc - p) : double(i - p));
        }
        bool rat = int(e.weights.size()) == nc;
        double u0 = U[p], u1 = U[nc];
        if (u1 > u0) {
            double len = 0;
            for (int i = 1; i < nc; i++) len += std::hypot(e.ctrl[i].x - e.ctrl[i-1].x, e.ctrl[i].y - e.ctrl[i-1].y);
            int S = std::min(4000, std::max(24, nc * 10));
            S = std::max(S, arcSegs(len * c.M.planarScale() * 0.3, kPi));
            S = std::min(S, 6000);
            for (int k = 0; k <= S; k++) {
                double u = u0 + (u1 - u0) * k / S;
                int span = findSpan(nc - 1, p, u, U);
                double N[16]; basisFuns(span, u, p, U, N);
                double x = 0, y = 0, z = 0, w = 0;
                for (int i = 0; i <= p; i++) {
                    int idx = span - p + i; double wt = rat ? e.weights[idx] : 1.0; double b = N[i] * wt;
                    x += b * e.ctrl[idx].x; y += b * e.ctrl[idx].y; z += b * e.ctrl[idx].z; w += b;
                }
                if (w == 0) continue;
                pts.push_back(c.M.apply({x / w, y / w, z / w}));
            }
        }
    }
    if (pts.size() < 2) {
        const std::vector<V3>& src = e.fit.size() >= 2 ? e.fit : e.ctrl;
        if (e.fit.size() >= 3) {      // Catmull-Rom por los puntos de ajuste
            int n = int(e.fit.size());
            for (int i = 0; i + 1 < n; i++) {
                V3 P0 = e.fit[std::max(0, i - 1)], P1 = e.fit[i], P2 = e.fit[i + 1], P3 = e.fit[std::min(n - 1, i + 2)];
                for (int k = 0; k < 10; k++) {
                    double t = k / 10.0, t2 = t * t, t3 = t2 * t;
                    V3 q;
                    q.x = 0.5 * ((2*P1.x) + (-P0.x + P2.x)*t + (2*P0.x - 5*P1.x + 4*P2.x - P3.x)*t2 + (-P0.x + 3*P1.x - 3*P2.x + P3.x)*t3);
                    q.y = 0.5 * ((2*P1.y) + (-P0.y + P2.y)*t + (2*P0.y - 5*P1.y + 4*P2.y - P3.y)*t2 + (-P0.y + 3*P1.y - 3*P2.y + P3.y)*t3);
                    q.z = P1.z;
                    pts.push_back(c.M.apply(q));
                }
            }
            pts.push_back(c.M.apply(e.fit.back()));
        } else for (auto& q : src) pts.push_back(c.M.apply(q));
    }
    if (pts.size() < 2) return;
    emitPath(sl, st, pts, nullptr, false, false);
    addSnap(sl, pts.front(), 1); addSnap(sl, pts.back(), 1);
}

void Builder::doSolid(const Ent& e, const Ctx& c, int sl, const Style& st, bool face) {
    Ocs o = face ? Ocs() : makeOcs(e.ext);
    V3 w[4];
    for (int i = 0; i < 4; i++) { V3 q = e.p[i]; if (!face) q.z = e.p[0].z; w[i] = c.M.apply(o.pt(q)); }
    bool tri = std::fabs(w[3].x - w[2].x) < 1e-12 && std::fabs(w[3].y - w[2].y) < 1e-12;
    if (!face) {
        // orden "bow-tie" de SOLID: 1-2-4-3
        if (tri) addTri(sl, w[0], w[1], w[2], st.col);
        else { addTri(sl, w[0], w[1], w[3], st.col); addTri(sl, w[0], w[3], w[2], st.col); }
        return;
    }
    int flags = e.i70;
    for (int k = 0; k < 4; k++) {
        if (flags & (1 << k)) continue;
        int a = k, b = (k + 1) % 4;
        if (tri && k == 2) { b = 0; }
        if (tri && k == 3) continue;
        addLine(sl, w[a], w[b], st, 0, 0);
    }
}

// ---------------------------------------------------------------- texto
double Builder::lineWidth(const std::vector<Glyph>& g, double em, double wf) const {
    const FontData& F = font();
    double w = 0;
    for (auto& ch : g) { int gi = F.glyphIndex(ch.cp); w += (gi >= 0 ? F.adv[gi] : 0.55f); }
    return w * em * wf;
}

void Builder::decodeSimple(const std::string& s, std::vector<Glyph>& out) const {
    std::vector<uint32_t> cp; appendUtf8Decode(s, cp);
    size_t n = cp.size();
    for (size_t i = 0; i < n; i++) {
        uint32_t ch = cp[i];
        if (ch == '%' && i + 2 < n + 0 && cp[i + 1] == '%') {
            uint32_t d = cp[i + 2];
            if (d == 'c' || d == 'C') { out.push_back({0xD8, 0, false}); i += 2; continue; }
            if (d == 'd' || d == 'D') { out.push_back({0xB0, 0, false}); i += 2; continue; }
            if (d == 'p' || d == 'P') { out.push_back({0xB1, 0, false}); i += 2; continue; }
            if (d == '%') { out.push_back({'%', 0, false}); i += 2; continue; }
            if (d == 'u' || d == 'U' || d == 'o' || d == 'O' || d == 'k' || d == 'K') { i += 2; continue; }
            if (d >= '0' && d <= '9' && i + 4 < n + 1) {
                int v = 0, k = 0; size_t j = i + 2;
                while (j < n && k < 3 && cp[j] >= '0' && cp[j] <= '9') { v = v * 10 + int(cp[j] - '0'); j++; k++; }
                out.push_back({uint32_t(v), 0, false}); i = j - 1; continue;
            }
        }
        if (ch == '\\' && i + 6 < n + 0 && (cp[i + 1] == 'U' || cp[i + 1] == 'u') && cp[i + 2] == '+') {
            uint32_t v = 0; bool ok = true;
            for (int k = 0; k < 4; k++) {
                uint32_t h = cp[i + 3 + k]; int d;
                if (h >= '0' && h <= '9') d = int(h - '0'); else if (h >= 'a' && h <= 'f') d = int(h - 'a' + 10);
                else if (h >= 'A' && h <= 'F') d = int(h - 'A' + 10); else { ok = false; break; }
                v = v * 16 + d;
            }
            if (ok) { out.push_back({v, 0, false}); i += 6; continue; }
        }
        if (ch == '\n' || ch == '\r') continue;
        out.push_back({ch, 0, false});
    }
}

void Builder::parseMText(const std::string& s, std::vector<std::vector<Glyph>>& lines) const {
    std::vector<uint32_t> cp; appendUtf8Decode(s, cp);
    size_t n = cp.size();
    std::vector<Glyph> cur;
    uint32_t col = 0; bool hasCol = false;
    std::vector<std::pair<bool, uint32_t>> stack;
    auto push = [&](uint32_t c) { cur.push_back({c, col, hasCol}); };
    auto hexv = [](uint32_t h) { return (h >= '0' && h <= '9') ? int(h - '0') : (h >= 'a' && h <= 'f') ? int(h - 'a' + 10) : (h >= 'A' && h <= 'F') ? int(h - 'A' + 10) : -1; };
    for (size_t i = 0; i < n; i++) {
        uint32_t c = cp[i];
        if (c == '\\' && i + 1 < n) {
            uint32_t d = cp[i + 1];
            switch (d) {
                case 'P': case 'p': if (d == 'p') { while (i < n && cp[i] != ';') i++; break; }
                    lines.push_back(cur); cur.clear(); i++; break;
                case 'N': lines.push_back(cur); cur.clear(); i++; break;
                case '\\': case '{': case '}': push(d); i++; break;
                case '~': push(' '); i++; break;
                case 'L': case 'l': case 'O': case 'o': case 'K': case 'k': i++; break;
                case 'U': case 'u':
                    if (i + 2 < n && cp[i + 2] == '+') {
                        uint32_t v = 0; bool ok = i + 6 < n;
                        for (int k = 0; ok && k < 4; k++) { int h = hexv(cp[i + 3 + k]); if (h < 0) ok = false; else v = v * 16 + h; }
                        if (ok) { push(v); i += 6; break; }
                    }
                    i++; break;
                case 'C': case 'c': {
                    size_t j = i + 2; uint32_t v = 0; bool any = false;
                    while (j < n && cp[j] >= '0' && cp[j] <= '9') { v = v * 10 + (cp[j] - '0'); j++; any = true; }
                    if (any) {
                        if (d == 'C') { int a = int(v); if (a >= 1 && a <= 255) { uint32_t rgb = aciRGB(a); hasCol = true;
                            col = (a == 7) ? rgba(255, 255, 255, 254) : rgba((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255); } else hasCol = false; }
                        else { hasCol = true; col = rgba(int(v & 255), int((v >> 8) & 255), int((v >> 16) & 255), 255); }
                    }
                    while (j < n && cp[j] != ';') j++;
                    i = j; break; }
                case 'S': {
                    size_t j = i + 2; std::vector<uint32_t> num, den; bool inDen = false;
                    while (j < n && cp[j] != ';') {
                        if (!inDen && (cp[j] == '^' || cp[j] == '#' || cp[j] == '/')) inDen = true;
                        else if (cp[j] == '\\' && j + 1 < n) { (inDen ? den : num).push_back(cp[j + 1]); j++; }
                        else (inDen ? den : num).push_back(cp[j]);
                        j++;
                    }
                    for (auto x : num) push(x);
                    if (!den.empty()) { push('/'); for (auto x : den) push(x); }
                    i = j; break; }
                case 'f': case 'F': case 'H': case 'W': case 'Q': case 'T': case 'A': case 'h': case 'w': case 'q': case 't': case 'a':
                    { size_t j = i + 2; while (j < n && cp[j] != ';') j++; i = j; break; }
                default: i++; break;
            }
            continue;
        }
        if (c == '{') { stack.push_back({hasCol, col}); continue; }
        if (c == '}') { if (!stack.empty()) { hasCol = stack.back().first; col = stack.back().second; stack.pop_back(); } continue; }
        if (c == '%' && i + 2 < n && cp[i + 1] == '%') {
            uint32_t d = cp[i + 2];
            if (d == 'c' || d == 'C') { push(0xD8); i += 2; continue; }
            if (d == 'd' || d == 'D') { push(0xB0); i += 2; continue; }
            if (d == 'p' || d == 'P') { push(0xB1); i += 2; continue; }
        }
        if (c == '\n') { lines.push_back(cur); cur.clear(); continue; }
        if (c == '\r') continue;
        push(c);
    }
    lines.push_back(cur);
}

void Builder::emitGlyphs(int sl, const Style& st, const Ctx& c, const Ocs& o, const std::vector<Glyph>& g,
                         double ox, double oy, double oz, double rot, double em, double wf, double obl, double lx, double ly) {
    FontData& F = font();
    if (!F.ready) return;
    double cr = std::cos(rot), sr = std::sin(rot), to = std::tan(obl);
    double Xx = cr, Xy = sr, Yx = -sr + cr * to, Yy = cr + sr * to;
    V3 xv = c.M.dir(o.dir2(Xx, Xy)), yv = c.M.dir(o.dir2(Yx, Yy));
    float sx = float(em * wf / F.fontPx), sy = float(em / F.fontPx);
    double x = lx;
    for (auto& ch : g) {
        int gi = F.glyphIndex(ch.cp);
        double adv = (gi >= 0 ? F.adv[gi] : 0.55) * em * wf;
        if (gi >= 0 && ch.cp != ' ' && ch.cp != 0xA0) {
            V3 p = c.M.apply(o.pt({ox + Xx * x + Yx * ly, oy + Xy * x + Yy * ly, oz}));
            if (okPt(p.x, p.y)) {
                TextD t; t.ox = p.x; t.oy = p.y;
                t.xx = float(xv.x) * sx; t.xy = float(xv.y) * sx; t.yx = float(yv.x) * sy; t.yy = float(yv.y) * sy;
                t.glyph = float(gi); t.col = ch.hasCol ? ch.col : st.col;
                scene->layers[sl].texts.push_back(t); scene->nTexts++;
                track(p.x, p.y);
            }
        }
        x += adv;
    }
}

void Builder::doText(const Ent& e, const Ctx& c, int sl, const Style& st) {
    if (e.type == E_ATTRIB && (e.i70 & 1)) return;           // atributo invisible
    std::vector<Glyph> g; decodeSimple(e.text, g);
    if (g.empty() || e.d40 <= 0) return;
    const FontData& F = font(); if (!F.ready) return;
    double h = e.d40, wf = e.d41 > 0 ? e.d41 : 1.0;
    double rot = e.a50 * kDeg, obl = e.a51 * kDeg;
    int hj = e.i72, vj = (e.type == E_ATTRIB) ? e.i74 : e.i73;
    double em = h / F.capH;
    Ocs o = makeOcs(e.ext);
    double W = lineWidth(g, em, wf);
    V3 pos = e.p[0]; double lx = 0, ly = 0;
    if (hj == 3 || hj == 5) {
        double dx = e.p[1].x - e.p[0].x, dy = e.p[1].y - e.p[0].y, dist = std::hypot(dx, dy);
        if (dist > 1e-12 && W > 1e-12) {
            rot = std::atan2(dy, dx);
            if (hj == 3) { double s = dist / W; em *= s; h *= s; } else wf *= dist / W;
            W = dist;
        }
        if (vj == 1) ly = 0.21 * em; else if (vj == 2) ly = -h / 2; else if (vj == 3) ly = -h;
    } else {
        if ((hj != 0 || vj != 0) && (e.has11 || e.type == E_ATTRIB)) pos = e.p[1];
        if (hj == 1 || hj == 4) lx = -W / 2; else if (hj == 2) lx = -W;
        if (hj == 4) ly = -h / 2;
        else if (vj == 1) ly = 0.21 * em; else if (vj == 2) ly = -h / 2; else if (vj == 3) ly = -h;
    }
    emitGlyphs(sl, st, c, o, g, pos.x, pos.y, pos.z, rot, em, wf, obl, lx, ly);
}

void Builder::doMText(const Ent& e, const Ctx& c, int sl, const Style& st) {
    const FontData& F = font(); if (!F.ready) return;
    double h = e.d40; if (h <= 0) return;
    std::string full = e.chunks + e.text;
    std::vector<std::vector<Glyph>> raw; parseMText(full, raw);
    double em = h / F.capH;
    double refW = e.d41 > 0 ? e.d41 : 0;
    std::vector<std::vector<Glyph>> lines;
    for (auto& ln : raw) {
        if (refW <= 0 || lineWidth(ln, em, 1.0) <= refW) { lines.push_back(ln); continue; }
        std::vector<Glyph> cur; size_t lastSp = std::string::npos;
        for (size_t i = 0; i < ln.size(); i++) {
            cur.push_back(ln[i]);
            if (ln[i].cp == ' ') lastSp = cur.size() - 1;
            if (lineWidth(cur, em, 1.0) > refW && cur.size() > 1) {
                if (lastSp != std::string::npos && lastSp > 0) {
                    std::vector<Glyph> head(cur.begin(), cur.begin() + lastSp), tail(cur.begin() + lastSp + 1, cur.end());
                    lines.push_back(head); cur = tail; lastSp = std::string::npos;
                } else { Glyph last = cur.back(); cur.pop_back(); lines.push_back(cur); cur.clear(); cur.push_back(last); }
            }
        }
        lines.push_back(cur);
    }
    while (!lines.empty() && lines.back().empty()) lines.pop_back();
    if (lines.empty()) return;
    double rot = e.has11 ? std::atan2(e.p[1].y, e.p[1].x) : e.a50 * kDeg;
    int att = (e.i71 >= 1 && e.i71 <= 9) ? e.i71 : 1;
    int colA = (att - 1) % 3, rowA = (att - 1) / 3;
    double pitch = h * 5.0 / 3.0 * (e.d44 > 0 ? e.d44 : 1.0);
    size_t nl = lines.size();
    double H = h + (nl - 1) * pitch, maxW = 0;
    std::vector<double> widths(nl);
    for (size_t i = 0; i < nl; i++) { widths[i] = lineWidth(lines[i], em, 1.0); maxW = std::max(maxW, widths[i]); }
    double boxW = refW > 0 ? refW : maxW;
    double base = colA == 0 ? 0 : colA == 1 ? -boxW / 2 : -boxW;
    double y1 = rowA == 0 ? -h : rowA == 1 ? H / 2 - h : (nl - 1) * pitch;
    Ocs o;
    for (size_t i = 0; i < nl; i++) {
        double w = widths[i];
        double x = base + (colA == 0 ? 0 : colA == 1 ? (boxW - w) / 2 : boxW - w);
        emitGlyphs(sl, st, c, o, lines[i], e.p[0].x, e.p[0].y, e.p[0].z, rot, em, 1.0, 0.0, x, y1 - double(i) * pitch);
    }
}

// ---------------------------------------------------------------- bloques
void Builder::doBlockRef(const std::string& name, const V3& pos, const Ent* e, const Ctx& c, int li, const Style& st) {
    (void)e;
    if (c.depth >= 8) return;
    auto it = blocks.find(up(name));
    if (it == blocks.end()) return;
    const Block& b = it->second;
    Ctx n;
    n.M = c.M * mTranslate(pos.x - b.base.x, pos.y - b.base.y, pos.z - b.base.z);
    n.insLayer = li; n.inBlock = true; n.depth = c.depth + 1;
    n.insCol = st.col; n.insAci = st.aci; n.insLw = st.lw; n.insPat = st.pat;
    for (const Ent& ch : b.ents) convert(ch, n);
}

void Builder::doInsert(const Ent& e, const Ctx& c, int li, const Style& st) {
    if (c.depth < 8) {
        auto it = blocks.find(up(e.name));
        if (it != blocks.end()) {
            const Block& b = it->second;
            double sx = e.d41 == 0 ? 1 : e.d41, sy = e.d42 == 0 ? 1 : e.d42, sz = e.d43 == 0 ? 1 : e.d43;
            double rot = e.a50 * kDeg, cr = std::cos(rot), sr = std::sin(rot);
            Ocs o = makeOcs(e.ext);
            Mat O = o.ident ? Mat() : mCols(o.ax, o.ay, o.n);
            int cols = std::max(1, e.i70), rows = std::max(1, e.i71);
            if (double(cols) * rows > 20000) { cols = 1; rows = 1; }
            Mat RS = mCols({cr * sx, sr * sx, 0}, {-sr * sy, cr * sy, 0}, {0, 0, sz});
            Mat TB = mTranslate(-b.base.x, -b.base.y, -b.base.z);
            for (int r = 0; r < rows; r++) for (int k = 0; k < cols; k++) {
                double offx = k * e.d44, offy = r * e.d45;
                double ax = offx * cr - offy * sr, ay = offx * sr + offy * cr;
                Mat T = mTranslate(e.p[0].x + ax, e.p[0].y + ay, e.p[0].z);
                Ctx n;
                n.M = c.M * O * T * RS * TB;
                n.insLayer = li; n.inBlock = true; n.depth = c.depth + 1;
                n.insCol = st.col; n.insAci = st.aci; n.insLw = st.lw; n.insPat = st.pat;
                for (const Ent& ch : b.ents) convert(ch, n);
            }
        }
    }
    for (const Ent& a : e.kids) if (a.type == E_ATTRIB) convert(a, c);   // atributos: mismo sistema que el INSERT
}

// ---------------------------------------------------------------- directrices
void Builder::arrowHead(int sl, const V3& tip, const V3& toward, double size, const Style& st) {
    double dx = toward.x - tip.x, dy = toward.y - tip.y, l = std::hypot(dx, dy);
    if (l < 1e-12 || size <= 0) return;
    dx /= l; dy /= l;
    V3 b1{tip.x + dx * size + (-dy) * size / 6, tip.y + dy * size + dx * size / 6, 0};
    V3 b2{tip.x + dx * size - (-dy) * size / 6, tip.y + dy * size - dx * size / 6, 0};
    addTri(sl, tip, b1, b2, st.col);
}

void Builder::doLeader(const Ent& e, const Ctx& c, int sl, const Style& st) {
    std::vector<V3> v;
    bool anyNZ = false;
    for (auto& p : e.lpts) if (p.x != 0 || p.y != 0) anyNZ = true;
    for (auto& p : e.lpts) { if (anyNZ && p.x == 0 && p.y == 0) continue; if (okPt(p.x, p.y)) v.push_back(c.M.apply(p)); }
    if (v.size() < 2) return;
    emitPath(sl, st, v, nullptr, false, false);
    if (e.i71 != 0) arrowHead(sl, v[0], v[1], dimAsz * dimScale * std::max(1e-9, c.M.planarScale()), st);
}

void Builder::doMLeader(const Ent& e, const Ctx& c, int sl, const Style& st) {
    if (!e.ml) return;
    const MLData& m = *e.ml;
    double asz = m.arrow > 0 ? m.arrow : dimAsz * dimScale;
    for (auto& ln : m.lines) {
        std::vector<V3> v;
        bool anyNZ = false; for (auto& p : ln) if (p.x != 0 || p.y != 0) anyNZ = true;
        for (auto& p : ln) { if (anyNZ && p.x == 0 && p.y == 0) continue; if (okPt(p.x, p.y)) v.push_back(c.M.apply(p)); }
        if (v.size() < 2) continue;
        emitPath(sl, st, v, nullptr, false, false);
        arrowHead(sl, v[0], v[1], asz * c.M.planarScale(), st);
    }
    for (auto& L : m.leaders) {
        if (!L.hasLanding || L.dogLen <= 0) continue;
        V3 a = c.M.apply(L.landing);
        V3 b = c.M.apply({L.landing.x + L.dogDir.x * L.dogLen, L.landing.y + L.dogDir.y * L.dogLen, L.landing.z});
        addLine(sl, a, b, st, 0, 0);
    }
    if (m.hasText && !m.mtext.empty() && m.charH > 0) {
        Ent t; t.type = E_MTEXT; t.p[0] = m.textPos; t.d40 = m.charH; t.d41 = m.width; t.text = m.mtext;
        t.i71 = m.attach; t.a50 = m.rot * 180.0 / kPi;
        Ctx cc = c; doMText(t, cc, sl, st);
    }
}

}  // namespace chv
