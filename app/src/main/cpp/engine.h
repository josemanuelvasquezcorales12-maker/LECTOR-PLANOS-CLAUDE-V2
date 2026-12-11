#pragma once
#include "builder.h"
#include <GLES3/gl3.h>

namespace chv {

struct GpuChunk { GLuint vao = 0, vbo = 0; int count = 0; float bb[4]; };
struct GpuLayer {
    std::string name; bool visible = true;
    std::vector<GpuChunk> lines, tris, texts;
};

struct DimRec { double x1, y1, x2, y2; int mode; };   // coords locales; mode 0 alineada 1 horizontal 2 vertical

struct SnapResult { bool found = false; double x = 0, y = 0; int type = 0; };

class Engine {
public:
    Engine() { for (int i = 0; i < 256; i++) ctb_[i] = 0.25f; }
    // ciclo de vida GL (hilo GL)
    void onSurfaceCreated();
    void onSurfaceChanged(int w, int h);
    void draw();
    void uploadPending();                         // sube la escena cargada
    // carga (hilo de fondo)
    bool load(const std::string& path, std::string& err);
    Progress progress;
    std::mutex pendMu; std::unique_ptr<Scene> pending;
    std::string stats() const { return stats_; }

    // vista
    void pan(float dx, float dy);
    void zoomAt(float factor, float fx, float fy);
    void zoomExtents();
    void fling(float vx, float vy);
    bool step(double dt);
    void setDpi(float xdpi) { pxPerMm_ = xdpi / 25.4f; }

    // ajustes
    void setBackground(float r, float g, float b);
    void setTextColor(int mode, float r, float g, float b);
    void setLineMode(int mode, float mult);       // 0 LWT off, 1 nativo, 2 CTB
    void setCtb(const float* v256);
    size_t layerCount() const { return layers_.size(); }
    std::string layerName(size_t i) const { return layers_[i].name; }
    bool layerVisible(size_t i) const { return layers_[i].visible; }
    void setLayerVisible(size_t i, bool v) { if (i < layers_.size()) layers_[i].visible = v; }

    // acotado
    void setDimTool(bool on) { dimTool_ = on; if (!on) { cross_ = false; pendingP1_ = false; } }
    void setDimMode(int m) { dimMode_ = m; }
    void setDimFormat(const std::string& unit, double factor, int decimals, float r, float g, float b);
    void crosshair(float px, float py, bool active);   // mueve la mira (px de pantalla)
    int  dimCommit();                                   // fija punto; devuelve 1 tras 1er punto, 2 al completar
    void dimUndo();
    void dimClear();
    int  dimCount() const { return int(dims_.size()); }

    int vw = 1, vh = 1;
    bool hasScene() const { return sceneReady_; }
    bool needsReload() const { return scene_ && !sceneReady_; }

private:
    void freeGpu();
    GLuint prog(const char* vs, const char* fs);
    void initShaders();
    void uploadFont();
    void setCommonUniforms(GLuint p);
    void drawScene();
    void drawOverlay();
    SnapResult snapAt(float px, float py);
    void screenToLocal(float px, float py, double& x, double& y) const;
    // overlay dinamico
    void ovLine(double x0, double y0, double x1, double y1, float widthPx, uint32_t col, int pat = 0);
    void ovText(const std::string& s, double x, double y, float hPx, uint32_t col, double rot);
    void flushOverlay();
    std::string fmtDim(double d) const;

    // estado
    bool glReady_ = false, sceneReady_ = false;
    std::vector<GpuLayer> layers_;
    std::unique_ptr<Scene> scene_;
    GLuint pLine_ = 0, pTri_ = 0, pText_ = 0, texFont_ = 0;
    GLuint ovLineVao_ = 0, ovLineVbo_ = 0, ovTextVao_ = 0, ovTextVbo_ = 0;
    std::vector<LineInst> ovL_; std::vector<TextInst> ovT_;
    std::string stats_;

    double cx_ = 0, cy_ = 0, scale_ = 1; double minScale_ = 1e-9, maxScale_ = 1e9;
    double fvx_ = 0, fvy_ = 0;
    float bg_[3] = {0.f, 0.f, 0.f};
    int textMode_ = 0; float textCol_[3] = {1, 1, 1};
    int lineMode_ = 0; float lwMult_ = 1.f; float ctb_[256]; float pxPerMm_ = 160.f / 25.4f;

    bool dimTool_ = false; int dimMode_ = 0;
    bool cross_ = false; float crossX_ = 0, crossY_ = 0; SnapResult crossSnap_; double crossLx_ = 0, crossLy_ = 0;
    bool pendingP1_ = false; double p1x_ = 0, p1y_ = 0;
    std::vector<DimRec> dims_;
    std::string dimUnit_ = "m"; double dimFactor_ = 1; int dimDec_ = 2; float dimCol_[3] = {1.f, 0.85f, 0.1f};
};

}  // namespace chv
