# Pruebas de escritorio del motor (sin Android)

Compilan el mismo código C++ del visor en Linux. Sirven para depurar el parser/escena y los shaders (Mesa software).

    SRC=app/src/main/cpp
    # parser + escena (con ASan/UBSan)
    g++ -std=c++17 -O1 -fsanitize=address,undefined -I$SRC tools/desktop_test/parse_test.cpp \
        $SRC/font.cpp $SRC/builder.cpp $SRC/dxf.cpp $SRC/finalize.cpp -o parse_test && ./parse_test samples/prueba_basica.dxf
    # render OpenGL ES 3 por software -> out.ppm   (apt install libgles-dev libegl-dev)
    g++ -std=c++17 -O1 -I$SRC tools/desktop_test/render_test.cpp $SRC/font.cpp $SRC/builder.cpp $SRC/dxf.cpp \
        $SRC/finalize.cpp $SRC/engine.cpp $SRC/dwg_convert.cpp -lGLESv2 -lEGL -o render_test
    EGL_PLATFORM=surfaceless ./render_test samples/prueba_basica.dxf
