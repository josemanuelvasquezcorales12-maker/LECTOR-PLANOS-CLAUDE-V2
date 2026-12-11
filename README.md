# Lector para Chavín

Visor Android **offline** de planos `.dwg` / `.dxf` para campo. Kotlin nativo + motor C++17 con OpenGL ES 3.0 (MSAA 4x).
Sin Flutter, sin WebView, sin Canvas 2D.

## Cómo funciona (resumen técnico)
| Pieza | Detalle |
|---|---|
| Lectura | DXF: parser streaming (mmap) en hilo de fondo. DWG: **GNU LibreDWG** (estático, NDK) lo convierte a DXF temporal y pasa por el mismo parser. |
| Filtros al vuelo | Capas apagadas (`62<0`) / congeladas (`70&1`) y Espacio Papel (`67=1`) **nunca** se cargan en RAM ni GPU. |
| Geometría | Todo se tesela una vez y se sube a VBO (por capa y troceado espacial de 16 384 instancias, con *frustum culling* por trozo). |
| Zoom/paneo | Solo cambia la cámara (uniforms). Ninguna caché raster ⇒ nítido a cualquier zoom. |
| Líneas | Instancias de 40 B expandidas en el vertex shader (grosor en px, patrones DASHED/HIDDEN/CENTER/DASHDOT en el fragment shader). |
| Texto | Atlas SDF (Roboto del sistema rasterizado una vez al arrancar; SDF calculado en C++) dibujado 100 % en GPU. Color por *uniform*. |
| Precisión | Coordenadas locales respecto a un origen robusto (mediana) ⇒ UTM de 8 000 000 m sin temblor. |
| Color | TrueColor (420) > ACI (62), ByLayer/ByBlock, Color 7 automático (blanco/negro según fondo) por *uniform*. |
| OCS | Algoritmo del eje arbitrario (vector de extrusión `230<0` incluido) en INSERT, polilíneas, círculos, arcos, SOLID, TEXT. |

## Subir a GitHub y obtener el APK
1. Cree un repositorio vacío en GitHub (p. ej. `lector-para-chavin`).
2. En esta carpeta:
   ```bash
   git init && git add . && git commit -m "Lector para Chavín"
   git branch -M main
   git remote add origin https://github.com/TU_USUARIO/lector-para-chavin.git
   git push -u origin main
   ```
3. Abra la pestaña **Actions** → workflow **Build APK (Lector para Chavín)** (se ejecuta solo con cada *push*; también puede lanzarlo con *Run workflow*).
4. Cuando termine (≈15–30 min la primera vez, por LibreDWG; luego usa caché), entre a la ejecución y descargue el artefacto **app-release-apk** (ZIP que contiene `app-release.apk`).
5. Pase el APK al teléfono e instálelo (permita "orígenes desconocidos").

**Firma:** sin configuración, el workflow genera un keystore temporal. Para que las actualizaciones se instalen sobre versiones anteriores, cree un keystore propio y añada estos *secrets* en *Settings → Secrets → Actions*: `KEYSTORE_BASE64` (`base64 -w0 mi.jks`), `KEYSTORE_PASSWORD`, `KEY_ALIAS`, `KEY_PASSWORD`.

**Revise el paso "Verificar LibreDWG"** en el log: si muestra una advertencia, el APK se genera igual pero **ese ABI solo abrirá DXF** (el script de LibreDWG está en `scripts/build_libredwg.sh`).

## Uso
* **Abrir:** botón *ABRIR*, o "Abrir con…" desde WhatsApp / gestor de archivos. Cada plano abierto se copia al almacenamiento interno (historial de 10).
* **Texto:** colores predefinidos + RGB + *Original del plano* (cambio instantáneo).
* **LWT / Plumillas-CTB:** abre siempre en `LWT: OFF` (≈1 px). ON: multiplicador 0.5x–3.5x y origen nativo o tabla CTB por ACI (mm).
* **Acotar:** Alineada / Horizontal / Vertical. Arrastre: la mira se coloca ~68 dp **sobre** el dedo; imanta a extremos (□ verde) y puntos medios (△ verde). Al soltar se fija el punto.
* **Fondo / Capas / Encuadrar (también doble toque) / Pantalla completa (☰ para restaurar).**

## Qué se validó y qué no
Validado en el entorno de desarrollo (Linux): compilación del motor C++, parser + constructor de escena con ASan/UBSan, y renderizado real OpenGL ES 3.2 (Mesa) de líneas, arcos por *bulge*, elipses, splines, SOLID, patrones de línea y MSAA-off. **No** se compiló aquí el lado Kotlin/Gradle ni el NDK/LibreDWG: la primera ejecución del workflow es la prueba. Si falla, el log indica el archivo y línea exactos.

## Limitaciones conocidas (honestas)
* **HATCH, IMAGE, WIPEOUT, 3DSOLID, sombreados**: no se dibujan.
* **Tipografías SHX/TTF del plano**: se usa una sola fuente sans (Roboto); la métrica y el ancho pueden diferir de AutoCAD.
* **Tipos de línea complejos** (con texto/formas): se dibujan como guiones simples (hasta 6 elementos).
* **DWG**: depende de LibreDWG; DWG muy nuevos/complejos pueden fallar o perder entidades. Con un DXF el resultado es el más fiel.
* **ACAD_TABLE / DIMENSION**: se dibujan desde su bloque anónimo (`*T`, `*D`); si el archivo no lo contiene no se regeneran.
* DXF **binario** no soportado (guardar como ASCII).
* Un SDF no es MSDF: a zoom extremo las esquinas del texto se redondean ligeramente.
