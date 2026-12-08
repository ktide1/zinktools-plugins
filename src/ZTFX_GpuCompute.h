/*
 * ZTFX_GpuCompute.h - a small Direct3D 11 compute harness the plugin owns.
 *
 * WHY NOT AE's GPU PIPELINE
 * After Effects will hand an effect a GPU device through PF_GPUDeviceSuite, but
 * on Windows with an NVIDIA card the framework it hands you is CUDA, and
 * compiling a CUDA kernel needs the ~3 GB CUDA Toolkit on every build machine.
 * It also requires converting the effect to Smart FX and 32-bit float
 * throughout. That is a lot of moving parts to buy one thing: a fast raymarch.
 *
 * So the plugin brings its own compute device. D3D11 is present on every
 * supported Windows box, d3dcompiler_47.dll compiles HLSL at runtime so there
 * is no shader toolchain and no extra binary to ship, and it works whatever
 * "Mercury GPU Acceleration" is set to. The cost is one readback per frame -
 * about 8 MB at 1080p, which is well under a millisecond and irrelevant next to
 * a volume march.
 *
 * EVERY ENTRY POINT FAILS SOFT. If there is no device, no compiler, or the
 * shader will not build, this reports false and the caller renders on the CPU.
 * A plugin that dies because a driver is old is worse than a slow one.
 *
 * THREADING. The D3D11 device is free-threaded for resource creation but the
 * immediate context is NOT, and AE renders frames on several threads. Every
 * context touch here is inside `lock()`. One dispatch per frame means that
 * serialisation costs nothing real.
 */

#ifndef ZTFX_GPUCOMPUTE_H
#define ZTFX_GPUCOMPUTE_H

#ifdef _WIN32

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

// ZTFX_License.h does `#undef far` / `#undef near` so the suite can use those
// as ordinary identifiers, and the Windows SDK defines FAR *as* `far`. Any
// COM header pulled in after that expands `LPMALLOC FAR * p` to an undeclared
// token and buries you in "missing ',' before '*'" from inside the SDK. FAR
// and NEAR are no-ops on Win32 and Win64, so neutralising them here makes this
// header safe at any point in an include order rather than only at one.
#undef FAR
#define FAR
#undef NEAR
#define NEAR

#include <d3d11.h>
#include <d3dcompiler.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <mutex>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace ztgpu {

template <class T> inline void safeRelease(T*& p) { if (p) { p->Release(); p = 0; } }

// A GPU buffer that can be re-uploaded without being rebuilt when the size is
// unchanged. Volume data is large and mostly static across a scrub, so avoiding
// the recreate is most of the win.
struct Buffer {
    ID3D11Buffer*             buf = 0;
    ID3D11ShaderResourceView* srv = 0;
    ID3D11UnorderedAccessView* uav = 0;
    ID3D11Buffer* staging = 0;
    size_t bytes = 0;
    UINT   stride = 0;
    bool   isUav = false;

    void release() { safeRelease(srv); safeRelease(uav); safeRelease(staging); safeRelease(buf); bytes = 0; }
};

class Device {
public:
    ~Device() { shutdown(); }

    std::mutex& lock() { return m_mutex; }
    bool ready() const { return m_dev != 0; }
    const std::string& error() const { return m_error; }
    const std::string& adapter() const { return m_adapter; }

    bool init() {
        if (m_dev) return true;
        if (m_tried) return false;          // do not retry a broken driver every frame
        m_tried = true;

        static const D3D_FEATURE_LEVEL want[] = {
            D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0
        };
        D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;
        HRESULT hr = D3D11CreateDevice(
            0, D3D_DRIVER_TYPE_HARDWARE, 0, 0, want,
            (UINT)(sizeof(want) / sizeof(want[0])), D3D11_SDK_VERSION,
            &m_dev, &got, &m_ctx);
        if (FAILED(hr) || !m_dev) {
            // A machine with no usable hardware device still renders, on the CPU.
            m_error = "no Direct3D 11 hardware device";
            shutdown();
            return false;
        }
        // Compute shaders need 11_0; 10_x exposes only a crippled CS 4.0.
        if (got < D3D_FEATURE_LEVEL_11_0) {
            m_error = "GPU does not support compute shader 5.0";
            shutdown();
            return false;
        }
        readAdapterName();
        return true;
    }

    void shutdown() {
        safeRelease(m_ctx);
        safeRelease(m_dev);
    }

    // Called on host global setdown, when the effect can be initialized again.
    void reset() { shutdown(); m_tried = false; m_error.clear(); m_adapter.clear(); }

    ID3D11Device* dev() { return m_dev; }
    ID3D11DeviceContext* ctx() { return m_ctx; }

