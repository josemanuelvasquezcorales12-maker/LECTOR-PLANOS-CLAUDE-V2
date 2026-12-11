#!/usr/bin/env bash
# Compila GNU LibreDWG (libreria estatica) para arm64-v8a y armeabi-v7a con el NDK.
# Resultado: app/src/main/cpp/third_party/libredwg/<ABI>/{lib/libredwg.a,include/*.h}
set -euo pipefail

NDK="${ANDROID_NDK_ROOT:-${ANDROID_NDK_HOME:-}}"
[ -d "$NDK" ] || { echo "Defina ANDROID_NDK_ROOT"; exit 1; }
API=24
VERSIONS=("0.13.3" "0.13.2")
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/app/src/main/cpp/third_party/libredwg"
WORK="$(mktemp -d)"
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
trap 'rm -rf "$WORK"' EXIT

fetched=""
for V in "${VERSIONS[@]}"; do
  for URL in "https://github.com/LibreDWG/libredwg/releases/download/$V/libredwg-$V.tar.xz" \
             "https://ftp.gnu.org/gnu/libredwg/libredwg-$V.tar.xz"; do
    echo ">> Descargando $URL"
    if curl -fsSL --retry 3 -o "$WORK/libredwg.tar.xz" "$URL"; then fetched="$V"; break 2; fi
  done
done
[ -n "$fetched" ] || { echo "No se pudo descargar LibreDWG"; exit 1; }
tar -xf "$WORK/libredwg.tar.xz" -C "$WORK"
SRC="$(ls -d "$WORK"/libredwg-*/ | head -1)"
echo ">> LibreDWG $fetched en $SRC"

build_abi() {
  local ABI="$1" HOST="$2" CCN="$3"
  local B="$WORK/build-$ABI"; mkdir -p "$B"; cd "$B"
  echo ">> Configurando $ABI"
  CC="$TC/${CCN}${API}-clang" AR="$TC/llvm-ar" RANLIB="$TC/llvm-ranlib" STRIP="$TC/llvm-strip" \
  CFLAGS="-O2 -fPIC -Wno-error -Wno-implicit-function-declaration -Wno-int-conversion -Wno-incompatible-pointer-types" \
  ac_cv_func_malloc_0_nonnull=yes ac_cv_func_realloc_0_nonnull=yes \
  "$SRC/configure" --host="$HOST" --disable-shared --enable-static --disable-bindings --disable-docs \
      --disable-dependency-tracking --disable-werror >"$B/configure.log" 2>&1 || { tail -40 "$B/configure.log"; return 1; }
  echo ">> Compilando $ABI"
  make -C src -j"$(nproc)" libredwg.la >"$B/make.log" 2>&1 || { tail -60 "$B/make.log"; return 1; }
  local LIB; LIB="$(find "$B/src" -name libredwg.a | head -1)"
  [ -f "$LIB" ] || { echo "libredwg.a no generado"; return 1; }
  mkdir -p "$OUT/$ABI/lib" "$OUT/$ABI/include"
  cp "$LIB" "$OUT/$ABI/lib/libredwg.a"
  cp "$SRC"/include/*.h "$OUT/$ABI/include/" 2>/dev/null || true
  cp "$SRC"/src/*.h "$OUT/$ABI/include/" 2>/dev/null || true
  cp "$B"/src/*.h "$OUT/$ABI/include/" 2>/dev/null || true
  cp "$B"/config.h "$OUT/$ABI/include/" 2>/dev/null || true
  echo ">> OK $ABI"
}

rc=0
build_abi arm64-v8a   aarch64-linux-android   aarch64-linux-android   || rc=1
build_abi armeabi-v7a arm-linux-androideabi   armv7a-linux-androideabi || rc=1
exit $rc
