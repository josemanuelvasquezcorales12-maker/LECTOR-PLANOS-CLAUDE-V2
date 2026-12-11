#pragma once
#include "dxf.h"

namespace chv {

struct Ocs {
    V3 ax{1, 0, 0}, ay{0, 1, 0}, n{0, 0, 1}; bool ident = true;
    V3 pt(const V3& p) const {
        if (ident) return p;
        return { ax.x*p.x + ay.x*p.y + n.x*p.z, ax.y*p.x + ay.y*p.y + n.y*p.z, ax.z*p.x + ay.z*p.y + n.z*p.z };
    }
    V3 dir2(double x, double y) const { return pt({x, y, 0}); }
};

struct Style { uint32_t col; int aci; float lw; int pat; double ltscale; };

struct Ctx {
    Mat M; int insLayer = 0; bool inBlock = false; int depth = 0;
    uint32_t insCol = 0; int insAci = 7; float insLw = 0; int insPat = 0;
};

struct Glyph { uint32_t cp; uint32_t col; bool hasCol; };

class Builder {
public:
    explicit Builder(Scene* s);

    // tablas
    std::vector<LayerInfo> layers; std::unordered_map<std::string, int> layerMap;
    std::vector<LType> ltypes; std::unordered_map<std::string, int> ltMap;
    std::unordered_map<std::string, Block> blocks;
    double globalLt = 1, dimAsz = 0.18, dimScale = 1, diag = 1e5;
    bool extValid = false;
    std::vector<SnapD> snapsD;
    Scene* scene;

    int layerIndex(const std::string& name);               // crea si no existe
    int findLayer(const std::string& name) const;
    int patternIndex(const std::string& name) const;       // 0 = continuo
    bool layerVisible(int li) const { return li < 0 ? true : layers[li].visible; }
    void finishTables();

    // conversion
    void convertTop(const Ent& e);                          // espacio modelo
    void convert(const Ent& e, const Ctx& c);
    Ctx rootCtx() const;

    // salida
    void finalizeScene(Progress* prog);

private:
    std::vector<int> slot_;                                 // capa DXF -> capa escena
    double bminx_ = 1e300, bminy_ = 1e300, bmaxx_ = -1e300, bmaxy_ = -1e300;
    int zeroLayer_ = 0;

    int sceneSlot(int li);
    Style resolve(const Ent& e, const Ctx& c, int& effLayer) const;
    static uint32_t rgba(int r, int g, int b, int a = 255) { return uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | (uint32_t(a) << 24); }
    uint32_t aciColor(int aci) const;
    void track(double x, double y);
    bool okPt(double x, double y) const { return std::isfinite(x) && std::isfinite(y) && std::fabs(x) < 1e13 && std::fabs(y) < 1e13; }

    void addLine(int sl, const V3& a, const V3& b, const Style& st, double ww, double phaseWorld);
    void addTri(int sl, const V3& a, const V3& b, const V3& c, uint32_t col);
    void addSnap(int sl, const V3& p, uint8_t type);
    void emitPath(int sl, const Style& st, const std::vector<V3>& pts, const std::vector<double>* segW, bool closed, bool snaps);

    Ocs makeOcs(const V3& n) const;
    int arcSegs(double rWorld, double sweep) const;

    void doLine(const Ent& e, const Ctx& c, int sl, const Style& st);
    void doLwPoly(const Ent& e, const Ctx& c, int sl, const Style& st);
    void doPolyline(const Ent& e, const Ctx& c, int sl, const Style& st);
    void doCircle(const Ent& e, const Ctx& c, int sl, const Style& st, bool arc);
    void doEllipse(const Ent& e, const Ctx& c, int sl, const Style& st);
    void doSpline(const Ent& e, const Ctx& c, int sl, const Style& st);
    void doSolid(const Ent& e, const Ctx& c, int sl, const Style& st, bool face);
    void doText(const Ent& e, const Ctx& c, int sl, const Style& st);
    void doMText(const Ent& e, const Ctx& c, int sl, const Style& st);
    void doInsert(const Ent& e, const Ctx& c, int li, const Style& st);
    void doBlockRef(const std::string& name, const V3& pos, const Ent* e, const Ctx& c, int li, const Style& st);
    void doLeader(const Ent& e, const Ctx& c, int sl, const Style& st);
    void doMLeader(const Ent& e, const Ctx& c, int sl, const Style& st);
    void arrowHead(int sl, const V3& tip, const V3& toward, double size, const Style& st);

    // texto
    void emitGlyphs(int sl, const Style& st, const Ctx& c, const Ocs& o, const std::vector<Glyph>& g,
                    double ox, double oy, double oz, double rot, double em, double wf, double obl, double lx, double ly);
    double lineWidth(const std::vector<Glyph>& g, double em, double wf) const;
    void decodeSimple(const std::string& s, std::vector<Glyph>& out) const;
    void parseMText(const std::string& s, std::vector<std::vector<Glyph>>& lines) const;
};

}  // namespace chv
