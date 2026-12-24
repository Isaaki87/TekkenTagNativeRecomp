// SPDX-License-Identifier: MIT
// ACABADO DE HIERRO F1B: registro de cada sesion para el diagnostico. Solo lee contadores que ya existen.
#pragma once
#include <windows.h>
#include <dxgi1_2.h>
#include <cstdlib>
#include <string>

namespace sesion {
struct Total { double s = 0, imagenes = 0, cuadros = 0, lentos = 0, sin_foco = 0, mini = 0, silencio = 0; int perdidas = 0, minimizadas = 0; bool audio = false; std::string optimizaciones; };
inline Total g_total;
inline bool activo() { static const bool on = std::getenv("PS2_BENCH") != nullptr; return on; }   // el launcher lo pone siempre
void evento(int que, int a, int b);
void segundo(double s, double imagenes, double cpu_s, double emu_ms, double vu_ms, double gs_ms, bool hay_gpu, double gpu_ms, double cola);
void fin();
// Version del controlador de la tarjeta en uso. Sirve para las tres API: se busca por nombre en DXGI.
inline std::string controlador(const std::string &gpu) {
    std::string r = "no disponible";
    const HMODULE m = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return r;
    using Crear = HRESULT(WINAPI *)(REFIID, void **);
    IDXGIFactory1 *f = nullptr;
    if (const auto crear = reinterpret_cast<Crear>(reinterpret_cast<void *>(GetProcAddress(m, "CreateDXGIFactory1"))); crear && SUCCEEDED(crear(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&f)))) {
        IDXGIAdapter1 *a = nullptr;
        for (UINT i = 0; r == "no disponible" && f->EnumAdapters1(i, &a) == S_OK; ++i) {
            DXGI_ADAPTER_DESC1 d{};
            char name[256] = {};
            LARGE_INTEGER v{};
            if (SUCCEEDED(a->GetDesc1(&d)) && WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, name, sizeof name, nullptr, nullptr) && !gpu.empty() && gpu.find(name) != std::string::npos && SUCCEEDED(a->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v)))
                r = std::to_string(HIWORD(v.HighPart)) + "." + std::to_string(LOWORD(v.HighPart)) + "." + std::to_string(HIWORD(v.LowPart)) + "." + std::to_string(LOWORD(v.LowPart));
            a->Release();
        }
        f->Release();
    }
    FreeLibrary(m);
    return r;
}
}
