#include "engine.h"
#ifdef __ANDROID__
#include <android/log.h>
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "Chavin", __VA_ARGS__)
#else
#include <cstdio>
#define LOGE(...) (fprintf(stderr, __VA_ARGS__), fprintf(stderr, "\n"))
#endif

namespace chv {

bool dwgToDxf(const std::string& in, const std::string& out, std::string& err);   // dwg_convert.cpp

// ------------------------------------------------------------------ shaders
static const char* kLineVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec4 a_seg;
layout(location=1) in vec4 a_col;
layout(location=2) in vec4 a_attr;
layout(location=3) in float a_ww;
uniform vec2 u_center; uniform float u_scale; uniform vec2 u_vp;
uniform int u_mode; uniform float u_mult; uniform float u_pxmm; uniform vec4 u_ctb[64];
uniform vec3 u_c7; uniform int u_overlay;
out vec4 v_col; out float v_dist; flat out float v_pat; flat out float v_pxPat;
void main(){
  int id = gl_VertexID;
  float side = ((id & 1) == 0) ? -1.0 : 1.0;
  float along = float(id >> 1);
  vec2 p0 = (a_seg.xy - u_center) * u_scale;
  vec2 p1 = (a_seg.zw - u_center) * u_scale;
  vec2 d = p1 - p0; float len = length(d);
  vec2 dir = len > 1e-6 ? d / len : vec2(1.0, 0.0);
  vec2 nrm = vec2(-dir.y, dir.x);
  float meta = a_attr.y; float pat = floor(meta / 256.0); float aci = meta - pat * 256.0;
  float w;
  if (u_overlay == 1) { w = a_attr.x; pat = 0.0; }
  else {
    float base = 1.0;
    if (u_mode == 1) base = (a_attr.x > 0.0 ? a_attr.x : 0.25) * u_pxmm * u_mult;
    else if (u_mode == 2) { int ai = int(aci); base = u_ctb[ai >> 2][ai & 3] * u_pxmm * u_mult; }
    w = max(max(base, 1.0), a_ww * u_scale);
  }
  float hw = w * 0.5;
  float ext = along > 0.5 ? hw : -hw;
  vec2 pos = mix(p0, p1, along) + dir * ext + nrm * side * hw;
  gl_Position = vec4(pos / (u_vp * 0.5), 0.0, 1.0);
  v_dist = a_attr.z + ((along * len + ext) / u_scale) * a_attr.w;
  v_pat = pat; v_pxPat = a_attr.w / u_scale;
  v_col = a_col.a < 0.999 ? vec4(u_c7, 1.0) : vec4(a_col.rgb, 1.0);
})";
static const char* kLineFS = R"(#version 300 es
precision highp float;
in vec4 v_col; in float v_dist; flat in float v_pat; flat in float v_pxPat;
uniform vec4 u_pat[64];
out vec4 o;
void main(){
  if (v_pat > 0.5) {
    int p = int(v_pat + 0.5) - 1;
    vec4 a = u_pat[2 * p]; vec4 b = u_pat[2 * p + 1];
    float tot = b.w;
    if (tot / max(v_pxPat, 1e-12) >= 6.0) {
      float t = mod(v_dist, tot);
      float el[6] = float[6](a.x, a.y, a.z, a.w, b.x, b.y);
      bool pen = true; float dotL = 1.5 * v_pxPat;
      for (int i = 0; i < 6; i++) {
        if (float(i) >= b.z) break;
        float L = abs(el[i]); bool dr = el[i] >= 0.0;
        if (L < 1e-9) { L = dotL; dr = true; }
        if (t < L) { pen = dr; break; }
        t -= L;
      }
      if (!pen) discard;
    }
  }
  o = v_col;
})";
static const char* kTriVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec2 a_pos; layout(location=1) in vec4 a_col;
uniform vec2 u_center; uniform float u_scale; uniform vec2 u_vp; uniform vec3 u_c7;
out vec4 v_col;
void main(){
  vec2 p = (a_pos - u_center) * u_scale;
  gl_Position = vec4(p / (u_vp * 0.5), 0.0, 1.0);
  v_col = a_col.a < 0.999 ? vec4(u_c7, 1.0) : vec4(a_col.rgb, 1.0);
})";
static const char* kTriFS = R"(#version 300 es
precision mediump float;
in vec4 v_col; out vec4 o;
void main(){ o = v_col; })";
static const char* kTextVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec4 a_oxy;     // ox, oy, xx, xy
layout(location=1) in vec3 a_y;       // yx, yy, glyph
layout(location=2) in vec4 a_col;
uniform vec2 u_center; uniform float u_scale; uniform vec2 u_vp; uniform vec3 u_c7;
uniform float u_cell; uniform float u_pad; uniform float u_base; uniform float u_cols; uniform vec2 u_atlas;
uniform float u_font; uniform int u_tmode; uniform vec3 u_tcol;
out vec2 v_uv; out vec4 v_col;
void main(){
  int id = gl_VertexID;
  float cx = float(id & 1), cy = float(id >> 1);
  float px = cx * u_cell, py = cy * u_cell;
  vec2 X = a_oxy.zw, Y = a_y.xy;
  float emPx = length(Y) * u_font * u_scale;
  if (emPx * 0.7 < 2.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); v_uv = vec2(0.0); v_col = vec4(0.0); return; }
  vec2 w = a_oxy.xy + X * (px - u_pad) + Y * (u_base - py);
  vec2 p = (w - u_center) * u_scale;
  gl_Position = vec4(p / (u_vp * 0.5), 0.0, 1.0);
  float g = a_y.z; float gy = floor(g / u_cols); float gx = g - gy * u_cols;
  v_uv = (vec2(gx, gy) * u_cell + vec2(px, py)) / u_atlas;
  vec4 c = a_col.a < 0.999 ? vec4(u_c7, 1.0) : vec4(a_col.rgb, 1.0);
  if (u_tmode == 1) c = vec4(u_tcol, 1.0);
  v_col = c;
})";
static const char* kTextFS = R"(#version 300 es
precision highp float;
in vec2 v_uv; in vec4 v_col; uniform sampler2D u_tex; out vec4 o;
void main(){
  float d = texture(u_tex, v_uv).r;
  float w = max(fwidth(d) * 0.75, 0.03);
  float a = smoothstep(0.5 - w, 0.5 + w, d);
  if (a < 0.01) discard;
  o = vec4(v_col.rgb, a);
})";

