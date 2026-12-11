#include "builder.h"
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace chv {

namespace {

double toD(std::string_view s) {
    const char* p = s.data(); const char* e = p + s.size();
    while (p < e && (*p == ' ' || *p == '\t')) p++;
    bool neg = false;
    if (p < e && (*p == '-' || *p == '+')) { neg = *p == '-'; p++; }
    uint64_t mant = 0; int nd = 0, ex10 = 0;
    while (p < e && *p >= '0' && *p <= '9') { if (nd < 18) { mant = mant * 10 + (*p - '0'); nd++; } else ex10++; p++; }
    if (p < e && *p == '.') {
        p++;
        while (p < e && *p >= '0' && *p <= '9') { if (nd < 18) { mant = mant * 10 + (*p - '0'); nd++; ex10--; } p++; }
    }
    if (p < e && (*p == 'e' || *p == 'E' || *p == 'd' || *p == 'D')) {
        p++; bool en = false;
        if (p < e && (*p == '-' || *p == '+')) { en = *p == '-'; p++; }
        int ex = 0; while (p < e && *p >= '0' && *p <= '9') { ex = std::min(400, ex * 10 + (*p - '0')); p++; }
        ex10 += en ? -ex : ex;
    }
    double r = double(mant);
    if (ex10 > 0) r *= std::pow(10.0, ex10); else if (ex10 < 0) r /= std::pow(10.0, -ex10);
    return neg ? -r : r;
}
int64_t toI(std::string_view s) {
    const char* p = s.data(); const char* e = p + s.size();
    while (p < e && (*p == ' ' || *p == '\t')) p++;
    bool neg = false; if (p < e && (*p == '-' || *p == '+')) { neg = *p == '-'; p++; }
    int64_t v = 0; while (p < e && *p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    if (p < e && *p == '.') return int64_t(toD(s));
    return neg ? -v : v;
}
std::string trimS(std::string_view s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return std::string(s.substr(a, b - a));
}

struct Reader {
    const char* base; const char* p; const char* e;
    int code = -1; std::string_view val; bool eof = false;
    Reader(const char* b, size_t n) : base(b), p(b), e(b + n) {}
    bool next() {
        if (p >= e) { eof = true; code = -1; val = {}; return false; }
        const char* ls = p; while (p < e && *p != '\n') p++;
        const char* le = p; if (p < e) p++;
        if (le > ls && le[-1] == '\r') le--;
        code = int(toI(std::string_view(ls, le - ls)));
        if (p >= e) { eof = true; val = {}; return false; }
        const char* vs = p; while (p < e && *p != '\n') p++;
        const char* ve = p; if (p < e) p++;
        if (ve > vs && ve[-1] == '\r') ve--;
        val = std::string_view(vs, ve - vs);
        return true;
    }
    size_t offset() const { return size_t(p - base); }
};

struct Parser {
    Reader r; Builder& B; Progress& prog; size_t total;
    std::string err;
    Parser(const char* b, size_t n, Builder& bb, Progress& pg) : r(b, n), B(bb), prog(pg), total(n) {}

    bool atZero(const char* name) const { return r.code == 0 && r.val == name; }
    void tick() { if (total) prog.percent = int(std::min<size_t>(95, r.offset() * 95 / total)); }

    void setType(Ent& e, std::string_view t) {
        if (t == "LINE") e.type = E_LINE; else if (t == "LWPOLYLINE") e.type = E_LWPOLY;
        else if (t == "POLYLINE") e.type = E_POLYLINE; else if (t == "VERTEX") e.type = E_VERTEX;
        else if (t == "SEQEND") e.type = E_SEQEND; else if (t == "CIRCLE") e.type = E_CIRCLE;
        else if (t == "ARC") e.type = E_ARC; else if (t == "ELLIPSE") e.type = E_ELLIPSE;
        else if (t == "SPLINE") e.type = E_SPLINE; else if (t == "SOLID" || t == "TRACE") e.type = E_SOLID;
        else if (t == "3DFACE") e.type = E_3DFACE; else if (t == "TEXT") e.type = E_TEXT;
        else if (t == "MTEXT") e.type = E_MTEXT; else if (t == "ATTRIB") e.type = E_ATTRIB;
        else if (t == "ATTDEF") e.type = E_ATTDEF; else if (t == "INSERT") e.type = E_INSERT;
        else if (t == "DIMENSION") e.type = E_DIMENSION; else if (t == "ACAD_TABLE") e.type = E_ACADTABLE;
        else if (t == "LEADER") e.type = E_LEADER;
        else if (t == "MLEADER" || t == "MULTILEADER") { e.type = E_MLEADER; e.ml = std::make_shared<MLData>(); }
        else e.type = E_OTHER;
        if (e.type == E_INSERT) { e.d41 = e.d42 = e.d43 = 1; }
        if (e.type == E_TEXT || e.type == E_ATTRIB) e.d41 = 1;
    }

    static void setCoord(V3& v, int axis, double d) { if (axis == 0) v.x = d; else if (axis == 1) v.y = d; else v.z = d; }

    void applyCode(Ent& e, int code, std::string_view val) {
        // comunes
        switch (code) {
            case 8: e.layer = B.layerIndex(trimS(val)); return;
            case 62: e.aci = int(toI(val)); return;
            case 420: e.tc = toI(val) & 0xFFFFFF; return;
            case 370: e.lw = int(toI(val)); return;
            case 6: e.ltype = trimS(val); return;
            case 48: e.ltscale = toD(val); return;
            case 60: e.invisible = toI(val) != 0; return;
            case 67: e.space = int(toI(val)); return;
            case 210: e.ext.x = toD(val); return;
            case 220: e.ext.y = toD(val); return;
            case 230: e.ext.z = toD(val); return;
            default: break;
        }
        double d = 0; bool isNum = false;
        auto D = [&]() { if (!isNum) { d = toD(val); isNum = true; } return d; };

        switch (e.type) {
        case E_LWPOLY:
            switch (code) {
                case 10: { PV v; v.x = D(); e.verts.push_back(v); return; }
                case 20: if (!e.verts.empty()) e.verts.back().y = D(); return;
                case 40: if (!e.verts.empty()) e.verts.back().sw = D(); return;
                case 41: if (!e.verts.empty()) e.verts.back().ew = D(); return;
                case 42: if (!e.verts.empty()) e.verts.back().bulge = D(); return;
                case 43: e.d43 = D(); return;
                case 38: e.p[0].z = D(); return;
                case 70: e.i70 = int(toI(val)); return;
            }
            return;
        case E_POLYLINE:
            switch (code) {
                case 10: e.p[0].x = D(); return; case 20: e.p[0].y = D(); return; case 30: e.p[0].z = D(); return;
                case 40: e.d40 = D(); return; case 41: e.d41 = D(); return;
                case 70: e.i70 = int(toI(val)); return; case 71: e.i71 = int(toI(val)); return; case 72: e.i72 = int(toI(val)); return;
            }
            return;
        case E_VERTEX:
            switch (code) {
                case 10: e.p[0].x = D(); return; case 20: e.p[0].y = D(); return; case 30: e.p[0].z = D(); return;
                case 40: e.d40 = D(); return; case 41: e.d41 = D(); return; case 42: e.d42 = D(); return;
                case 70: e.i70 = int(toI(val)); return;
                case 71: case 72: case 73: case 74: e.verts.resize(std::max<size_t>(e.verts.size(), 1)); e.verts[0].f[code - 71] = int(toI(val)); return;
            }
            return;
        case E_SPLINE:
            switch (code) {
                case 10: { V3 v; v.x = D(); e.ctrl.push_back(v); return; }
                case 20: if (!e.ctrl.empty()) e.ctrl.back().y = D(); return;
                case 30: if (!e.ctrl.empty()) e.ctrl.back().z = D(); return;
                case 11: { V3 v; v.x = D(); e.fit.push_back(v); return; }
                case 21: if (!e.fit.empty()) e.fit.back().y = D(); return;
                case 31: if (!e.fit.empty()) e.fit.back().z = D(); return;
                case 40: e.knots.push_back(D()); return;
                case 41: e.weights.push_back(D()); return;
                case 70: e.i70 = int(toI(val)); return;
                case 71: e.i71 = int(toI(val)); return;
            }
            return;
        case E_LEADER:
            switch (code) {
                case 10: { V3 v; v.x = D(); e.lpts.push_back(v); return; }
                case 20: if (!e.lpts.empty()) e.lpts.back().y = D(); return;
                case 30: if (!e.lpts.empty()) e.lpts.back().z = D(); return;
                case 71: e.i71 = int(toI(val)); return;
            }
            return;
        case E_MLEADER: applyML(e, code, val); return;
        case E_ACADTABLE:
            switch (code) {
                case 2: e.name = trimS(val); return;
                case 10: if (!e.gotP0) e.p[0].x = D(); return;
                case 20: if (!e.gotP0) e.p[0].y = D(); return;
                case 30: if (!e.gotP0) { e.p[0].z = D(); e.gotP0 = true; } return;
            }
            return;
        case E_DIMENSION:
            if (code == 2) e.name = trimS(val);
            return;
        case E_MTEXT:
            switch (code) {
                case 1: e.text += std::string(val); return;
                case 3: e.chunks += std::string(val); return;
                case 10: e.p[0].x = D(); return; case 20: e.p[0].y = D(); return; case 30: e.p[0].z = D(); return;
                case 11: e.p[1].x = D(); e.has11 = true; return; case 21: e.p[1].y = D(); return;
                case 40: e.d40 = D(); return; case 41: e.d41 = D(); return; case 44: e.d44 = D(); return;
                case 50: e.a50 = D(); return; case 71: e.i71 = int(toI(val)); return;
            }
            return;
        case E_TEXT: case E_ATTRIB: case E_ATTDEF:
            switch (code) {
                case 1: e.text = std::string(val); return;
                case 2: e.name = trimS(val); return;
                case 10: e.p[0].x = D(); return; case 20: e.p[0].y = D(); return; case 30: e.p[0].z = D(); return;
                case 11: e.p[1].x = D(); e.has11 = true; return; case 21: e.p[1].y = D(); return; case 31: e.p[1].z = D(); return;
                case 40: e.d40 = D(); return; case 41: e.d41 = D(); return;
                case 50: e.a50 = D(); return; case 51: e.a51 = D(); return;
                case 70: e.i70 = int(toI(val)); return; case 71: e.i71 = int(toI(val)); return;
                case 72: e.i72 = int(toI(val)); return; case 73: e.i73 = int(toI(val)); return;
                case 74: e.i74 = int(toI(val)); return;
            }
            return;
        case E_INSERT:
            switch (code) {
                case 2: e.name = trimS(val); return;
                case 10: e.p[0].x = D(); return; case 20: e.p[0].y = D(); return; case 30: e.p[0].z = D(); return;
                case 41: e.d41 = D(); return; case 42: e.d42 = D(); return; case 43: e.d43 = D(); return;
                case 44: e.d44 = D(); return; case 45: e.d45 = D(); return;
                case 50: e.a50 = D(); return;
                case 66: e.i66 = int(toI(val)); return;
                case 70: e.i70 = int(toI(val)); return; case 71: e.i71 = int(toI(val)); return;
            }
            return;
        default: break;
        }
        // LINE / CIRCLE / ARC / ELLIPSE / SOLID / 3DFACE
        if (code >= 10 && code <= 13) { e.p[code - 10].x = D(); return; }
        if (code >= 20 && code <= 23) { e.p[code - 20].y = D(); return; }
        if (code >= 30 && code <= 33) { e.p[code - 30].z = D(); return; }
        switch (code) {
            case 40: e.d40 = D(); return; case 41: e.d41 = D(); return; case 42: e.d42 = D(); return;
            case 50: e.a50 = D(); return; case 51: e.a51 = D(); return;
            case 70: e.i70 = int(toI(val)); return;
        }
    }

    void applyML(Ent& e, int code, std::string_view val) {
        MLData& m = *e.ml;
        auto D = [&]() { return toD(val); };
        if (code == 300 && val.substr(0, 12) == "CONTEXT_DATA") { m.state = 1; return; }
        if (code == 302 && val.substr(0, 6) == "LEADER" ) {
            m.state = 2; MLData::Leader L; L.firstLine = m.lines.size(); m.leaders.push_back(L); return; }
        if (code == 304 && val.substr(0, 11) == "LEADER_LINE") { m.state = 3; m.lines.emplace_back(); return; }
        if (code == 305) { m.state = 2; if (!m.leaders.empty()) m.leaders.back().nLines = m.lines.size() - m.leaders.back().firstLine; return; }
        if (code == 303) { m.state = 1; return; }
        if (code == 301) { m.state = 0; return; }
        if (m.state == 3) {
            auto& ln = m.lines.back();
            if (code == 10) { V3 v; v.x = D(); ln.push_back(v); }
            else if (code == 20 && !ln.empty()) ln.back().y = D();
            else if (code == 30 && !ln.empty()) ln.back().z = D();
            return;
        }
        if (m.state == 2 && !m.leaders.empty()) {
            auto& L = m.leaders.back();
            switch (code) {
                case 10: L.landing.x = D(); L.hasLanding = true; break; case 20: L.landing.y = D(); break; case 30: L.landing.z = D(); break;
                case 11: L.dogDir.x = D(); break; case 21: L.dogDir.y = D(); break; case 31: L.dogDir.z = D(); break;
                case 40: L.dogLen = D(); break;
            }
            return;
        }
        if (m.state == 1) {
            switch (code) {
                case 40: m.scale = D(); break; case 41: m.charH = D(); break; case 140: m.arrow = D(); break;
                case 12: m.textPos.x = D(); m.hasText = true; break; case 22: m.textPos.y = D(); break; case 32: m.textPos.z = D(); break;
                case 42: m.rot = D(); break; case 43: m.width = D(); break;
                case 304: m.mtext = std::string(val); break;
                case 171: m.attach = int(toI(val)); break;
            }
        }
    }

    // Lee la entidad actual (r en "0 TIPO"); deja r en el siguiente "0"
    void readEntity(Ent& e) {
        setType(e, r.val);
        while (r.next()) { if (r.code == 0) break; applyCode(e, r.code, r.val); }
        if (e.type == E_VERTEX && !e.verts.empty()) { /* indices de cara en verts[0].f */ }
    }
    // incluye hijos (ATTRIB tras INSERT, VERTEX tras POLYLINE)
    void readFull(Ent& e) {
        readEntity(e);
        if (e.type == E_INSERT && e.i66 == 1) {
            while (!r.eof && r.code == 0 && (r.val == "ATTRIB")) { Ent a; readEntity(a); e.kids.push_back(std::move(a)); }
            if (atZero("SEQEND")) { Ent s; readEntity(s); }
        } else if (e.type == E_POLYLINE) {
            while (!r.eof && r.code == 0 && r.val == "VERTEX") {
                Ent v; readEntity(v);
                PV pv; pv.x = v.p[0].x; pv.y = v.p[0].y; pv.z = v.p[0].z; pv.bulge = v.d42; pv.sw = v.d40 > 0 ? v.d40 : -1; pv.ew = v.d41 > 0 ? v.d41 : -1; pv.flags = v.i70;
                if (!v.verts.empty()) for (int k = 0; k < 4; k++) pv.f[k] = v.verts[0].f[k];
                e.verts.push_back(pv);
            }
            if (atZero("SEQEND")) { Ent s; readEntity(s); }
        }
    }

    void skipSection() { while (r.next()) { if (r.code == 0 && r.val == "ENDSEC") break; } r.next(); }

    void parseHeader() {
        std::string var;
        while (r.next()) {
            if (r.code == 0) break;
            if (r.code == 9) { var = std::string(r.val); continue; }
            if (var == "$LTSCALE" && r.code == 40) B.globalLt = toD(r.val);
            else if (var == "$DIMASZ" && r.code == 40) B.dimAsz = toD(r.val);
            else if (var == "$DIMSCALE" && r.code == 40) B.dimScale = toD(r.val);
            else if (var == "$EXTMIN") { if (r.code == 10) emin[0] = toD(r.val); if (r.code == 20) emin[1] = toD(r.val); }
            else if (var == "$EXTMAX") { if (r.code == 10) emax[0] = toD(r.val); if (r.code == 20) emax[1] = toD(r.val); }
        }
        double dx = emax[0] - emin[0], dy = emax[1] - emin[1], dg = std::hypot(dx, dy);
        if (std::isfinite(dg) && dg > 1e-9 && dg < 1e15) { B.diag = dg; B.extValid = true; }
        if (r.code == 0 && r.val == "ENDSEC") r.next();
    }
    double emin[2] = {0, 0}, emax[2] = {0, 0};

    void parseTables() {
        r.next();
        while (!r.eof) {
            if (atZero("ENDSEC")) { r.next(); return; }
            if (atZero("LAYER")) {
                LayerInfo L; std::string name;
                while (r.next()) {
                    if (r.code == 0) break;
                    switch (r.code) {
                        case 2: name = trimS(r.val); break;
                        case 62: { int c = int(toI(r.val)); if (c < 0) L.visible = false; L.aci = std::abs(c); if (L.aci == 0) L.aci = 7; break; }
                        case 70: if (toI(r.val) & 1) L.visible = false; break;
                        case 420: L.tc = toI(r.val) & 0xFFFFFF; break;
                        case 370: L.lw = int(toI(r.val)); break;
                        case 6: L.ltype = trimS(r.val); break;
                    }
                }
                if (!name.empty()) { int idx = B.layerIndex(name); L.name = B.layers[idx].name; B.layers[idx] = L; B.layers[idx].name = name; }
                continue;
            }
            if (atZero("LTYPE")) {
                LType t; int cnt = 0;
                while (r.next()) {
                    if (r.code == 0) break;
                    if (r.code == 2) t.name = trimS(r.val);
                    else if (r.code == 40) t.total = toD(r.val);
                    else if (r.code == 49) { if (cnt < 6) t.el[cnt] = toD(r.val); cnt++; }
                    else if (r.code == 73) t.n = int(toI(r.val));
                }
                if (cnt < t.n) t.n = cnt;
                t.n = std::min(t.n, 6);
                std::string k = t.name; for (auto& ch : k) if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
                if (!k.empty()) { B.ltypes.push_back(t); B.ltMap[k] = int(B.ltypes.size()); }
                continue;
            }
            r.next();
        }
    }

    void parseBlocks() {
        r.next();
        while (!r.eof) {
            if (atZero("ENDSEC")) { r.next(); return; }
            if (atZero("BLOCK")) {
                Block blk; std::string name;
                while (r.next()) {
                    if (r.code == 0) break;
                    if (r.code == 2 && name.empty()) name = trimS(r.val);
                    else if (r.code == 10) blk.base.x = toD(r.val); else if (r.code == 20) blk.base.y = toD(r.val); else if (r.code == 30) blk.base.z = toD(r.val);
                }
                std::string key = name; for (auto& ch : key) if (ch >= 'a' && ch <= 'z') ch = char(ch - 32);
                bool skip = key.rfind("*PAPER_SPACE", 0) == 0 || key.rfind("*MODEL_SPACE", 0) == 0;
                blk.name = name;
                while (!r.eof && !atZero("ENDBLK") && !atZero("ENDSEC")) {
                    if (r.code == 0) {
                        Ent e; readFull(e);
                        if (!skip && e.type != E_OTHER && e.type != E_NONE && e.type != E_ATTDEF && e.type != E_SEQEND && e.type != E_VERTEX && !e.invisible) {
                            int li = e.layer < 0 ? 0 : e.layer;
                            bool zero = (li == 0);
                            if (zero || B.layerVisible(li)) blk.ents.push_back(std::move(e));
                        }
                    } else r.next();
                }
                if (atZero("ENDBLK")) { while (r.next()) if (r.code == 0) break; }
                if (!skip && !key.empty()) B.blocks[key] = std::move(blk);
                tick();
                if (prog.cancel) return;
                continue;
            }
            r.next();
        }
    }

    void parseEntities() {
        r.next();
        long cnt = 0;
        while (!r.eof) {
            if (atZero("ENDSEC")) { r.next(); return; }
            if (r.code == 0) {
                Ent e; readFull(e);
                if (e.type != E_OTHER && e.type != E_NONE && e.type != E_ATTDEF && e.type != E_SEQEND && e.type != E_VERTEX && e.space == 0 && !e.invisible) {
                    int li = e.layer < 0 ? 0 : e.layer;
                    if (B.layerVisible(li)) B.convertTop(e);
                }
                if ((++cnt & 1023) == 0) { tick(); if (prog.cancel) return; }
            } else r.next();
        }
    }

    bool run() {
        if (total >= 22 && std::memcmp(r.base, "AutoCAD Binary DXF", 18) == 0) { err = "DXF binario no soportado: guarde como DXF ASCII."; return false; }
        r.next();
        bool tablesDone = false;
        while (!r.eof) {
            if (atZero("EOF")) break;
            if (atZero("SECTION")) {
                r.next();
                std::string name = r.code == 2 ? std::string(r.val) : "";
                if (name == "HEADER") { prog.setStage("Leyendo cabecera..."); parseHeader(); }
                else if (name == "TABLES") { prog.setStage("Leyendo capas..."); parseTables(); B.finishTables(); tablesDone = true; }
                else if (name == "BLOCKS") { if (!tablesDone) { B.finishTables(); tablesDone = true; } prog.setStage("Leyendo bloques..."); parseBlocks(); }
                else if (name == "ENTITIES") { if (!tablesDone) { B.finishTables(); tablesDone = true; } prog.setStage("Procesando entidades..."); parseEntities(); }
                else skipSection();
                if (prog.cancel) { err = "Cancelado"; return false; }
            } else r.next();
        }
        return true;
    }
};

}  // namespace

bool loadDxfFile(const std::string& path, Scene& scene, Progress& prog, std::string& err) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) { err = "No se pudo abrir el archivo"; return false; }
    struct stat sb; if (fstat(fd, &sb) != 0 || sb.st_size <= 0) { close(fd); err = "Archivo vacío"; return false; }
    size_t n = size_t(sb.st_size);
    void* map = mmap(nullptr, n, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED) { err = "Memoria insuficiente para mapear el archivo"; return false; }
    madvise(map, n, MADV_SEQUENTIAL);
    bool ok;
    {
        Builder B(&scene);
        Parser P((const char*)map, n, B, prog);
        ok = P.run();
        if (!ok) err = P.err.empty() ? "Archivo DXF no válido" : P.err;
        else {
            prog.setStage("Optimizando geometría...");
            prog.percent = 96;
            B.finalizeScene(&prog);
            if (!scene.hasGeometry) { ok = false; err = "El plano no contiene geometría visible en el Espacio Modelo (capas apagadas/congeladas o vacío)."; }
        }
    }
    munmap(map, n);
    if (ok) prog.percent = 100;
    return ok;
}

}  // namespace chv
