// Conversion DWG -> DXF con GNU LibreDWG (si esta compilada para el ABI), para reutilizar el parser DXF.
#include "common.h"
#ifdef CHV_HAVE_LIBREDWG
extern "C" {
#include <dwg.h>
#ifndef CHV_NO_EXTRA_DECL
int dwg_write_dxf(Bit_Chain* dat, Dwg_Data* dwg);
#endif
}
#include <cstdio>

namespace chv {
bool dwgToDxf(const std::string& in, const std::string& out, std::string& err) {
    Dwg_Data dwg; std::memset(&dwg, 0, sizeof dwg);
    int e = dwg_read_file(in.c_str(), &dwg);
    if (e >= DWG_ERR_CRITICAL) { err = "LibreDWG no pudo leer el DWG (código " + std::to_string(e) + ")"; dwg_free(&dwg); return false; }
    Bit_Chain dat; std::memset(&dat, 0, sizeof dat);
    dat.fh = fopen(out.c_str(), "wb");
    if (!dat.fh) { err = "No se pudo crear el DXF temporal"; dwg_free(&dwg); return false; }
    dat.version = dwg.header.version; dat.from_version = dwg.header.from_version;
    e = dwg_write_dxf(&dat, &dwg);
    fclose(dat.fh); dwg_free(&dwg);
    if (e >= DWG_ERR_CRITICAL) { err = "LibreDWG no pudo convertir a DXF (código " + std::to_string(e) + ")"; return false; }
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