GLuint Engine::prog(const char* vs, const char* fs) {
    auto comp = [](GLenum t, const char* src) {
        GLuint s = glCreateShader(t); glShaderSource(s, 1, &src, nullptr); glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char buf[1024]; glGetShaderInfoLog(s, 1024, nullptr, buf); LOGE("shader: %s", buf); }
        return s;
    };
    GLuint v = comp(GL_VERTEX_SHADER, vs), f = comp(GL_FRAGMENT_SHADER, fs);
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char buf[1024]; glGetProgramInfoLog(p, 1024, nullptr, buf); LOGE("link: %s", buf); }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}

// ------------------------------------------------------------------ VAO helpers
static void lineVao(GLuint vao, GLuint vbo) {
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    GLsizei st = sizeof(LineInst);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, st, (void*)0); glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)16); glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, st, (void*)20); glVertexAttribDivisor(2, 1);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, st, (void*)36); glVertexAttribDivisor(3, 1);
    glBindVertexArray(0);
}
static void textVao(GLuint vao, GLuint vbo) {
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    GLsizei st = sizeof(TextInst);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, st, (void*)0); glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, st, (void*)16); glVertexAttribDivisor(1, 1);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)28); glVertexAttribDivisor(2, 1);
    glBindVertexArray(0);
}
static void triVao(GLuint vao, GLuint vbo) {
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    GLsizei st = sizeof(TriVert);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)8);
    glBindVertexArray(0);
}

