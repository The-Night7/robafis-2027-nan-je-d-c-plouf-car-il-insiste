#!/usr/bin/env bash
# Compila el firmware REAL (robot/ColonyAFIS) para el PC con el mundo simulado
# y ejecuta los escenarios.  Uso:  ./simular.sh [autotest|partida|todo] [semilla]
set -euo pipefail
aqui="$(cd "$(dirname "$0")" && pwd)"
fw="$aqui/../ColonyAFIS"
obra="$(mktemp -d)"
trap 'rm -rf "$obra"' EXIT

cp "$fw"/*.h "$fw"/*.cpp "$obra"/
cp "$fw/ColonyAFIS.ino" "$obra/ColonyAFIS.cpp"
cp -r "$aqui/mock/." "$obra/"
cp "$aqui/fisica.cpp" "$obra/"

g++ -std=c++17 -O2 -w -I"$obra" -include "$obra/Arduino.h" "$obra"/*.cpp -o "$obra/sim"
"$obra/sim" "${1:-todo}" "${2:-12345}"