    /*
     * Compile HLSL from source, with the resulting bytecode cached on disk.
     *
     * Optimised compilation of the volume kernel takes about two seconds. That
     * is once per process, but "once per process" means every time After
     * Effects restarts, and it lands as a stall the first time you touch the
     * effect. The bytecode is deterministic for a given source, so it is
     * written to a cache file keyed by a hash of the source; a warm cache turns
     * two seconds into a few milliseconds.
     *
     * A stale or corrupt cache file cannot break anything: if the blob will not
     * load it just compiles, and any filesystem failure is ignored.
     */
    ID3D11ComputeShader* compile(const char* source, const char* entry, std::string& err) {
        if (!m_dev) { err = "no device"; return 0; }

        const std::string key = cacheKey(source, entry);
        std::vector<char> blob;
        if (loadBlob(key, blob) && !blob.empty()) {
            ID3D11ComputeShader* cs = 0;
            if (SUCCEEDED(m_dev->CreateComputeShader(blob.data(), blob.size(), 0, &cs)) && cs)
                return cs;                      // warm cache
        }

        ID3DBlob* code = 0;
        ID3DBlob* msg = 0;
        const UINT flags = D3DCOMPILE_OPTIMIZATION_LEVEL3 | D3DCOMPILE_ENABLE_STRICTNESS;
        HRESULT hr = D3DCompile(source, std::strlen(source), "ztvdb", 0, 0,
                                entry, "cs_5_0", flags, 0, &code, &msg);
        if (FAILED(hr) || !code) {
            err = msg ? std::string((const char*)msg->GetBufferPointer())
                      : std::string("shader compile failed");
            safeRelease(msg);
            safeRelease(code);
            return 0;
        }
        safeRelease(msg);
        ID3D11ComputeShader* cs = 0;
        hr = m_dev->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), 0, &cs);
        if (SUCCEEDED(hr) && cs)
            saveBlob(key, (const char*)code->GetBufferPointer(), code->GetBufferSize());
        safeRelease(code);
        if (FAILED(hr) || !cs) { err = "CreateComputeShader failed"; return 0; }
        return cs;
    }

    // Structured buffer, read-only in the shader.
    bool makeStructured(Buffer& b, const void* data, size_t count, UINT stride) {
        if (!stride || count > UINT32_MAX / stride) return false;
        if (!count) { count = 1; data = nullptr; }
        const size_t bytes = count * stride;
        if (b.buf && b.bytes == bytes && b.stride == stride && !b.isUav) {
            if (data) m_ctx->UpdateSubresource(b.buf, 0, 0, data, 0, 0);
            return true;
        }
        b.release();
        D3D11_BUFFER_DESC bd;
        std::memset(&bd, 0, sizeof(bd));
        bd.ByteWidth = (UINT)bytes;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bd.StructureByteStride = stride;
        D3D11_SUBRESOURCE_DATA sd;
        std::memset(&sd, 0, sizeof(sd));
        sd.pSysMem = data;
        if (FAILED(m_dev->CreateBuffer(&bd, data ? &sd : 0, &b.buf))) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv;
        std::memset(&sv, 0, sizeof(sv));
        sv.Format = DXGI_FORMAT_UNKNOWN;
        sv.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
        sv.BufferEx.NumElements = (UINT)count;
        if (FAILED(m_dev->CreateShaderResourceView(b.buf, &sv, &b.srv))) { b.release(); return false; }
        b.bytes = bytes;
        b.stride = stride;
        b.isUav = false;
        return true;
    }

    // Writable structured buffer plus its staging twin, for the output image.
    bool makeOutput(Buffer& b, size_t count, UINT stride) {
        if (!count || !stride || count > UINT32_MAX / stride) return false;
        const size_t bytes = count * stride;
        if (b.buf && b.bytes == bytes && b.stride == stride && b.isUav) return true;
        b.release();
        D3D11_BUFFER_DESC bd;
        std::memset(&bd, 0, sizeof(bd));
        bd.ByteWidth = (UINT)bytes;
        bd.Usage = D3D11_USAGE_DEFAULT;
        bd.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
        bd.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        bd.StructureByteStride = stride;
        if (FAILED(m_dev->CreateBuffer(&bd, 0, &b.buf))) return false;
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud;
        std::memset(&ud, 0, sizeof(ud));
        ud.Format = DXGI_FORMAT_UNKNOWN;
        ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.NumElements = (UINT)count;
        if (FAILED(m_dev->CreateUnorderedAccessView(b.buf, &ud, &b.uav))) { b.release(); return false; }

        bd.Usage = D3D11_USAGE_STAGING;
        bd.BindFlags = 0;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        bd.MiscFlags = 0;
        bd.StructureByteStride = 0;
        if (FAILED(m_dev->CreateBuffer(&bd, 0, &b.staging))) { b.release(); return false; }
        b.bytes = bytes;
        b.stride = stride;
        b.isUav = true;
        return true;
    }

    bool makeConstants(ID3D11Buffer** cb, const void* data, size_t bytes) {
        const size_t padded = (bytes + 15) & ~(size_t)15;   // cbuffers are 16-byte aligned
        if (!*cb) {
            D3D11_BUFFER_DESC bd;
            std::memset(&bd, 0, sizeof(bd));
            bd.ByteWidth = (UINT)padded;
            bd.Usage = D3D11_USAGE_DYNAMIC;
            bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            if (FAILED(m_dev->CreateBuffer(&bd, 0, cb))) return false;
        }
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(m_ctx->Map(*cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
        std::memcpy(m.pData, data, bytes);
        m_ctx->Unmap(*cb, 0);
        return true;
    }

    bool readback(Buffer& out, void* dst, size_t bytes) {
        if (!out.staging || !out.buf || !dst || bytes > out.bytes) return false;
        m_ctx->CopyResource(out.staging, out.buf);
        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(m_ctx->Map(out.staging, 0, D3D11_MAP_READ, 0, &m))) return false;
        std::memcpy(dst, m.pData, bytes);
        m_ctx->Unmap(out.staging, 0);
        return true;
    }

private:
    static std::string cacheKey(const char* source, const char* entry) {
        // FNV-1a over the source and entry point. This is a cache key, not a
        // security boundary; a collision would only mean a shader that fails to
        // create and is then compiled properly.
        uint64_t h = 1469598103934665603ull;
        for (const char* p = source; *p; ++p) { h ^= (unsigned char)*p; h *= 1099511628211ull; }
        for (const char* p = entry;  *p; ++p) { h ^= (unsigned char)*p; h *= 1099511628211ull; }
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%016llx", (unsigned long long)h);
        return std::string(buf);
    }

    static std::string cachePath(const std::string& key) {
        char base[MAX_PATH];
        DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", base, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return std::string();
        std::string dir = std::string(base) + "\\ZinkTools";
        CreateDirectoryA(dir.c_str(), 0);
        dir += "\\shadercache";
        CreateDirectoryA(dir.c_str(), 0);
        return dir + "\\" + key + ".cso";
    }

    static bool loadBlob(const std::string& key, std::vector<char>& out) {
        const std::string p = cachePath(key);
        if (p.empty()) return false;
        FILE* f = 0;
        if (fopen_s(&f, p.c_str(), "rb") != 0 || !f) return false;
        std::fseek(f, 0, SEEK_END);
        const long sz = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        if (sz <= 0 || sz > (1 << 24)) { std::fclose(f); return false; }
        out.resize((size_t)sz);
        const size_t got = std::fread(out.data(), 1, (size_t)sz, f);
        std::fclose(f);
        if (got != (size_t)sz) { out.clear(); return false; }
        return true;
    }

    static void saveBlob(const std::string& key, const char* data, size_t bytes) {
        const std::string p = cachePath(key);
        if (p.empty()) return;
        // Write to a temp name and move it into place, so a half-written file
        // from a crash or a second AE instance is never read back as a shader.
        const std::string tmp = p + ".tmp";
        FILE* f = 0;
        if (fopen_s(&f, tmp.c_str(), "wb") != 0 || !f) return;
        const size_t put = std::fwrite(data, 1, bytes, f);
        std::fclose(f);
        if (put != bytes) { DeleteFileA(tmp.c_str()); return; }
        if (!MoveFileExA(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING))
            DeleteFileA(tmp.c_str());
    }

    void readAdapterName() {
        IDXGIDevice* dxgi = 0;
        if (SUCCEEDED(m_dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgi)) && dxgi) {
            IDXGIAdapter* ad = 0;
            if (SUCCEEDED(dxgi->GetAdapter(&ad)) && ad) {
                DXGI_ADAPTER_DESC d;
                if (SUCCEEDED(ad->GetDesc(&d))) {
                    char buf[256];
                    const int n = WideCharToMultiByte(CP_UTF8, 0, d.Description, -1, buf,
                                                      (int)sizeof(buf) - 1, 0, 0);
                    if (n > 0) { buf[n] = 0; m_adapter = buf; }
                }
                ad->Release();
            }
            dxgi->Release();
        }
    }

    ID3D11Device*        m_dev = 0;
    ID3D11DeviceContext* m_ctx = 0;
    std::string          m_error;
    std::string          m_adapter;
    bool                 m_tried = false;
    std::mutex           m_mutex;
};

} // namespace ztgpu

#endif // _WIN32
#endif // ZTFX_GPUCOMPUTE_H