// ------------------------------------------------------------------ ciclo de vida
void Engine::onSurfaceCreated() {
    // el contexto puede ser nuevo: reconstruir todo lo de GPU
    layers_.clear(); texFont_ = 0; glReady_ = false;
    pLine_ = prog(kLineVS, kLineFS); pTri_ = prog(kTriVS, kTriFS); pText_ = prog(kTextVS, kTextFS);
    glGenVertexArrays(1, &ovLineVao_); glGenBuffers(1, &ovLineVbo_); lineVao(ovLineVao_, ovLineVbo_);
    glGenVertexArrays(1, &ovTextVao_); glGenBuffers(1, &ovTextVbo_); textVao(ovTextVao_, ovTextVbo_);
    glReady_ = true;
    font().dirty = true;
    uploadFont();
    if (scene_) {                // contexto perdido: re-subir geometria desde la escena conservada
        // (la geometria CPU se libera tras subir; para reconstruir se pide una recarga desde Kotlin)
        sceneReady_ = false;
    }
}
void Engine::onSurfaceChanged(int w, int h) { vw = std::max(1, w); vh = std::max(1, h); glViewport(0, 0, vw, vh); }

void Engine::uploadFont() {
    FontData& F = font();
    if (!glReady_ || !F.ready || !F.dirty) return;
    if (!texFont_) glGenTextures(1, &texFont_);
    glBindTexture(GL_TEXTURE_2D, texFont_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, F.atlasW, F.atlasH, 0, GL_RED, GL_UNSIGNED_BYTE, F.sdf.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    F.dirty = false;
}

void Engine::freeGpu() {
    for (auto& L : layers_) {
        for (auto* v : {&L.lines, &L.tris, &L.texts}) for (auto& c : *v) { glDeleteBuffers(1, &c.vbo); glDeleteVertexArrays(1, &c.vao); }
    }
    layers_.clear();
}

bool Engine::load(const std::string& path, std::string& err) {
    progress.percent = 0; progress.cancel = false;
    progress.setStage("Abriendo archivo...");
    std::string dxfPath = path; bool temp = false;
    {   // detectar DWG por firma "AC10xx"
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) { err = "No se pudo abrir el archivo"; return false; }
        char magic[8] = {0}; size_t n = fread(magic, 1, 6, f); fclose(f);
        if (n >= 4 && std::memcmp(magic, "AC10", 4) == 0) {
            progress.setStage("Decodificando DWG (LibreDWG)...");
            dxfPath = path + ".conv.dxf"; temp = true;
            progress.percent = 5;
            if (!dwgToDxf(path, dxfPath, err)) { remove(dxfPath.c_str()); return false; }
            progress.percent = 40;
        }
    }
    auto sc = std::make_unique<Scene>();
    bool ok = loadDxfFile(dxfPath, *sc, progress, err);
    if (temp) remove(dxfPath.c_str());
    if (!ok) return false;
    std::lock_guard<std::mutex> l(pendMu);
    pending = std::move(sc);
    return true;
}

void Engine::uploadPending() {
    if (!glReady_) return;
    std::unique_ptr<Scene> sc;
    { std::lock_guard<std::mutex> l(pendMu); sc = std::move(pending); }
    if (!sc) return;
    uploadFont();
    freeGpu();
    sceneReady_ = false;
    dims_.clear(); pendingP1_ = false; cross_ = false;
    size_t nl = 0, nt = 0, ntx = 0;
    for (auto& L : sc->layers) {
        GpuLayer G; G.name = L.name; G.visible = true;
        auto up = [&](auto& chunks, std::vector<GpuChunk>& out, int kind) {
            for (auto& c : chunks) {
                GpuChunk g; g.count = int(c.data.size()); std::memcpy(g.bb, c.bb, sizeof g.bb);
                glGenVertexArrays(1, &g.vao); glGenBuffers(1, &g.vbo);
                glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
                glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(c.data.size() * sizeof(c.data[0])), c.data.data(), GL_STATIC_DRAW);
                if (kind == 0) lineVao(g.vao, g.vbo); else if (kind == 1) triVao(g.vao, g.vbo); else textVao(g.vao, g.vbo);
                if (kind == 1) g.count = int(c.data.size());
                out.push_back(g);
                std::vector<std::remove_reference_t<decltype(c.data[0])>>().swap(c.data);
            }
        };
        for (auto& c : L.lineChunks) nl += c.data.size();
        for (auto& c : L.triChunks) nt += c.data.size() / 3;
        for (auto& c : L.textChunks) ntx += c.data.size();
        up(L.lineChunks, G.lines, 0); up(L.triChunks, G.tris, 1); up(L.textChunks, G.texts, 2);
        layers_.push_back(std::move(G));
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    scene_ = std::move(sc);
    stats_ = "Entidades: " + std::to_string(scene_->nEntities) + "  ·  Segmentos: " + std::to_string(nl) +
             "  ·  Rellenos: " + std::to_string(nt) + "  ·  Textos: " + std::to_string(ntx) + "  ·  Capas: " + std::to_string(layers_.size());
    sceneReady_ = true;
    zoomExtents();
}

