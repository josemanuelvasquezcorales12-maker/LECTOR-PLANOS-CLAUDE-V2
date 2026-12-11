// Parser DXF en streaming + constructor de escena (aplanado de bloques, teselado, texto)
#pragma once
#include "common.h"
#include "font.h"
#include <string_view>
#include <functional>
#include <map>

namespace chv {

enum EType { E_NONE, E_LINE, E_LWPOLY, E_POLYLINE, E_VERTEX, E_SEQEND, E_CIRCLE, E_ARC, E_ELLIPSE,
             E_SPLINE, E_SOLID, E_3DFACE, E_TEXT, E_MTEXT, E_ATTRIB, E_ATTDEF, E_INSERT,
             E_DIMENSION, E_ACADTABLE, E_LEADER, E_MLEADER, E_OTHER };

struct PV { double x = 0, y = 0, z = 0, bulge = 0, sw = -1, ew = -1; int flags = 0; int f[4] = {0, 0, 0, 0}; };

struct MLData {
    std::vector<std::vector<V3>> lines;            // puntos de cada linea guia
    struct Leader { V3 landing; V3 dogDir; double dogLen = 0; bool hasLanding = false; size_t firstLine = 0, nLines = 0; };
    std::vector<Leader> leaders;
    V3 textPos; bool hasText = false;
    double charH = 0, arrow = 0, rot = 0, width = 0, scale = 1;
    int attach = 1;
    std::string mtext;
    int state = 0;                                   // 0 nada,1 contexto,2 leader,3 linea
};

struct Ent {
    EType type = E_NONE;
    int layer = -1;
    int aci = 256; int64_t tc = -1; int lw = -1; std::string ltype;
    double ltscale = 1; bool invisible = false; int space = 0;
    V3 ext{0, 0, 1};
    V3 p[4]; bool gotP0 = false;
    double d40 = 0, d41 = 0, d42 = 0, d43 = 0, d44 = 0, d45 = 0;
    double a50 = 0, a51 = 0; bool has50 = false, has11 = false;
    int i70 = 0, i71 = 0, i72 = 0, i73 = 0, i74 = 0, i66 = 0, i76 = 0;
    std::string name, text, chunks;
    std::vector<PV> verts;
    std::vector<double> knots, weights; std::vector<V3> ctrl, fit, lpts;
    std::vector<Ent> kids;
    std::shared_ptr<MLData> ml;
};

struct LayerInfo {
    std::string name; int aci = 7; int64_t tc = -1; int lw = -3; std::string ltype;
    bool visible = true; int pat = 0;
};
struct LType { std::string name; int n = 0; double total = 0; double el[6] = {0, 0, 0, 0, 0, 0}; };

struct Block { std::string name; V3 base; std::vector<Ent> ents; };

struct Progress {
    std::atomic<int> percent{0};
    std::atomic<bool> cancel{false};
    std::mutex m; std::string stage;
    void setStage(const std::string& s) { std::lock_guard<std::mutex> l(m); stage = s; }
    std::string getStage() { std::lock_guard<std::mutex> l(m); return stage; }
};

// Carga un DXF ASCII a una escena lista para subir a GPU. Devuelve false y err si falla.
bool loadDxfFile(const std::string& path, Scene& scene, Progress& prog, std::string& err);

// Implementado en builder.cpp / finalize.cpp
class Builder;

}  // namespace chv
