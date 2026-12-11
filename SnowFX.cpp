// SnowFX - winter atmosphere plugin (ASI) for GTA SA based clients, Direct3D 9, 32-bit.
// Snowfall particles + haze + tint + vignette + screen-space "snow cover".
// Settings: SnowFX.ini next to the .asi (auto-reloads when saved).
// Hotkeys: F9 = on/off, F10 = reload ini.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <d3d9.h>
#include <d3dcommon.h>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <map>

// ------------------------------------------------------------ globals
static HMODULE g_mod = NULL;
static char g_iniPath[MAX_PATH], g_logPath[MAX_PATH];

static void Log(const char* fmt, ...)
{
    FILE* f = fopen(g_logPath, "a");
    if (!f) return;
    va_list ap; va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

struct Cfg
{
    int   enabled = 1;
    // snowfall
    int   particles = 0;
    float speed = 1.4f, size = 1.0f, opacity = 0.85f, wind = 0.35f, turbulence = 0.5f;
    // snow cover (screen-space)
    float cover = 0.82f, grass = 1.0f, ground = 0.9f, gray = 0.35f;
    int   geoMode = 3; float nzMin = 0.55f, nzMax = 0.85f;
    int   snowGreen = 1, snowDry = 1; float dryMin = 38.0f, dryMax = 65.0f, autumnMin = 30.0f;
    float desat = 0.55f, soft = 0.8f; int keepMark = 1;
    // look
    float tone = 0.0f, haze = 0.0f, vignette = 0.0f;
    float tint[3] = { 0.88f, 0.95f, 1.06f };
    float hazeCol[3] = { 0.80f, 0.85f, 0.92f };
    // protect HUD
    int   protect = 1;
    float r1[4] = { 0.00f, 0.66f, 0.22f, 1.00f };
    float r2[4] = { 0.70f, 0.00f, 1.00f, 0.30f };
};
static Cfg g_cfg;
static FILETIME g_iniTime = {};
static DWORD g_lastIniCheck = 0;

static float GetF(const char* sec, const char* key, float def)
{
    char buf[64], d[64];
    sprintf(d, "%g", def);
    GetPrivateProfileStringA(sec, key, d, buf, sizeof(buf), g_iniPath);
    return (float)atof(buf);
}
static void GetRect(const char* sec, const char* key, float* r)
{
    char buf[128], d[128];
    sprintf(d, "%g,%g,%g,%g", r[0], r[1], r[2], r[3]);
    GetPrivateProfileStringA(sec, key, d, buf, sizeof(buf), g_iniPath);
    float a, b, c, e;
    if (sscanf(buf, "%f,%f,%f,%f", &a, &b, &c, &e) == 4) { r[0] = a; r[1] = b; r[2] = c; r[3] = e; }
}
static void GetCol(const char* sec, const char* key, float* c)
{
    char buf[128], d[128];
    sprintf(d, "%g,%g,%g", c[0], c[1], c[2]);
    GetPrivateProfileStringA(sec, key, d, buf, sizeof(buf), g_iniPath);
    float a, b, e;
    if (sscanf(buf, "%f,%f,%f", &a, &b, &e) == 3) { c[0] = a; c[1] = b; c[2] = e; }
}
static void WriteDefaultIni()
{
    FILE* f = fopen(g_iniPath, "w");
    if (!f) return;
    fputs(
"; SnowFX settings. Save the file - changes apply in game within a second.\n"
"; F9 = on/off, F10 = force reload\n"
"\n[Snow]\n"
"Enabled=1\n"
"; number of snowflakes on screen (0..8000), 0 = none\n"
"Particles=0\n"
"; fall speed multiplier (1.0 = normal)\n"
"Speed=1.4\n"
"; flake size multiplier\n"
"Size=1.0\n"
"; flake opacity 0..1\n"
"Opacity=0.85\n"
"; wind: negative = left, positive = right\n"
"Wind=0.35\n"
"; random sway 0..2\n"
"Turbulence=0.5\n"
"\n[Cover]\n"
"; how much of the world gets covered with snow 0..1 (0 = off)\n"
"Amount=0.82\n"
"; Mode: 3 = both (recommended), 2 = snow TEXTURES only (green grass/leaves/trees -> snow), 1 = geometry only (snow on every flat surface: ground, roofs, car tops), 0 = screen colors (camera filter). F8 cycles in game\n"
"Mode=3\n"
"; Mode 2: turn green textures (grass, leaves, trees) into snow\n"
"Green=1\n"
"; Mode 2: also yellow/brown textures (dry grass, sand, dirt)\n"
"Dry=1\n"
"; Mode 2/3: hue window (degrees) of yellow/brown textures that count: 38..65 = sand, dry grass. Lower DryHueMin (e.g. 20) to also whiten soil, but wood and brick may turn white too\n"
"DryHueMin=38\n"
"DryHueMax=65\n"
"; Mode 2: yellow/orange leaves (textures with alpha) from this hue (degrees) up to DryHueMax get snow too. Lower to 15 to include red/orange leaves\n"
"AutumnHueMin=30\n"
"; geometry mode: surface counts as flat when its up-facing value is above NormalMin, full snow at NormalMax (0..1)\n"
"NormalMin=0.55\n"
"NormalMax=0.85\n"
"; weights for Mode=0: grass/leaves, soil/sand/dry grass/roofs, gray surfaces (asphalt, concrete)\n"
"Grass=1.0\n"
"Ground=0.9\n"
"Gray=0.35\n"
"\n[World]\n"
"; Mode 1/3: winter look of every world texture (0 = off, 1 = fully gray-blue)\n"
"Desaturate=0.55\n"
"; Mode 1/3: blur of snowy surfaces (soft look), 0..3\n"
"Soft=0.8\n"
"; Mode 1/3: 1 = white/yellow road markings and other bright painted lines stay visible\n"
"KeepMarkings=1\n"
"\n[Look]\n"
"; screen filters, all OFF by default. color grading 0..1\n"
"Tone=0.0\n"
"; haze (fog veil) 0..1\n"
"Haze=0.0\n"
"; dark screen edges 0..1\n"
"Vignette=0.0\n"
"TintColor=0.88,0.95,1.06\n"
"HazeColor=0.80,0.85,0.92\n"
"\n[Protect]\n"
"; areas of the screen left untouched (HUD, minimap). x0,y0,x1,y1 in 0..1 of the screen\n"
"Enabled=1\n"
"Rect1=0.00,0.66,0.22,1.00\n"
"Rect2=0.70,0.00,1.00,0.30\n", f);
    fclose(f);
}
static void LoadCfg()
{
    if (GetFileAttributesA(g_iniPath) == INVALID_FILE_ATTRIBUTES) WriteDefaultIni();
    Cfg c;
    c.enabled = (int)GetF("Snow", "Enabled", 1);
    c.particles = (int)GetF("Snow", "Particles", 0);
    if (c.particles < 0) c.particles = 0;
    if (c.particles > 8000) c.particles = 8000;
    c.speed = GetF("Snow", "Speed", 1.4f);
    c.size = GetF("Snow", "Size", 1.0f);
    c.opacity = GetF("Snow", "Opacity", 0.85f);
    c.wind = GetF("Snow", "Wind", 0.35f);
    c.turbulence = GetF("Snow", "Turbulence", 0.5f);
    c.cover = GetF("Cover", "Amount", 0.82f);
    c.grass = GetF("Cover", "Grass", 1.0f);
    c.ground = GetF("Cover", "Ground", 0.9f);
    c.gray = GetF("Cover", "Gray", 0.35f);
    c.geoMode = (int)GetF("Cover", "Mode", 3);
    c.desat = GetF("World", "Desaturate", 0.55f);
    c.soft = GetF("World", "Soft", 0.8f);
    c.keepMark = (int)GetF("World", "KeepMarkings", 1);
    c.snowGreen = (int)GetF("Cover", "Green", 1);
    c.snowDry = (int)GetF("Cover", "Dry", 1);
    c.dryMin = GetF("Cover", "DryHueMin", 38.0f);
    c.dryMax = GetF("Cover", "DryHueMax", 65.0f);
    c.autumnMin = GetF("Cover", "AutumnHueMin", 30.0f);
    c.nzMin = GetF("Cover", "NormalMin", 0.55f);
    c.nzMax = GetF("Cover", "NormalMax", 0.85f);
    c.tone = GetF("Look", "Tone", 0.0f);
    c.haze = GetF("Look", "Haze", 0.0f);
    c.vignette = GetF("Look", "Vignette", 0.0f);
    GetCol("Look", "TintColor", c.tint);
    GetCol("Look", "HazeColor", c.hazeCol);
    c.protect = (int)GetF("Protect", "Enabled", 1);
    GetRect("Protect", "Rect1", c.r1);
    GetRect("Protect", "Rect2", c.r2);
    int prevEnabled = g_cfg.enabled;
    g_cfg = c;
    (void)prevEnabled;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExA(g_iniPath, GetFileExInfoStandard, &fad)) g_iniTime = fad.ftLastWriteTime;
}
static void CheckIniReload()
{
    DWORD now = GetTickCount();
    if (now - g_lastIniCheck < 700) return;
    g_lastIniCheck = now;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExA(g_iniPath, GetFileExInfoStandard, &fad))
        if (CompareFileTime(&fad.ftLastWriteTime, &g_iniTime) != 0) { Sleep(30); LoadCfg(); Log("ini reloaded"); }
}

