// Lector para Chavín - tipos comunes del motor
#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <memory>

namespace chv {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;

struct V3 { double x = 0, y = 0, z = 0; };

// Transformacion afin 3x4 (fila mayor): [r0 r1 r2 | t]
struct Mat {
    double m[12];
    Mat() { m[0]=1;m[1]=0;m[2]=0;m[3]=0; m[4]=0;m[5]=1;m[6]=0;m[7]=0; m[8]=0;m[9]=0;m[10]=1;m[11]=0; }
    V3 apply(const V3& p) const {
        return { m[0]*p.x + m[1]*p.y + m[2]*p.z + m[3],
                 m[4]*p.x + m[5]*p.y + m[6]*p.z + m[7],
                 m[8]*p.x + m[9]*p.y + m[10]*p.z + m[11] };
    }
    V3 dir(const V3& p) const {
        return { m[0]*p.x + m[1]*p.y + m[2]*p.z,
                 m[4]*p.x + m[5]*p.y + m[6]*p.z,
                 m[8]*p.x + m[9]*p.y + m[10]*p.z };
    }
    // this * o  (o se aplica primero)
    Mat operator*(const Mat& o) const {
        Mat r;
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 4; j++) {
                double s = 0;
                for (int k = 0; k < 3; k++) s += m[i*4+k] * o.m[k*4+j];
                if (j == 3) s += m[i*4+3];
                r.m[i*4+j] = s;
            }
        }
        return r;
    }
    // escala lineal en el plano XY (raiz del determinante 2x2)
    double planarScale() const {
        double d = std::fabs(m[0]*m[5] - m[1]*m[4]);
        if (d < 1e-300) { d = std::max(std::fabs(m[0]), std::fabs(m[5])); return d; }
        return std::sqrt(d);
    }
};

// Instancias GPU (formato exacto de los VBO)
struct LineInst {            // 40 bytes
    float x0, y0, x1, y1;
    uint32_t col;            // RGBA8 (A=254 => color 7 automatico)
    float lw;                // grosor nativo en mm (<=0 => defecto)
    float meta;              // aci + 256*patron
    float phase;             // fase del patron (unidades de patron)
    float invLt;             // 1/(ltscale)
    float ww;                // grosor en unidades de dibujo
};
struct TriVert { float x, y; uint32_t col; };                 // 12 bytes
struct TextInst { float ox, oy, xx, xy, yx, yy, glyph; uint32_t col; }; // 32 bytes

struct LineD { double x0, y0, x1, y1; uint32_t col; float lw, meta, phase, invLt, ww; };
struct TriD { double x, y; uint32_t col; };
struct TextD { double ox, oy; float xx, xy, yx, yy, glyph; uint32_t col; };
struct SnapD { double x, y; uint8_t type; int32_t layer; };   // type 1=final 2=medio

constexpr size_t kChunk = 16384;
template <class T> struct ChunkCPU { std::vector<T> data; float bb[4]; };

struct SnapF { float x, y; uint8_t type; int32_t layer; };

struct SceneLayer {
    std::string name;
    std::vector<LineD> lines;  std::vector<TriD> tris;  std::vector<TextD> texts;
    // tras finalizar:
    std::vector<ChunkCPU<LineInst>> lineChunks;
    std::vector<ChunkCPU<TriVert>> triChunks;
    std::vector<ChunkCPU<TextInst>> textChunks;
    bool visible = true;
};

struct Scene {
    std::vector<SceneLayer> layers;
    std::vector<SnapF> snaps;
    // rejilla CSR para OSNAP
    int gx = 0, gy = 0; float gminx = 0, gminy = 0, gcell = 1;
    std::vector<uint32_t> gstart, gidx;
    double ox = 0, oy = 0;                   // origen de coordenadas locales
    float minx = 0, miny = 0, maxx = 1, maxy = 1; // extension (coords locales)
    bool hasGeometry = false;
    uint64_t nLines = 0, nTris = 0, nTexts = 0, nEntities = 0;
    std::string warnings;
    std::vector<float> pat;   // 64 vec4: patrones de linea (2 vec4 por patron)
};

// Paleta ACI (0xRRGGBB)
uint32_t aciRGB(int i);

// UTF-8 / helpers
void appendUtf8Decode(const std::string& in, std::vector<uint32_t>& out);

}  // namespace chv
