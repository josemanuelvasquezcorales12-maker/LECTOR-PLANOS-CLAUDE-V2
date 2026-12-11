#include <jni.h>
#include "engine.h"

using namespace chv;

static Engine* g_eng = nullptr;
static std::mutex g_initMu;
static Engine& E() {
    std::lock_guard<std::mutex> l(g_initMu);
    if (!g_eng) g_eng = new Engine();
    return *g_eng;
}

static jstring mk(JNIEnv* env, const std::string& s) {
    std::vector<uint32_t> cps; appendUtf8Decode(s, cps);
    std::vector<jchar> u;
    for (uint32_t c : cps) {
        if (c >= 0x10000) { c -= 0x10000; u.push_back(jchar(0xD800 + (c >> 10))); u.push_back(jchar(0xDC00 + (c & 0x3FF))); }
        else u.push_back(jchar(c));
    }
    return env->NewString(u.data(), jsize(u.size()));
}
static std::string str(JNIEnv* env, jstring j) {
    if (!j) return "";
    const char* c = env->GetStringUTFChars(j, nullptr);
    std::string s = c ? c : ""; if (c) env->ReleaseStringUTFChars(j, c);
    return s;
}

#define FN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_chavin_lector_NativeLib_##name

FN(void, nativeSetFont)(JNIEnv* env, jobject, jbyteArray alpha, jint w, jint h, jint cell, jint pad, jint baseline,
                        jfloat fontPx, jfloat capH, jint cols, jintArray cps, jfloatArray adv) {
    jsize na = env->GetArrayLength(alpha), n = env->GetArrayLength(cps);
    if (na < w * h) return;
    jbyte* a = env->GetByteArrayElements(alpha, nullptr);
    jint* c = env->GetIntArrayElements(cps, nullptr);
    jfloat* ad = env->GetFloatArrayElements(adv, nullptr);
    setFontAtlas(reinterpret_cast<uint8_t*>(a), w, h, cell, pad, baseline, fontPx, capH, cols, c, ad, n);
    env->ReleaseByteArrayElements(alpha, a, JNI_ABORT);
    env->ReleaseIntArrayElements(cps, c, JNI_ABORT);
    env->ReleaseFloatArrayElements(adv, ad, JNI_ABORT);
}
// devuelve null si OK, o el mensaje de error
FN(jstring, nativeLoad)(JNIEnv* env, jobject, jstring path) {
    std::string err;
    bool ok = E().load(str(env, path), err);
    return ok ? nullptr : mk(env, err);
}
FN(jint, nativeProgress)(JNIEnv*, jobject) { return E().progress.percent.load(); }
FN(jstring, nativeStage)(JNIEnv* env, jobject) { return mk(env, E().progress.getStage()); }
FN(void, nativeCancel)(JNIEnv*, jobject) { E().progress.cancel = true; }

FN(void, nativeSurfaceCreated)(JNIEnv*, jobject) { E().onSurfaceCreated(); }
FN(void, nativeSurfaceChanged)(JNIEnv*, jobject, jint w, jint h) { E().onSurfaceChanged(w, h); }
FN(void, nativeDraw)(JNIEnv*, jobject) { E().draw(); }
FN(jboolean, nativeUploadPending)(JNIEnv*, jobject) {
    bool had; { std::lock_guard<std::mutex> l(E().pendMu); had = E().pending != nullptr; }
    if (had) E().uploadPending();
    return had;
}
FN(jboolean, nativeNeedsReload)(JNIEnv*, jobject) { return E().needsReload(); }
FN(jstring, nativeStats)(JNIEnv* env, jobject) { return mk(env, E().stats()); }
FN(jint, nativeLayerCount)(JNIEnv*, jobject) { return jint(E().layerCount()); }
FN(jstring, nativeLayerName)(JNIEnv* env, jobject, jint i) { return mk(env, E().layerName(size_t(i))); }
FN(jboolean, nativeLayerVisible)(JNIEnv*, jobject, jint i) { return E().layerVisible(size_t(i)); }
FN(void, nativeSetLayerVisible)(JNIEnv*, jobject, jint i, jboolean v) { E().setLayerVisible(size_t(i), v); }

FN(void, nativePan)(JNIEnv*, jobject, jfloat dx, jfloat dy) { E().pan(dx, dy); }
FN(void, nativeZoom)(JNIEnv*, jobject, jfloat f, jfloat fx, jfloat fy) { E().zoomAt(f, fx, fy); }
FN(void, nativeFit)(JNIEnv*, jobject) { E().zoomExtents(); }
FN(void, nativeFling)(JNIEnv*, jobject, jfloat vx, jfloat vy) { E().fling(vx, vy); }
FN(jboolean, nativeStep)(JNIEnv*, jobject, jdouble dt) { return E().step(dt); }
FN(void, nativeSetDpi)(JNIEnv*, jobject, jfloat dpi) { E().setDpi(dpi); }

FN(void, nativeSetBackground)(JNIEnv*, jobject, jfloat r, jfloat g, jfloat b) { E().setBackground(r, g, b); }
FN(void, nativeSetTextColor)(JNIEnv*, jobject, jint mode, jfloat r, jfloat g, jfloat b) { E().setTextColor(mode, r, g, b); }
FN(void, nativeSetLineMode)(JNIEnv*, jobject, jint mode, jfloat mult) { E().setLineMode(mode, mult); }
FN(void, nativeSetCtb)(JNIEnv* env, jobject, jfloatArray arr) {
    if (env->GetArrayLength(arr) < 256) return;
    jfloat* a = env->GetFloatArrayElements(arr, nullptr); E().setCtb(a); env->ReleaseFloatArrayElements(arr, a, JNI_ABORT);
}

FN(void, nativeDimTool)(JNIEnv*, jobject, jboolean on) { E().setDimTool(on); }
FN(void, nativeDimMode)(JNIEnv*, jobject, jint m) { E().setDimMode(m); }
FN(void, nativeDimFormat)(JNIEnv* env, jobject, jstring unit, jdouble factor, jint dec, jfloat r, jfloat g, jfloat b) {
    E().setDimFormat(str(env, unit), factor, dec, r, g, b);
}
FN(void, nativeCrosshair)(JNIEnv*, jobject, jfloat x, jfloat y, jboolean active) { E().crosshair(x, y, active); }
FN(jint, nativeDimCommit)(JNIEnv*, jobject) { return E().dimCommit(); }
FN(void, nativeDimUndo)(JNIEnv*, jobject) { E().dimUndo(); }
FN(void, nativeDimClear)(JNIEnv*, jobject) { E().dimClear(); }
FN(jint, nativeDimCount)(JNIEnv*, jobject) { return E().dimCount(); }