// ------------------------------------------------------------ shader
static const char* kPS =
"sampler2D S : register(s0);\n"
"float4 A : register(c0);\n"   // cover, grassW, groundW, grayW
"float4 B : register(c1);\n"   // tone, haze, vignette, aspect
"float4 T : register(c2);\n"   // tint rgb
"float4 H : register(c3);\n"   // haze rgb
"float4 R1 : register(c4);\n"  // protect rect 1
"float4 R2 : register(c5);\n"  // protect rect 2
"float4 main(float2 uv : TEXCOORD0) : COLOR0 {\n"
"  float3 o = tex2D(S, uv).rgb;\n"
"  float3 c = o;\n"
"  float mx = max(c.r, max(c.g, c.b));\n"
"  float mn = min(c.r, min(c.g, c.b));\n"
"  float lum = dot(c, float3(0.299, 0.587, 0.114));\n"
"  float sat = (mx - mn) / (mx + 0.02);\n"
"  float green = saturate((c.g - max(c.r, c.b)) * 5.0);\n"
"  float warm = saturate((c.r - c.b) * 3.0) * saturate(sat * 2.5);\n"
"  float gray = saturate(1.0 - sat * 4.0) * saturate((lum - 0.10) * 4.0) * saturate((0.75 - lum) * 5.0);\n"
"  float m = saturate(green * A.y + warm * A.z + gray * A.w) * A.x;\n"
"  float3 snow = lerp(float3(0.74, 0.80, 0.90), float3(0.97, 0.98, 1.0), saturate(lum * 1.5 + 0.1));\n"
"  snow = snow * (0.85 + 0.25 * lum);\n"
"  c = lerp(c, snow, m);\n"
"  float g = dot(c, float3(0.299, 0.587, 0.114));\n"
"  c = lerp(c, g * T.rgb, B.x);\n"
"  float band = 0.35 + 0.65 * saturate(1.0 - abs(uv.y - 0.42) * 2.2);\n"
"  c = lerp(c, H.rgb, B.y * band);\n"
"  float2 d = (uv - 0.5) * float2(B.w, 1.0);\n"
"  c = c * (1.0 - B.z * saturate(dot(d, d) * 1.3 - 0.12));\n"
"  float2 i1 = step(R1.xy, uv) * step(uv, R1.zw);\n"
"  float2 i2 = step(R2.xy, uv) * step(uv, R2.zw);\n"
"  float p = max(i1.x * i1.y, i2.x * i2.y);\n"
"  return float4(lerp(c, o, p), 1.0);\n"
"}\n";


// ---- geometry mode shaders (replace fixed-function for flat static world draws)
static const char* kVSGeo =
"float4 M0 : register(c0); float4 M1 : register(c1); float4 M2 : register(c2); float4 M3 : register(c3);\n"
"float4 O0 : register(c4); float4 O1 : register(c5); float4 O2 : register(c6); float4 O3 : register(c7);\n"
"struct VI { float4 pos : POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
"struct VO { float4 p : POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; float3 wp : TEXCOORD1; float d : TEXCOORD2; };\n"
"VO main(VI v) {\n"
"  VO o; float3 q = v.pos.xyz;\n"
"  o.p = q.x * M0 + q.y * M1 + q.z * M2 + M3;\n"
"  o.wp = q.x * O0.xyz + q.y * O1.xyz + q.z * O2.xyz + O3.xyz;\n"
"  o.col = v.col; o.uv = v.uv; o.d = o.p.w;\n"
"  return o;\n"
"}\n";
static const char* kPSGeo =
"sampler2D S : register(s0);\n"
"float4 P : register(c0);\n"    // cover, nzMin, nzMax, soft
"float4 FC : register(c1);\n"   // fog color rgb, enabled
"float4 FD : register(c2);\n"   // fog start, fog end
"float4 W : register(c3);\n"    // desaturate, keepMarkings
"float4 T : register(c4);\n"    // winter tint rgb
"struct PI { float4 col : COLOR0; float2 uv : TEXCOORD0; float3 wp : TEXCOORD1; float d : TEXCOORD2; };\n"
"float4 main(PI i) : COLOR0 {\n"
"  float3 n = cross(ddx(i.wp), ddy(i.wp));\n"
"  float nz = abs(n.z) / (length(n) + 0.000001);\n"
"  float up = smoothstep(P.y, P.z, nz);\n"
"  float4 t = tex2Dbias(S, float4(i.uv, 0.0, P.w * up));\n"
"  float4 c = t * i.col;\n"
"  float g0 = dot(c.rgb, float3(0.299, 0.587, 0.114));\n"
"  c.rgb = lerp(c.rgb, g0 * T.rgb, W.x);\n"
"  float tl = dot(t.rgb, float3(0.299, 0.587, 0.114));\n"
"  float mx = max(t.r, max(t.g, t.b));\n"
"  float mn = min(t.r, min(t.g, t.b));\n"
"  float sat = (mx - mn) / (mx + 0.02);\n"
"  float white = smoothstep(0.62, 0.82, tl) * (1.0 - smoothstep(0.12, 0.30, sat));\n"
"  float yellow = smoothstep(0.45, 0.65, t.r) * smoothstep(0.35, 0.55, t.g) * (1.0 - smoothstep(0.25, 0.45, t.b));\n"
"  float mark = saturate(white + yellow) * W.y;\n"
"  float melt = lerp(0.55, 1.0, smoothstep(0.20, 0.55, tl));\n"
"  float m = up * P.x * (1.0 - mark) * melt;\n"
"  float2 cell = floor(i.wp.xy * 2.0);\n"
"  float h = frac(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453);\n"
"  float3 snow = float3(0.88, 0.92, 0.98) * (0.80 + 0.22 * g0) * (0.94 + 0.08 * h);\n"
"  c.rgb = lerp(c.rgb, snow, m);\n"
"  float f = saturate((FD.y - i.d) / max(FD.y - FD.x, 1.0));\n"
"  c.rgb = lerp(c.rgb, FC.rgb, (1.0 - f) * FC.w);\n"
"  return c;\n"
"}\n";

