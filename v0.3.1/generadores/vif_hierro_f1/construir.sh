#!/bin/sh
# VIF DE HIERRO F1 - compila vif/dmac (receta F74 exacta, fuentes de laboratorio) y enlaza sobre cand3-VX (link.cmd de vu0_express_f1/build2, salida propia).
# Variantes: X (V1+V2+V3), D (X + contadores V4, -DVIFH_DIAG), XV1 (solo V1), XV23 (solo V2+V3) para aislamiento.
set -e
L=$(cd "$(dirname "$0")" && pwd -W); W=%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/tekken-phase44-profile/runtime
CXX="/c/Program Files/LLVM/bin/clang++.exe"; FL="-DPS2_GPU -DPS2_WIN_QUEUE_WAKEUP=1 -I$W/include -I$W/src -I%USERPROFILE%/Documents/Codex/2026-11-05/operaci-n-pu-o-de-hierro/work/deps/wgpu-windows/include -O3 -DP45_VU_SPIN_US=20 -DP47_SPSC_FULLWAIT_FIX=1 -DNDEBUG -std=gnu++20 -D_DLL -D_MT -Xclang --dependent-lib=msvcrt"
cc(){ "$CXX" $FL $3 -o "$L/build/$2" -c "$1" 2>> "$L/registros/compile.log"; }
cc "$L/src/vif.cpp" vif_x.obj ""; cc "$L/src/dmac.cpp" dmac_x.obj ""
cc "$L/src/vif.cpp" vif_d.obj "-DVIFH_DIAG"
cc "$W/src/vif.cpp" vif_o.obj ""; cc "$W/src/dmac.cpp" dmac_o.obj ""
python "$L/enlazar.py"