// ------------------------------------------------------------------ vista
void Engine::zoomExtents() {
    if (!scene_) return;
    float w = std::max(1e-6f, scene_->maxx - scene_->minx), h = std::max(1e-6f, scene_->maxy - scene_->miny);
    scale_ = std::min(vw / (w * 1.06), vh / (h * 1.06));
    cx_ = (scene_->minx + scene_->maxx) * 0.5; cy_ = (scene_->miny + scene_->maxy) * 0.5;
    minScale_ = scale_ * 0.2; maxScale_ = scale_ * 2.0e5;
    fvx_ = fvy_ = 0;
}
void Engine::pan(float dx, float dy) { cx_ -= dx / scale_; cy_ += dy / scale_; }
void Engine::zoomAt(float f, float fx, float fy) {
    double wx = cx_ + (fx - vw * 0.5) / scale_, wy = cy_ - (fy - vh * 0.5) / scale_;
    scale_ = std::min(maxScale_, std::max(minScale_, scale_ * f));
    cx_ = wx - (fx - vw * 0.5) / scale_; cy_ = wy + (fy - vh * 0.5) / scale_;
}
void Engine::fling(float vx, float vy) { fvx_ = vx; fvy_ = vy; }
bool Engine::step(double dt) {
    if (std::fabs(fvx_) < 15 && std::fabs(fvy_) < 15) { fvx_ = fvy_ = 0; return false; }
    pan(float(fvx_ * dt), float(fvy_ * dt));
    double k = std::exp(-3.2 * dt); fvx_ *= k; fvy_ *= k;
    return true;
}
void Engine::screenToLocal(float px, float py, double& x, double& y) const {
    x = cx_ + (px - vw * 0.5) / scale_; y = cy_ - (py - vh * 0.5) / scale_;
}

// ------------------------------------------------------------------ ajustes
void Engine::setBackground(float r, float g, float b) { bg_[0] = r; bg_[1] = g; bg_[2] = b; }
void Engine::setTextColor(int mode, float r, float g, float b) { textMode_ = mode; textCol_[0] = r; textCol_[1] = g; textCol_[2] = b; }
void Engine::setLineMode(int mode, float mult) { lineMode_ = mode; lwMult_ = mult; }
void Engine::setCtb(const float* v) { for (int i = 0; i < 256; i++) ctb_[i] = v[i]; }
void Engine::setDimFormat(const std::string& unit, double factor, int dec, float r, float g, float b) {
    dimUnit_ = unit; dimFactor_ = factor; dimDec_ = std::min(3, std::max(0, dec)); dimCol_[0] = r; dimCol_[1] = g; dimCol_[2] = b;
}

// ------------------------------------------------------------------ dibujo
void Engine::setCommonUniforms(GLuint p) {
    glUniform2f(glGetUniformLocation(p, "u_center"), float(cx_), float(cy_));
    glUniform1f(glGetUniformLocation(p, "u_scale"), float(scale_));
    glUniform2f(glGetUniformLocation(p, "u_vp"), float(vw), float(vh));
    // color 7: contraste automatico contra el fondo
    float lum = 0.299f * bg_[0] + 0.587f * bg_[1] + 0.114f * bg_[2];
    float c7 = lum > 0.5f ? 0.f : 1.f;
    glUniform3f(glGetUniformLocation(p, "u_c7"), c7, c7, c7);
}

static bool vis(const float* bb, double x0, double y0, double x1, double y1) {
    return !(bb[2] < x0 || bb[0] > x1 || bb[3] < y0 || bb[1] > y1);
}