typedef HRESULT(WINAPI* D3DCompile_t)(LPCVOID, SIZE_T, LPCSTR, const void*, void*, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob**, ID3DBlob**);
typedef HRESULT(WINAPI* D3DXCompileShader_t)(LPCSTR, UINT, const void*, void*, LPCSTR, LPCSTR, DWORD, ID3DBlob**, ID3DBlob**, void**);

static ID3DBlob* CompileShader(const char* src, const char* prof)
{
    ID3DBlob* code = NULL; ID3DBlob* err = NULL;
    HMODULE h = LoadLibraryA("d3dcompiler_47.dll");
    if (!h) h = LoadLibraryA("d3dcompiler_43.dll");
    if (h)
    {
        D3DCompile_t f = (D3DCompile_t)GetProcAddress(h, "D3DCompile");
        if (f)
        {
            HRESULT r = f(src, strlen(src), "snowfx", NULL, NULL, "main", prof, 0, 0, &code, &err);
            if (SUCCEEDED(r) && code) { if (err) err->Release(); return code; }
            if (err) { Log("D3DCompile(%s): %s", prof, (const char*)err->GetBufferPointer()); err->Release(); err = NULL; }
        }
    }
    for (int v = 43; v >= 24; --v)
    {
        char name[32]; sprintf(name, "d3dx9_%d.dll", v);
        HMODULE hx = LoadLibraryA(name);
        if (!hx) continue;
        D3DXCompileShader_t f = (D3DXCompileShader_t)GetProcAddress(hx, "D3DXCompileShader");
        if (!f) continue;
        HRESULT r = f(src, (UINT)strlen(src), NULL, NULL, "main", prof, 0, &code, &err, NULL);
        if (SUCCEEDED(r) && code) { if (err) err->Release(); return code; }
        if (err) { Log("D3DXCompileShader(%s): %s", prof, (const char*)err->GetBufferPointer()); err->Release(); err = NULL; }
        break;
    }
    return NULL;
}

// ------------------------------------------------------------ renderer
struct Vtx { float x, y, z, rhw; DWORD col; float u, v; };
#define FVF_VTX (D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1)

struct Flake { float x, y, z, ph; };

static IDirect3DDevice9* g_dev = NULL;
static IDirect3DTexture9* g_rtTex = NULL;
static IDirect3DSurface9* g_rtSurf = NULL;
static IDirect3DTexture9* g_dot = NULL;
static IDirect3DPixelShader9* g_ps = NULL;
static IDirect3DStateBlock9* g_sb = NULL;
static IDirect3DVertexShader9* g_vsGeo = NULL;
static IDirect3DPixelShader9* g_psGeo = NULL;
static bool g_geoOK = false;
static std::map<void*, int> g_declOK;
static bool g_created = false;
static UINT g_w = 0, g_h = 0;
static std::vector<Flake> g_flakes;
static std::vector<Vtx> g_verts;
static LARGE_INTEGER g_freq, g_last;
static double g_time = 0;
static unsigned g_frames = 0;
static unsigned g_texBuilt = 0, g_texRejected = 0;
static bool g_texDisabled = false;
static unsigned g_st[12] = {};   // stats: 0 checked, 1 swapped, 2 hasVS, 3 hasPS, 4 lighting, 5 noTex, 6 notPlainTex, 7 stage1, 8 badDecl, 9 noTransform


#define SAFE_RELEASE(p) do { if (p) { (p)->Release(); (p) = NULL; } } while (0)

static void ReleaseAll()
{
    SAFE_RELEASE(g_sb);
    SAFE_RELEASE(g_rtSurf);
    SAFE_RELEASE(g_rtTex);
    SAFE_RELEASE(g_dot);
    SAFE_RELEASE(g_ps);
    SAFE_RELEASE(g_vsGeo);
    SAFE_RELEASE(g_psGeo);
    g_geoOK = false;
    g_declOK.clear();
    g_created = false;
}

static float Rnd() { return (float)rand() / (float)RAND_MAX; }

