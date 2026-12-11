cmake_minimum_required(VERSION 3.22.1)
project(chavin LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CPP ${CMAKE_CURRENT_SOURCE_DIR}/src/main/cpp)
add_library(chavin SHARED
    ${CPP}/font.cpp ${CPP}/builder.cpp ${CPP}/dxf.cpp ${CPP}/finalize.cpp
    ${CPP}/engine.cpp ${CPP}/dwg_convert.cpp ${CPP}/jni_bridge.cpp)

target_compile_options(chavin PRIVATE -O3 -Wall)

# LibreDWG (opcional): lo genera scripts/build_libredwg.sh por ABI
set(LDWG ${CPP}/third_party/libredwg/${ANDROID_ABI})
if(EXISTS ${LDWG}/lib/libredwg.a)
    message(STATUS "LibreDWG encontrado para ${ANDROID_ABI}")
    target_sources(chavin PRIVATE ${CPP}/dwg_convert_c.c)
    target_compile_definitions(chavin PRIVATE CHV_HAVE_LIBREDWG=1)
    target_include_directories(chavin PRIVATE ${LDWG}/include)
    target_link_libraries(chavin PRIVATE ${LDWG}/lib/libredwg.a)
else()
    message(WARNING "LibreDWG NO encontrado para ${ANDROID_ABI}: solo se podrán abrir DXF")
endif()

target_link_libraries(chavin PRIVATE GLESv3 EGL log android m)
# Alineacion de paginas de 16 KB (Android 15+)
target_link_options(chavin PRIVATE -Wl,-z,max-page-size=16384)