void Engine::drawScene() {
    double hw = vw * 0.5 / scale_, hh = vh * 0.5 / scale_;
    double m = 60.0 / scale_;                                   // margen por grosor/glifos
    double x0 = cx_ - hw - m, x1 = cx_ + hw + m, y0 = cy_ - hh - m, y1 = cy_ + hh + m;
    glDisable(GL_BLEND);
    // rellenos
    glUseProgram(pTri_); setCommonUniforms(pTri_);
    for (auto& L : layers_) if (L.visible) for (auto& c : L.tris)
        if (vis(c.bb, x0, y0, x1, y1)) { glBindVertexArray(c.vao); glDrawArrays(GL_TRIANGLES, 0, c.count); }
    // lineas
    glUseProgram(pLine_); setCommonUniforms(pLine_);
    glUniform1i(glGetUniformLocation(pLine_, "u_mode"), lineMode_);
    glUniform1f(glGetUniformLocation(pLine_, "u_mult"), lwMult_);
    glUniform1f(glGetUniformLocation(pLine_, "u_pxmm"), pxPerMm_);
    glUniform1i(glGetUniformLocation(pLine_, "u_overlay"), 0);
    glUniform4fv(glGetUniformLocation(pLine_, "u_ctb[0]"), 64, ctb_);
    if (scene_ && scene_->pat.size() == 256) glUniform4fv(glGetUniformLocation(pLine_, "u_pat[0]"), 64, scene_->pat.data());
    for (auto& L : layers_) if (L.visible) for (auto& c : L.lines)
        if (vis(c.bb, x0, y0, x1, y1)) { glBindVertexArray(c.vao); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, c.count); }
    // textos
    FontData& F = font();
    if (F.ready) {
        uploadFont();
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(pText_); setCommonUniforms(pText_);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, texFont_);
        glUniform1i(glGetUniformLocation(pText_, "u_tex"), 0);
        glUniform1f(glGetUniformLocation(pText_, "u_cell"), float(F.cell));
        glUniform1f(glGetUniformLocation(pText_, "u_pad"), float(F.pad));
        glUniform1f(glGetUniformLocation(pText_, "u_base"), float(F.baseline));
        glUniform1f(glGetUniformLocation(pText_, "u_cols"), float(F.cols));
        glUniform2f(glGetUniformLocation(pText_, "u_atlas"), float(F.atlasW), float(F.atlasH));
        glUniform1f(glGetUniformLocation(pText_, "u_font"), F.fontPx);
        glUniform1i(glGetUniformLocation(pText_, "u_tmode"), textMode_);
        glUniform3f(glGetUniformLocation(pText_, "u_tcol"), textCol_[0], textCol_[1], textCol_[2]);
        for (auto& L : layers_) if (L.visible) for (auto& c : L.texts)
            if (vis(c.bb, x0, y0, x1, y1)) { glBindVertexArray(c.vao); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, c.count); }
    }
    glBindVertexArray(0);
}

// ------------------------------------------------------------------ OSNAP
SnapResult Engine::snapAt(float px, float py) {
    SnapResult r;
    if (!scene_) return r;
    const Scene& S = *scene_;
    double lx, ly; screenToLocal(px, py, lx, ly);
    double rad = 26.0 / scale_;
    int c0 = int((lx - rad - S.gminx) / S.gcell), c1 = int((lx + rad - S.gminx) / S.gcell);
    int r0 = int((ly - rad - S.gminy) / S.gcell), r1 = int((ly + rad - S.gminy) / S.gcell);
    c0 = std::max(0, c0); r0 = std::max(0, r0); c1 = std::min(S.gx - 1, c1); r1 = std::min(S.gy - 1, r1);
    double best = 1e300;
    for (int cy = r0; cy <= r1; cy++) for (int cx = c0; cx <= c1; cx++) {
        size_t cell = size_t(cy) * S.gx + cx;
        for (uint32_t k = S.gstart[cell]; k < S.gstart[cell + 1]; k++) {
            const SnapF& s = S.snaps[S.gidx[k]];
            if (s.layer < 0 || size_t(s.layer) >= layers_.size() || !layers_[s.layer].visible) continue;
            double d = std::hypot(s.x - lx, s.y - ly);
            if (d > rad) continue;
            double score = d * (s.type == 2 ? 1.15 : 1.0);
            if (score < best) { best = score; r.found = true; r.x = s.x; r.y = s.y; r.type = s.type; }
        }
    }
    return r;
}