static void CreateAll(IDirect3DDevice9* dev)
{
    g_created = true; // do not retry every frame on failure
    IDirect3DSurface9* bb = NULL;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) { Log("GetBackBuffer failed"); return; }
    D3DSURFACE_DESC d; bb->GetDesc(&d); bb->Release();
    g_w = d.Width; g_h = d.Height;
    Log("backbuffer %ux%u fmt=%d", g_w, g_h, (int)d.Format);

    if (SUCCEEDED(dev->CreateTexture(g_w, g_h, 1, D3DUSAGE_RENDERTARGET, d.Format, D3DPOOL_DEFAULT, &g_rtTex, NULL)) && g_rtTex)
        g_rtTex->GetSurfaceLevel(0, &g_rtSurf);
    else Log("CreateTexture(rt) failed");

    const char* profs[] = { "ps_2_0", "ps_2_a", "ps_2_b" };
    for (int i = 0; i < 3 && !g_ps; ++i)
    {
        ID3DBlob* blob = CompileShader(kPS, profs[i]);
        if (!blob) continue;
        if (SUCCEEDED(dev->CreatePixelShader((const DWORD*)blob->GetBufferPointer(), &g_ps))) Log("pixel shader ok (%s)", profs[i]);
        else { Log("CreatePixelShader failed (%s)", profs[i]); g_ps = NULL; }
        blob->Release();
    }
    if (!g_ps) Log("NO pixel shader: color effects disabled, snowfall only");

    if (SUCCEEDED(dev->CreateTexture(32, 32, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_dot, NULL)) && g_dot)
    {
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(g_dot->LockRect(0, &lr, NULL, 0)))
        {
            for (int y = 0; y < 32; ++y)
            {
                DWORD* row = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch);
                for (int x = 0; x < 32; ++x)
                {
                    float dx = (x - 15.5f) / 15.5f, dy = (y - 15.5f) / 15.5f;
                    float r = sqrtf(dx * dx + dy * dy);
                    float a = 1.0f - r; if (a < 0) a = 0;
                    a = a * a * (3.0f - 2.0f * a);
                    row[x] = ((DWORD)(a * 255.0f) << 24) | 0x00FFFFFF;
                }
            }
            g_dot->UnlockRect(0);
        }
    }
    else Log("CreateTexture(dot) failed");

    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &g_sb))) { g_sb = NULL; Log("CreateStateBlock failed"); }

    ID3DBlob* vb = CompileShader(kVSGeo, "vs_3_0");
    ID3DBlob* pb = CompileShader(kPSGeo, "ps_3_0");
    if (vb && pb && SUCCEEDED(dev->CreateVertexShader((const DWORD*)vb->GetBufferPointer(), &g_vsGeo)) &&
        SUCCEEDED(dev->CreatePixelShader((const DWORD*)pb->GetBufferPointer(), &g_psGeo)))
    { g_geoOK = true; Log("geometry snow shaders ok"); }
    else { SAFE_RELEASE(g_vsGeo); SAFE_RELEASE(g_psGeo); Log("geometry shaders unavailable -> screen mode"); }
    if (vb) vb->Release();
    if (pb) pb->Release();
}

static void FullQuad(IDirect3DDevice9* dev)
{
    Vtx q[4];
    float W = (float)g_w - 0.5f, H = (float)g_h - 0.5f;
    q[0] = { -0.5f, -0.5f, 0.0f, 1.0f, 0xFFFFFFFF, 0.0f, 0.0f };
    q[1] = { W,     -0.5f, 0.0f, 1.0f, 0xFFFFFFFF, 1.0f, 0.0f };
    q[2] = { -0.5f, H,     0.0f, 1.0f, 0xFFFFFFFF, 0.0f, 1.0f };
    q[3] = { W,     H,     0.0f, 1.0f, 0xFFFFFFFF, 1.0f, 1.0f };
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(Vtx));
}

static void BaseStates(IDirect3DDevice9* dev)
{
    D3DVIEWPORT9 vp = { 0, 0, g_w, g_h, 0.0f, 1.0f };
    dev->SetViewport(&vp);
    dev->SetVertexShader(NULL);
    dev->SetFVF(FVF_VTX);
    dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x0000000F);
    dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
}

static void PostPass(IDirect3DDevice9* dev, IDirect3DSurface9* bb)
{
    if (!g_ps || !g_rtTex || !g_rtSurf) return;
    const Cfg& c = g_cfg;
    float scrCover = (c.geoMode == 0) ? c.cover : 0.0f;
    if (scrCover <= 0.001f && c.tone <= 0.001f && c.haze <= 0.001f && c.vignette <= 0.001f) return;
    if (FAILED(dev->StretchRect(bb, NULL, g_rtSurf, NULL, D3DTEXF_NONE))) return;
    float k[6][4] = {
        { scrCover, c.grass, c.ground, c.gray },
        { c.tone, c.haze, c.vignette, (float)g_w / (float)g_h },
        { c.tint[0], c.tint[1], c.tint[2], 0 },
        { c.hazeCol[0], c.hazeCol[1], c.hazeCol[2], 0 },
        { 2, 2, -1, -1 },
        { 2, 2, -1, -1 } };
    if (c.protect) { memcpy(k[4], c.r1, sizeof(float) * 4); memcpy(k[5], c.r2, sizeof(float) * 4); }
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetTexture(0, g_rtTex);
    dev->SetPixelShader(g_ps);
    dev->SetPixelShaderConstantF(0, &k[0][0], 6);
    FullQuad(dev);
    dev->SetPixelShader(NULL);
    dev->SetTexture(0, NULL);
}

static void SnowPass(IDirect3DDevice9* dev, float dt)
{
    const Cfg& c = g_cfg;
    if (!g_dot || c.particles <= 0 || c.opacity <= 0.001f) return;
    if ((int)g_flakes.size() != c.particles)
    {
        g_flakes.resize(c.particles);
        for (size_t i = 0; i < g_flakes.size(); ++i)
        { g_flakes[i].x = Rnd(); g_flakes[i].y = Rnd(); g_flakes[i].z = Rnd(); g_flakes[i].ph = Rnd() * 6.2831f; }
    }
    if (dt > 0.1f) dt = 0.1f;
    float sc = (float)g_h / 1080.0f;
    g_verts.clear();
    g_verts.reserve(g_flakes.size() * 6);
    for (size_t i = 0; i < g_flakes.size(); ++i)
    {
        Flake& f = g_flakes[i];
        float z = f.z;
        f.y += (0.10f + 0.28f * z) * c.speed * dt;
        f.x += (c.wind * (0.02f + 0.06f * z) + sinf((float)g_time * 0.9f + f.ph) * 0.012f * c.turbulence * (0.3f + z)) * dt;
        if (f.y > 1.05f) { f.y -= 1.10f; f.x = Rnd(); }
        if (f.x > 1.05f) f.x -= 1.10f;
        if (f.x < -0.05f) f.x += 1.10f;
        float px = f.x * g_w, py = f.y * g_h;
        float r = (1.2f + 4.2f * z) * c.size * sc;
        float a = c.opacity * (0.30f + 0.70f * z);
        if (a > 1.0f) a = 1.0f;
        DWORD col = ((DWORD)(a * 255.0f) << 24) | 0x00FFFFFF;
        Vtx v0 = { px - r, py - r, 0, 1, col, 0, 0 };
        Vtx v1 = { px + r, py - r, 0, 1, col, 1, 0 };
        Vtx v2 = { px - r, py + r, 0, 1, col, 0, 1 };
        Vtx v3 = { px + r, py + r, 0, 1, col, 1, 1 };
        g_verts.push_back(v0); g_verts.push_back(v1); g_verts.push_back(v2);
        g_verts.push_back(v2); g_verts.push_back(v1); g_verts.push_back(v3);
    }
    if (g_verts.empty()) return;
    dev->SetPixelShader(NULL);
    dev->SetTexture(0, g_dot);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(g_verts.size() / 3), &g_verts[0], sizeof(Vtx));
    dev->SetTexture(0, NULL);
}

static bool g_keyToggle = false, g_keyReload = false, g_keyMode = false;
static void Hotkeys()
{
    DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (pid != GetCurrentProcessId()) return;
    bool t = (GetAsyncKeyState(VK_F9) & 0x8000) != 0;
    bool r = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    if (t && !g_keyToggle) { g_cfg.enabled = !g_cfg.enabled; Log("toggle -> %d", g_cfg.enabled); }
    if (r && !g_keyReload) { LoadCfg(); Log("manual reload"); }
    bool m = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
    if (m && !g_keyMode) { g_cfg.geoMode = (g_cfg.geoMode + 1) % 4; Log("cover mode -> %d", g_cfg.geoMode); }
    g_keyMode = m;
    g_keyToggle = t; g_keyReload = r;
}

