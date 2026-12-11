#pragma once
#include "common.h"

namespace chv {

struct FontData {
    bool ready = false;
    int atlasW = 0, atlasH = 0, cell = 64, pad = 10, baseline = 46, cols = 1;
    float fontPx = 40.f, capH = 0.72f;
    std::vector<uint8_t> sdf;          // R8
    std::vector<uint32_t> cps;         // ordenado
    std::vector<float> adv;            // avance en em
    std::atomic<bool> dirty{false};
    int glyphIndex(uint32_t cp) const {
        auto it = std::lower_bound(cps.begin(), cps.end(), cp);
        if (it != cps.end() && *it == cp) return int(it - cps.begin());
        return -1;
    }
};

FontData& font();

// alpha: atlas w*h (0..255). Calcula el SDF por celda.
void setFontAtlas(const uint8_t* alpha, int w, int h, int cell, int pad, int baseline, float fontPx,
                  float capH, int cols, const int32_t* cps, const float* adv, int n);

}  // namespace chv
