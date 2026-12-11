// Conversion DWG -> DXF con GNU LibreDWG (si esta compilada para el ABI), para reutilizar el parser DXF.
#include "common.h"

#ifdef CHV_HAVE_LIBREDWG
extern "C" int chv_dwg_to_dxf(const char* in, const char* out, char* err, int errLen);

namespace chv {
bool dwgToDxf(const std::string& in, const std::string& out, std::string& err) {
    char buf[256]; buf[0] = 0;
    int r = chv_dwg_to_dxf(in.c_str(), out.c_str(), buf, int(sizeof buf));
    if (r != 0) { err = buf[0] ? buf : "Error al convertir el DWG"; return false; }
    return true;
}
}  // namespace chv
#else
namespace chv {
bool dwgToDxf(const std::string&, const std::string&, std::string& err) {
    err = "Esta compilación no incluye LibreDWG. Abra un .dxf o compile con LibreDWG (ver workflow).";
    return false;
}
}  // namespace chv
#endif