static void Render(IDirect3DDevice9* dev)
{
    if (g_dev && dev != g_dev) return;               // only the first (main) device
    if (!g_dev)
    {
        IDirect3DSurface9* bb = NULL;
        if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || !bb) return;
        D3DSURFACE_DESC d; bb->GetDesc(&d); bb->Release();
        if (d.Width < 640 || d.Height < 480) return;  // ignore tiny helper devices
        g_dev = dev;
        QueryPerformanceFrequency(&g_freq); QueryPerformanceCounter(&g_last);
        Log("main device found %p", (void*)dev);
    }
    ++g_frames;
    if (g_frames == 600 || g_frames == 1800 || g_frames == 5400)
    {
        Log("frame %u: geoMode=%d geoOK=%d | draws checked=%u geoSwapped=%u texSwapped=%u alphaSkip=%u | skipped: VS=%u PS=%u lighting=%u noTex=%u notPlainTex=%u stage1=%u badDecl=%u noTransform=%u",
            g_frames, g_cfg.geoMode, (int)g_geoOK, g_st[0], g_st[1], g_st[10], g_st[11], g_st[2], g_st[3], g_st[4], g_st[5], g_st[6], g_st[7], g_st[8], g_st[9]);
        Log("snow textures built=%u rejected(not green/brown)=%u", g_texBuilt, g_texRejected);
        memset(g_st, 0, sizeof(g_st));
    }
    Hotkeys();
    CheckIniReload();
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    float dt = (float)((double)(now.QuadPart - g_last.QuadPart) / (double)g_freq.QuadPart);
    g_last = now; g_time += dt;
    if (!g_cfg.enabled) return;
    {
        const Cfg& q = g_cfg;
        bool need = q.particles > 0 || q.tone > 0.001f || q.haze > 0.001f || q.vignette > 0.001f || (q.geoMode != 2 && q.cover > 0.001f);
        if (!need) return;
    }
    if (!g_created) CreateAll(dev);
    if (!g_sb) return;

    IDirect3DSurface9* bb = NULL; IDirect3DSurface9* cur = NULL;
    dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb);
    dev->GetRenderTarget(0, &cur);
    bool same = (bb && cur && bb == cur);
    if (cur) cur->Release();
    if (!same) { SAFE_RELEASE(bb); return; }

    g_sb->Capture();
    BaseStates(dev);
    PostPass(dev, bb);
    SnowPass(dev, dt);
    g_sb->Apply();
    bb->Release();
}

// ------------------------------------------------------------ hooks
typedef HRESULT(WINAPI* EndScene_t)(IDirect3DDevice9*);
typedef HRESULT(WINAPI* Reset_t)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
static EndScene_t oEndScene = NULL;
static Reset_t oReset = NULL;

static HRESULT WINAPI hkEndScene(IDirect3DDevice9* dev)
{
    static bool busy = false;
    if (!busy) { busy = true; Render(dev); busy = false; }
    return oEndScene(dev);
}
static HRESULT WINAPI hkReset(IDirect3DDevice9* dev, D3DPRESENT_PARAMETERS* pp)
{
    if (dev == g_dev) { ReleaseAll(); Log("device reset"); }
    return oReset(dev, pp);
}



// ---- Mode 2: snow textures. Green / yellow-brown world textures get a white copy that is bound instead.
static const GUID kGuidSnow = { 0x5a0f5e01, 0x1b2c, 0x4d3e, { 0x9a, 0x01, 0x53, 0x6e, 0x6f, 0x77, 0x46, 0x58 } };
static const GUID kGuidNo   = { 0x5a0f5e02, 0x1b2c, 0x4d3e, { 0x9a, 0x01, 0x53, 0x6e, 0x6f, 0x77, 0x46, 0x59 } };

static void RGB2HSV(float r, float g, float b, float& h, float& s, float& v)
{
    float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    v = mx / 255.0f;
    float d = mx - mn;
    s = mx > 0 ? d / mx : 0;
    if (d < 1e-3f) { h = 0; return; }
    if (mx == r) h = 60.0f * fmodf((g - b) / d, 6.0f);
    else if (mx == g) h = 60.0f * ((b - r) / d + 2.0f);
    else h = 60.0f * ((r - g) / d + 4.0f);
    if (h < 0) h += 360.0f;
}
static inline float Clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
// how much of this color should become snow (0..1), before the global strength
// foliage = texture has alpha (leaves, bushes): then yellow/orange autumn colors count too
static float SnowWeight(float r, float g, float b, bool foliage)
{
    float h, s, v; RGB2HSV(r, g, b, h, s, v);
    if (v < 0.04f) return 0.0f;
    float w = 0.0f;
    if (g_cfg.snowGreen && h >= 60.0f && h <= 175.0f) w = Clamp01((s - 0.08f) / 0.22f);
    if (g_cfg.snowDry && h >= g_cfg.dryMin && h < g_cfg.dryMax) { float d = Clamp01((s - 0.15f) / 0.25f); if (d > w) w = d; }
    if (foliage && g_cfg.snowGreen && h >= g_cfg.autumnMin && h < 66.0f && v >= 0.50f) { float d = Clamp01((s - 0.20f) / 0.25f); if (d > w) w = d; }
    return w;
}
static void SnowRGB(float& r, float& g, float& b, bool foliage)
{
    float w = SnowWeight(r, g, b, foliage) * Clamp01(g_cfg.cover);
    if (w <= 0.0f) return;
    float lum = (0.299f * r + 0.587f * g + 0.114f * b) / 255.0f;
    float t = Clamp01(lum * 1.6f + 0.15f);
    float k = 0.90f + 0.22f * lum;
    float sr = (208.0f + (248.0f - 208.0f) * t) * k, sg = (218.0f + (251.0f - 218.0f) * t) * k, sb = (236.0f + (255.0f - 236.0f) * t) * k;
    if (sr > 255) sr = 255;
    if (sg > 255) sg = 255;
    if (sb > 255) sb = 255;
    r = r + (sr - r) * w; g = g + (sg - g) * w; b = b + (sb - b) * w;
}
static inline void Unpack565(unsigned short c, float& r, float& g, float& b)
{
    r = ((c >> 11) & 31) * 255.0f / 31.0f; g = ((c >> 5) & 63) * 255.0f / 63.0f; b = (c & 31) * 255.0f / 31.0f;
}
static inline unsigned short Pack565(float r, float g, float b)
{
    int R = (int)(r * 31.0f / 255.0f + 0.5f), G = (int)(g * 63.0f / 255.0f + 0.5f), B = (int)(b * 31.0f / 255.0f + 0.5f);
    if (R > 31) R = 31; if (G > 63) G = 63; if (B > 31) B = 31; if (R < 0) R = 0; if (G < 0) G = 0; if (B < 0) B = 0;
    return (unsigned short)((R << 11) | (G << 5) | B);
}
#define FOURCC_DXT1 0x31545844u
#define FOURCC_DXT3 0x33545844u
#define FOURCC_DXT5 0x35545844u
static int BlockSize(D3DFORMAT f)
{
    if ((DWORD)f == FOURCC_DXT1) return 8;
    if ((DWORD)f == FOURCC_DXT3 || (DWORD)f == FOURCC_DXT5) return 16;
    return 0;
}
static bool SupportedFmt(D3DFORMAT f) { return BlockSize(f) != 0 || f == D3DFMT_A8R8G8B8 || f == D3DFMT_X8R8G8B8; }

