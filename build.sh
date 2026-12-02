#!/usr/bin/env bash
# DML-206xqp — construir (y opcionalmente instalar) el plugin CLAP.
#   ./build.sh           -> build/dml206xqp.clap + build/clap_host_test
#   ./build.sh install   -> además copia a ~/.clap/
set -euo pipefail
cd "$(dirname "$0")"

# 1) Cabeceras CLAP (solo headers, sin dependencias)
if [ ! -f third_party/clap/include/clap/entry.h ]; then
  echo "Clonando SDK CLAP (1.2.9)..."
  git clone --depth 1 --branch 1.2.9 https://github.com/free-audio/clap third_party/clap
fi

# 2) Compilar
mkdir -p build
cd build
cmake -DCMAKE_BUILD_TYPE=Release .. >/dev/null
make -j"$(nproc)"

# 3) Prueba rápida sin DAW (mini-host)
./clap_host_test dml206xqp.clap | tail -1

# 4) Instalación opcional
if [ "${1:-}" = "install" ]; then
  mkdir -p "$HOME/.clap"
  cp -f dml206xqp.clap "$HOME/.clap/"
  echo "Instalado en ~/.clap/dml206xqp.clap"
fi