void Engine::crosshair(float px, float py, bool active) {
    cross_ = active && dimTool_;
    if (!cross_) return;
    crossX_ = px; crossY_ = py;
    crossSnap_ = snapAt(px, py);
    if (crossSnap_.found) { crossLx_ = crossSnap_.x; crossLy_ = crossSnap_.y; }
    else screenToLocal(px, py, crossLx_, crossLy_);
}
int Engine::dimCommit() {
    if (!cross_ || !dimTool_) return 0;
    if (!pendingP1_) { pendingP1_ = true; p1x_ = crossLx_; p1y_ = crossLy_; return 1; }
    if (std::hypot(crossLx_ - p1x_, crossLy_ - p1y_) < 1e-9) return 1;
    dims_.push_back({p1x_, p1y_, crossLx_, crossLy_, dimMode_});
    pendingP1_ = false; cross_ = false;
    return 2;
}
void Engine::dimUndo() { if (pendingP1_) pendingP1_ = false; else if (!dims_.empty()) dims_.pop_back(); }
void Engine::dimClear() { dims_.clear(); pendingP1_ = false; }

std::string Engine::fmtDim(double d) const {
    char buf[64]; snprintf(buf, sizeof buf, "%.*f", dimDec_, d * dimFactor_);
    std::string s = buf;
    if (!dimUnit_.empty()) s += " " + dimUnit_;
    return s;
}

// ------------------------------------------------------------------ overlay
static uint32_t pack(float r, float g, float b) {
    return uint32_t(r * 255.f + .5f) | (uint32_t(g * 255.f + .5f) << 8) | (uint32_t(b * 255.f + .5f) << 16) | (255u << 24);
}
void Engine::ovLine(double x0, double y0, double x1, double y1, float widthPx, uint32_t col, int) {
    LineInst L; L.x0 = float(x0); L.y0 = float(y0); L.x1 = float(x1); L.y1 = float(y1); L.col = col;
    L.lw = widthPx; L.meta = 0; L.phase = 0; L.invLt = 0; L.ww = 0; ovL_.push_back(L);
}
void Engine::ovText(const std::string& s, double x, double y, float hPx, uint32_t col, double rot) {
    FontData& F = font(); if (!F.ready) return;
    double em = hPx / F.capH;
    std::vector<uint32_t> cps; appendUtf8Decode(s, cps);
    double wpx = 0; for (auto c : cps) { int g = F.glyphIndex(c); wpx += (g >= 0 ? F.adv[g] : 0.55) * em; }
    double cr = std::cos(rot), sr = std::sin(rot), k = 1.0 / scale_;
    double sx = em / F.fontPx * k;
    double penx = -wpx * 0.5 * k;
    for (auto c : cps) {
        int g = F.glyphIndex(c); double adv = (g >= 0 ? F.adv[g] : 0.55) * em * k;
        if (g >= 0 && c != ' ') {
            TextInst t; t.ox = float(x + cr * penx); t.oy = float(y + sr * penx);
            t.xx = float(cr * sx); t.xy = float(sr * sx); t.yx = float(-sr * sx); t.yy = float(cr * sx);
            t.glyph = float(g); t.col = col; ovT_.push_back(t);
        }
        penx += adv;
    }
}
void Engine::flushOverlay() {
    float k = float(1.0 / scale_);
    (void)k;
    if (!ovL_.empty()) {
        glUseProgram(pLine_); setCommonUniforms(pLine_);
        glUniform1i(glGetUniformLocation(pLine_, "u_overlay"), 1);
        glBindVertexArray(ovLineVao_); glBindBuffer(GL_ARRAY_BUFFER, ovLineVbo_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ovL_.size() * sizeof(LineInst)), ovL_.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(ovL_.size()));
    }
    FontData& F = font();
    if (!ovT_.empty() && F.ready) {
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(pText_); setCommonUniforms(pText_);
        glUniform1i(glGetUniformLocation(pText_, "u_tmode"), 0);
        glBindVertexArray(ovTextVao_); glBindBuffer(GL_ARRAY_BUFFER, ovTextVbo_);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ovT_.size() * sizeof(TextInst)), ovT_.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(ovT_.size()));
    }
    glBindVertexArray(0);
    ovL_.clear(); ovT_.clear();
}