// Samples 64 points of a mid-size mip. A texture is snowable when enough of its colored samples are green
// (or yellow/orange when it has alpha = foliage). Mixed textures (grass + soil edge) pass too: only their green
// pixels are changed later, soil stays as it is.
static bool LooksSnowable(IDirect3DTexture9* tex, const D3DSURFACE_DESC& d0, bool* foliage)
{
    *foliage = false;
    DWORD levels = tex->GetLevelCount();
    UINT lvl = 0;
    for (UINT l = 0; l < levels; ++l)
    {
        D3DSURFACE_DESC t; if (FAILED(tex->GetLevelDesc(l, &t))) break;
        if (t.Width >= 16 && t.Height >= 16) lvl = l;
    }
    D3DSURFACE_DESC dl; if (FAILED(tex->GetLevelDesc(lvl, &dl))) return false;
    D3DLOCKED_RECT lr; if (FAILED(tex->LockRect(lvl, &lr, NULL, D3DLOCK_READONLY)) || !lr.pBits) return false;
    int bs = BlockSize(d0.Format);
    float cr[64], cg[64], cb[64];
    bool alpha = (DWORD)d0.Format == FOURCC_DXT3 || (DWORD)d0.Format == FOURCC_DXT5;
    for (int gy = 0; gy < 8; ++gy)
        for (int gx = 0; gx < 8; ++gx)
        {
            int i = gy * 8 + gx;
            if (bs)
            {
                UINT bw = (dl.Width + 3) / 4, bh = (dl.Height + 3) / 4;
                UINT bx = (bw * (UINT)gx) / 8, by = (bh * (UINT)gy) / 8;
                const BYTE* p = (const BYTE*)lr.pBits + (size_t)by * lr.Pitch + (size_t)bx * bs + (bs == 16 ? 8 : 0);
                unsigned short c0 = (unsigned short)(p[0] | (p[1] << 8)), c1 = (unsigned short)(p[2] | (p[3] << 8));
                if (bs == 8 && c0 <= c1) alpha = true;          // DXT1 with transparent texels
                float r0, g0, b0, r1, g1, b1; Unpack565(c0, r0, g0, b0); Unpack565(c1, r1, g1, b1);
                cr[i] = (r0 + r1) * 0.5f; cg[i] = (g0 + g1) * 0.5f; cb[i] = (b0 + b1) * 0.5f;
            }
            else
            {
                UINT x = (dl.Width * (UINT)gx) / 8, y = (dl.Height * (UINT)gy) / 8;
                const BYTE* p = (const BYTE*)lr.pBits + (size_t)y * lr.Pitch + (size_t)x * 4;
                cb[i] = p[0]; cg[i] = p[1]; cr[i] = p[2];
                if ((DWORD)d0.Format == D3DFMT_A8R8G8B8 && p[3] < 250) alpha = true;
            }
        }
    tex->UnlockRect(lvl);
    *foliage = alpha;
    int colored = 0, hit = 0;
    for (int i = 0; i < 64; ++i)
    {
        float h, s, v; RGB2HSV(cr[i], cg[i], cb[i], h, s, v);
        if (s > 0.12f && v > 0.08f) ++colored;
        if (SnowWeight(cr[i], cg[i], cb[i], alpha) > 0.5f) ++hit;
    }
    return hit >= 3 && colored >= 3 && hit * 10 >= colored * 2;
}

static IDirect3DTexture9* BuildSnow(IDirect3DDevice9* dev, IDirect3DTexture9* tex)
{
    D3DSURFACE_DESC d0; if (FAILED(tex->GetLevelDesc(0, &d0))) return NULL;
    if (d0.Pool == D3DPOOL_DEFAULT || !SupportedFmt(d0.Format) || d0.Width < 4 || d0.Height < 4) return NULL;
    DWORD levels = tex->GetLevelCount();
    bool foliage = false;
    if (!LooksSnowable(tex, d0, &foliage)) return NULL;
    IDirect3DTexture9* snow = NULL;
    if (FAILED(dev->CreateTexture(d0.Width, d0.Height, levels, 0, d0.Format, D3DPOOL_MANAGED, &snow, NULL)) || !snow) return NULL;
    int bs = BlockSize(d0.Format);
    for (UINT l = 0; l < levels; ++l)
    {
        D3DSURFACE_DESC dl; tex->GetLevelDesc(l, &dl);
        D3DLOCKED_RECT ls, ld;
        if (FAILED(tex->LockRect(l, &ls, NULL, D3DLOCK_READONLY))) { snow->Release(); return NULL; }
        if (FAILED(snow->LockRect(l, &ld, NULL, 0))) { tex->UnlockRect(l); snow->Release(); return NULL; }
        if (bs)
        {
            UINT bw = (dl.Width + 3) / 4, bh = (dl.Height + 3) / 4;
            for (UINT y = 0; y < bh; ++y)
            {
                const BYTE* sr = (const BYTE*)ls.pBits + y * ls.Pitch;
                BYTE* dr = (BYTE*)ld.pBits + y * ld.Pitch;
                memcpy(dr, sr, bw * bs);
                for (UINT x = 0; x < bw; ++x)
                {
                    BYTE* b = dr + x * bs + (bs == 16 ? 8 : 0);
                    unsigned short c0 = b[0] | (b[1] << 8), c1 = b[2] | (b[3] << 8);
                    float r0, g0, b0, r1, g1, b1; Unpack565(c0, r0, g0, b0); Unpack565(c1, r1, g1, b1);
                    SnowRGB(r0, g0, b0, foliage); SnowRGB(r1, g1, b1, foliage);
                    unsigned short n0 = Pack565(r0, g0, b0), n1 = Pack565(r1, g1, b1);
                    if ((DWORD)d0.Format == FOURCC_DXT1)   // endpoint order selects 4-colour / 3-colour(alpha) mode: keep it
                    {
                        if (c0 > c1 && n0 <= n1) { if (n1 < 65535) n0 = (unsigned short)(n1 + 1); else n1 = (unsigned short)(n0 - 1); }
                        else if (c0 <= c1 && n0 > n1) n1 = n0;
                    }
                    b[0] = (BYTE)(n0 & 255); b[1] = (BYTE)(n0 >> 8); b[2] = (BYTE)(n1 & 255); b[3] = (BYTE)(n1 >> 8);
                }
            }
        }
        else
        {
            for (UINT y = 0; y < dl.Height; ++y)
            {
                const BYTE* sr = (const BYTE*)ls.pBits + y * ls.Pitch;
                BYTE* dr = (BYTE*)ld.pBits + y * ld.Pitch;
                for (UINT x = 0; x < dl.Width; ++x)
                {
                    float b = sr[x * 4 + 0], g = sr[x * 4 + 1], r = sr[x * 4 + 2];
                    SnowRGB(r, g, b, foliage);
                    dr[x * 4 + 0] = (BYTE)(b + 0.5f); dr[x * 4 + 1] = (BYTE)(g + 0.5f); dr[x * 4 + 2] = (BYTE)(r + 0.5f); dr[x * 4 + 3] = sr[x * 4 + 3];
                }
            }
        }
        snow->UnlockRect(l);
        tex->UnlockRect(l);
    }
    return snow;
}

