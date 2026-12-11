/* Conversion DWG -> DXF con GNU LibreDWG (se compila como C, igual que dwg2dxf). */
#include <stdio.h>
#include <string.h>
#include <dwg.h>
#include <bits.h>

int dwg_write_dxf(Bit_Chain *dat, Dwg_Data *dwg);

/* Devuelve 0 si OK; != 0 y mensaje en err si falla. */
int chv_dwg_to_dxf(const char *in, const char *out, char *err, int errLen) {
    Dwg_Data dwg;
    Bit_Chain dat;
    int e;
    memset(&dwg, 0, sizeof dwg);
    e = dwg_read_file(in, &dwg);
    if (e >= DWG_ERR_CRITICAL) {
        snprintf(err, (size_t)errLen, "LibreDWG no pudo leer el DWG (codigo %d)", e);
        dwg_free(&dwg);
        return 1;
    }
    memset(&dat, 0, sizeof dat);
    dat.fh = fopen(out, "wb");
    if (!dat.fh) {
        snprintf(err, (size_t)errLen, "No se pudo crear el DXF temporal");
        dwg_free(&dwg);
        return 2;
    }
    dat.version = dwg.header.version;
    dat.from_version = dwg.header.from_version;
    e = dwg_write_dxf(&dat, &dwg);
    fclose(dat.fh);
    dwg_free(&dwg);
    if (e >= DWG_ERR_CRITICAL) {
        snprintf(err, (size_t)errLen, "LibreDWG no pudo convertir a DXF (codigo %d)", e);
        return 3;
    }
    return 0;
}