void Engine::drawOverlay() {
    if (!sceneReady_) return;
    double k = 1.0 / scale_;
    uint32_t dc = pack(dimCol_[0], dimCol_[1], dimCol_[2]);
    uint32_t green = pack(0.1f, 1.f, 0.2f), white = pack(1, 1, 1);
    auto marker = [&](double x, double y, int type) {
        double s = 7 * k;
        if (type == 1) { ovLine(x-s, y-s, x+s, y-s, 2.f, green); ovLine(x+s, y-s, x+s, y+s, 2.f, green);
                         ovLine(x+s, y+s, x-s, y+s, 2.f, green); ovLine(x-s, y+s, x-s, y-s, 2.f, green); }
        else { ovLine(x-s, y-s, x+s, y-s, 2.f, green); ovLine(x+s, y-s, x, y+s, 2.f, green); ovLine(x, y+s, x-s, y-s, 2.f, green); }
    };
    auto drawDim = [&](double x1, double y1, double x2, double y2, int mode) {
        double ax = x1, ay = y1, bx = x2, by = y2, ex = x2, ey = y2; bool ext = false;
        if (mode == 1) { bx = x2; by = y1; ext = true; }
        else if (mode == 2) { bx = x1; by = y2; ext = true; }
        double len = std::hypot(bx - ax, by - ay);
        if (len < 1e-12) return;
        double ux = (bx - ax) / len, uy = (by - ay) / len;
        ovLine(ax, ay, bx, by, 2.f, dc);
        if (ext) ovLine(bx, by, ex, ey, 1.f, dc);
        double t = 6 * k;   // marcas de extremo
        ovLine(ax - uy * t, ay + ux * t, ax + uy * t, ay - ux * t, 2.f, dc);
        ovLine(bx - uy * t, by + ux * t, bx + uy * t, by - ux * t, 2.f, dc);
        double rot = std::atan2(uy, ux);
        if (rot > kPi / 2 + 1e-9) rot -= kPi; else if (rot <= -kPi / 2 + 1e-9) rot += kPi;
        double nx = -std::sin(rot), ny = std::cos(rot);
        double mx = (ax + bx) * 0.5 + nx * 9 * k, my = (ay + by) * 0.5 + ny * 9 * k;
        ovText(fmtDim(len), mx, my, 13.f, dc, rot);
    };
    for (auto& d : dims_) drawDim(d.x1, d.y1, d.x2, d.y2, d.mode);
    if (pendingP1_) {
        double s = 5 * k; ovLine(p1x_ - s, p1y_, p1x_ + s, p1y_, 2.f, dc); ovLine(p1x_, p1y_ - s, p1x_, p1y_ + s, 2.f, dc);
        if (cross_) drawDim(p1x_, p1y_, crossLx_, crossLy_, dimMode_);
    }
    if (cross_) {
        double cxw, cyw; screenToLocal(crossX_, crossY_, cxw, cyw);
        double gap = 5 * k, arm = 22 * k;
        double px = crossLx_, py = crossLy_;
        ovLine(px - arm, py, px - gap, py, 1.5f, white); ovLine(px + gap, py, px + arm, py, 1.5f, white);
        ovLine(px, py - arm, px, py - gap, 1.5f, white); ovLine(px, py + gap, px, py + arm, 1.5f, white);
        if (crossSnap_.found) marker(crossSnap_.x, crossSnap_.y, crossSnap_.type);
    }
    flushOverlay();
}

void Engine::draw() {
    uploadPending();
    glClearColor(bg_[0], bg_[1], bg_[2], 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!sceneReady_) return;
    drawScene();
    drawOverlay();
}

}  // namespace chv