// returns a snow copy (with a reference the caller must Release) or NULL
static IDirect3DTexture9* GetSnowTexture(IDirect3DDevice9* dev, IDirect3DTexture9* tex)
{
    IUnknown* u = NULL; DWORD sz = sizeof(u);
    if (SUCCEEDED(tex->GetPrivateData(kGuidSnow, &u, &sz)) && u) return (IDirect3DTexture9*)u;
    DWORD tmp = 0; sz = sizeof(tmp);
    if (SUCCEEDED(tex->GetPrivateData(kGuidNo, &tmp, &sz))) return NULL;
    IDirect3DTexture9* snow = BuildSnow(dev, tex);
    if (snow)
    {
        tex->SetPrivateData(kGuidSnow, snow, sizeof(IUnknown*), D3DSPD_IUNKNOWN);
        ++g_texBuilt;
        return snow;
    }
    DWORD one = 1; tex->SetPrivateData(kGuidNo, &one, sizeof(one), 0);
    ++g_texRejected;
    return NULL;
}


// ---- geometry hook: DrawIndexedPrimitive
typedef HRESULT(WINAPI* DIP_t)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static DIP_t oDIP = NULL;

static void MulM(const float a[4][4], const float b[4][4], float o[4][4])
{
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
        { o[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j]; }
}

static bool DeclOK(IDirect3DDevice9* dev)
{
    IDirect3DVertexDeclaration9* decl = NULL;
    dev->GetVertexDeclaration(&decl);
    if (!decl)
    {
        DWORD fvf = 0;
        if (FAILED(dev->GetFVF(&fvf))) return false;
        if ((fvf & D3DFVF_POSITION_MASK) != D3DFVF_XYZ) return false;
        if (!(fvf & D3DFVF_DIFFUSE)) return false;
        if (((fvf & D3DFVF_TEXCOUNT_MASK) >> D3DFVF_TEXCOUNT_SHIFT) < 1) return false;
        return true;
    }
    std::map<void*, int>::iterator it = g_declOK.find((void*)decl);
    int ok;
    if (it != g_declOK.end()) ok = it->second;
    else
    {
        D3DVERTEXELEMENT9 el[64]; UINT n = 0;
        ok = 0;
        if (SUCCEEDED(decl->GetDeclaration(el, &n)))
        {
            bool pos = false, col = false, uv = false, bad = false;
            for (UINT i = 0; i < n && el[i].Stream != 0xFF; ++i)
            {
                if (el[i].Usage == D3DDECLUSAGE_POSITION && el[i].UsageIndex == 0 && el[i].Type == D3DDECLTYPE_FLOAT3) pos = true;
                if (el[i].Usage == D3DDECLUSAGE_COLOR && el[i].UsageIndex == 0) col = true;
                if (el[i].Usage == D3DDECLUSAGE_TEXCOORD && el[i].UsageIndex == 0 && el[i].Type == D3DDECLTYPE_FLOAT2) uv = true;
                if (el[i].Usage == D3DDECLUSAGE_POSITIONT || el[i].Usage == D3DDECLUSAGE_BLENDWEIGHT || el[i].Usage == D3DDECLUSAGE_BLENDINDICES) bad = true;
            }
            ok = (pos && col && uv && !bad) ? 1 : 0;
        }
        g_declOK[(void*)decl] = ok;
    }
    decl->Release();
    return ok == 1;
}



static inline bool GeoOn() { return g_cfg.geoMode == 1 || g_cfg.geoMode == 3; }
static inline bool TexOn() { return g_cfg.geoMode == 2 || g_cfg.geoMode == 3; }

static HRESULT WINAPI hkDIP(IDirect3DDevice9* dev, D3DPRIMITIVETYPE type, INT baseVtx, UINT minVtx, UINT numVtx, UINT startIdx, UINT primCount)
{
    static bool busy = false;
    static bool disabled = false;
    if (busy || disabled || dev != g_dev || !g_cfg.enabled || g_cfg.geoMode == 0 || g_cfg.cover <= 0.001f)
        return oDIP(dev, type, baseVtx, minVtx, numVtx, startIdx, primCount);
    bool geo = GeoOn() && g_geoOK && type == D3DPT_TRIANGLELIST;
    bool tex = TexOn() && !g_texDisabled;
    if (!geo && !tex)
        return oDIP(dev, type, baseVtx, minVtx, numVtx, startIdx, primCount);
    busy = true;
    ++g_st[0];
    IDirect3DBaseTexture9* t0 = NULL;
    IDirect3DTexture9* snow = NULL;
    bool texSwapped = false, geoSwapped = false;
    do
    {
        IDirect3DVertexShader9* vs = NULL; IDirect3DPixelShader9* ps = NULL;
        if (FAILED(dev->GetVertexShader(&vs))) { disabled = true; Log("GetVertexShader failed (pure device?) - world snow off"); break; }
        if (vs) { vs->Release(); ++g_st[2]; break; }
        dev->GetPixelShader(&ps);
        if (ps) { ps->Release(); ++g_st[3]; break; }
        dev->GetTexture(0, &t0);
        if (!t0) { ++g_st[5]; break; }
        if (t0->GetType() != D3DRTYPE_TEXTURE) { ++g_st[6]; break; }
        if (tex)
        {
            snow = GetSnowTexture(dev, (IDirect3DTexture9*)t0);
            if (snow) { dev->SetTexture(0, snow); texSwapped = true; ++g_st[10]; }
        }
        if (!geo) break;
        do
        {
            DWORD lighting = 1, ablend = 0;
            if (FAILED(dev->GetRenderState(D3DRS_LIGHTING, &lighting))) { disabled = true; break; }
            if (lighting) { ++g_st[4]; break; }
            dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &ablend);
            if (ablend) { ++g_st[11]; break; }
            DWORD op1 = D3DTOP_DISABLE;
            dev->GetTextureStageState(1, D3DTSS_COLOROP, &op1);
            if (op1 != D3DTOP_DISABLE) { ++g_st[7]; break; }
            if (!DeclOK(dev)) { ++g_st[8]; break; }
            D3DMATRIX W, V, P;
            if (FAILED(dev->GetTransform(D3DTS_WORLD, &W)) || FAILED(dev->GetTransform(D3DTS_VIEW, &V)) || FAILED(dev->GetTransform(D3DTS_PROJECTION, &P))) { ++g_st[9]; break; }
            float wv[4][4], wvp[4][4];
            MulM((const float(*)[4])&W.m[0][0], (const float(*)[4])&V.m[0][0], wv);
            MulM(wv, (const float(*)[4])&P.m[0][0], wvp);
            float vc[8][4];
            memcpy(vc[0], wvp, sizeof(wvp));
            memcpy(vc[4], &W.m[0][0], sizeof(float) * 16);
            DWORD fogOn = 0, fogCol = 0, fs = 0, fe = 0;
            dev->GetRenderState(D3DRS_FOGENABLE, &fogOn);
            dev->GetRenderState(D3DRS_FOGCOLOR, &fogCol);
            dev->GetRenderState(D3DRS_FOGSTART, &fs);
            dev->GetRenderState(D3DRS_FOGEND, &fe);
            float fstart = *(float*)&fs, fend = *(float*)&fe;
            float pc[5][4] = {
                { g_cfg.cover, g_cfg.nzMin, g_cfg.nzMax, g_cfg.soft },
                { ((fogCol >> 16) & 255) / 255.0f, ((fogCol >> 8) & 255) / 255.0f, (fogCol & 255) / 255.0f, fogOn ? 1.0f : 0.0f },
                { fstart, fend, 0, 0 },
                { g_cfg.desat, g_cfg.keepMark ? 1.0f : 0.0f, 0, 0 },
                { g_cfg.tint[0], g_cfg.tint[1], g_cfg.tint[2], 0 } };
            dev->SetVertexShaderConstantF(0, &vc[0][0], 8);
            dev->SetPixelShaderConstantF(0, &pc[0][0], 5);
            dev->SetVertexShader(g_vsGeo);
            dev->SetPixelShader(g_psGeo);
            geoSwapped = true; ++g_st[1];
        } while (0);
    } while (0);
    HRESULT r = oDIP(dev, type, baseVtx, minVtx, numVtx, startIdx, primCount);
    if (geoSwapped) { dev->SetVertexShader(NULL); dev->SetPixelShader(NULL); }
    if (texSwapped) dev->SetTexture(0, t0);
    if (snow) snow->Release();
    if (t0) t0->Release();
    busy = false;
    return r;
}

static LRESULT CALLBACK DummyProc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }

static void** DummyVtable()
{
    WNDCLASSA wc = {}; wc.lpfnWndProc = DummyProc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "SnowFXDummy";
    RegisterClassA(&wc);
    HWND wnd = CreateWindowA("SnowFXDummy", "x", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, NULL, NULL, wc.hInstance, NULL);
    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d || !wnd) { Log("Direct3DCreate9/window failed"); return NULL; }
    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.BackBufferFormat = D3DFMT_UNKNOWN; pp.hDeviceWindow = wnd;
    IDirect3DDevice9* dev = NULL;
    HRESULT hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, wnd, D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_DISABLE_DRIVER_MANAGEMENT, &pp, &dev);
    if (FAILED(hr) || !dev) { Log("dummy CreateDevice failed 0x%08lX", (unsigned long)hr); d3d->Release(); DestroyWindow(wnd); return NULL; }
    void** vt = *(void***)dev;
    dev->Release(); d3d->Release(); DestroyWindow(wnd); UnregisterClassA("SnowFXDummy", wc.hInstance);
    return vt;
}

// GTA SA 1.0 US keeps the live device pointer at this address (SAMP/CRMP clients use that exe)
static bool Readable(const void* p, size_t n)
{
    MEMORY_BASIC_INFORMATION mbi;
    if (!p || !VirtualQuery(p, &mbi, sizeof(mbi))) return false;
    if (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    const char* end = (const char*)mbi.BaseAddress + mbi.RegionSize;
    return (const char*)p + n <= end;
}
static void** GameDeviceVtable()
{
    void** slot = (void**)0xC97C28;
    if (!Readable(slot, sizeof(void*))) return NULL;
    void* dev = *slot;
    if (!Readable(dev, sizeof(void*))) return NULL;
    void** vt = *(void***)dev;
    if (!Readable(vt, sizeof(void*) * 100)) return NULL;
    if (!Readable(vt[42], 4) || !Readable(vt[16], 4) || !Readable(vt[82], 4)) return NULL;
    Log("game device %p vtable %p", dev, (void*)vt);
    return vt;
}

static void PatchVtable(void** vt)
{
    DWORD old;
    VirtualProtect(&vt[16], sizeof(void*), PAGE_READWRITE, &old);
    oReset = (Reset_t)vt[16]; vt[16] = (void*)hkReset;
    VirtualProtect(&vt[16], sizeof(void*), old, &old);
    VirtualProtect(&vt[42], sizeof(void*), PAGE_READWRITE, &old);
    oEndScene = (EndScene_t)vt[42]; vt[42] = (void*)hkEndScene;
    VirtualProtect(&vt[42], sizeof(void*), old, &old);
    VirtualProtect(&vt[82], sizeof(void*), PAGE_READWRITE, &old);
    oDIP = (DIP_t)vt[82]; vt[82] = (void*)hkDIP;
    VirtualProtect(&vt[82], sizeof(void*), old, &old);
    Log("hooks installed: EndScene=%p Reset=%p DIP=%p", (void*)oEndScene, (void*)oReset, (void*)oDIP);
}

static DWORD WINAPI Worker(LPVOID)
{
    for (int i = 0; i < 600 && !GetModuleHandleA("d3d9.dll"); ++i) Sleep(100);
    LoadCfg();
    Log("SnowFX started");
    void** vt = NULL;
    for (int i = 0; i < 900 && !vt; ++i) { vt = GameDeviceVtable(); if (!vt) Sleep(100); }
    if (!vt) { Log("game device not found at 0xC97C28, trying dummy device"); vt = DummyVtable(); }
    if (!vt) { Log("install failed"); return 0; }
    Sleep(500);
    PatchVtable(vt);
    for (int i = 0; i < 40; ++i) { Sleep(500); if (g_dev) break; }
    if (!g_dev) Log("WARNING: EndScene never called after 20 s - hook did not catch the game's device");
    return 0;
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        g_mod = h;
        DisableThreadLibraryCalls(h);
        GetModuleFileNameA(h, g_iniPath, MAX_PATH);
        char* dot = strrchr(g_iniPath, '.');
        if (dot) *dot = 0;
        strcpy(g_logPath, g_iniPath);
        strcat(g_iniPath, ".ini");
        strcat(g_logPath, ".log");
        FILE* f = fopen(g_logPath, "w"); if (f) fclose(f);
        CreateThread(NULL, 0, Worker, NULL, 0, NULL);
    }
    return TRUE;
}
