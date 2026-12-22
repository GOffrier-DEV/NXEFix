// Voicemail.xex 9199 on xam 17559: what it needs beyond guide.cpp's table.
// 2110 kept its number but became another function; 2113-2115 (the camera picture: YUV texture to RGB) are gone, the D3D
// calls they were made of are exported by xam 17559 now. Bodies follow xam 9199: 8191A840, 8191A8C0, 8191D660, 8191D6D8.

// ---- 2110: a texture header, 9199's arguments (17559's asks for the size of a brush's texture) ----
static int SetupTexture(DWORD width, DWORD height, DWORD format, void* bits, void* texture, DWORD* pitch)
{
    ((DWORD (*)(DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, DWORD, void*, DWORD*, DWORD*))0x817F7BC8)      // 2255 XGSetTextureHeader
        (width, height, 1, 0, format, 0, 0, 0, 0, texture, NULL, NULL);
    ((void (*)(void*, void*))0x817F7D18)(texture, bits);                // 2257 XGOffsetResourceAddress
    if (pitch) {
        DWORD description[15];                                          // XGTEXTURE_DESC
        ((void (*)(void*, DWORD, DWORD*))0x817F7718)(texture, 0, description);  // 2256 XGGetTextureDesc
        *pitch = description[5];                                        // RowPitch
    }
    return 0;
}

// ---- 2113: the shaders ----
// The page carries them in the container of 9199's D3D (102A0E0x), 17559's reads 102A110x. The microcode is taken over as it
// is; the headers around it are written as 17559's own compiler (XDK 21256) writes them:
//   old: magic, size of headers, size of microcode, constants written by the shader, names, info, 0
//   new: magic, size of headers, size of literals + microcode, 0, names, literals, info, 0, 0
#define SHADER_WORDS 256
static bool Convert(const DWORD* from, DWORD* to)
{
    DWORD vertex = from[0] & 1;
    if ((from[0] & 0xFFFFFF00) != 0x102A0E00 || from[1] + from[2] + 160 > SHADER_WORDS * 4) return false;
    const BYTE* old = (const BYTE*)from;
    memset(to, 0, SHADER_WORDS * 4);
    DWORD names = from[5] - from[4], info = from[1] - from[5];
    DWORD literals = 0x24 + names, newInfo = literals + 0x28;
    const DWORD* a = (const DWORD*)(old + from[5]);
    DWORD* b = (DWORD*)((BYTE*)to + newInfo);
    b[0] = 0x40;                            // microcode behind the literals
    b[1] = from[2] + 12;                    // and an empty instruction, as the compiler adds
    b[2] = a[0]; b[3] = a[1]; b[4] = a[2]; b[5] = a[4];
    b[6] = a[6]; b[7] = a[7]; b[8] = a[8];
    DWORD k = 9, n = 9;
    if (vertex) n = 10;                     // the old one has another 0 here
    while (n * 4 < info) b[k++] = a[n++];
    to[0] = 0x102A1100 | vertex;
    to[1] = newInfo + k * 4;
    to[2] = 0x40 + b[1];
    to[4] = 0x24;
    to[5] = literals;
    to[6] = newInfo;
    memcpy((BYTE*)to + 0x24, old + from[4], names);
    DWORD* c = (DWORD*)((BYTE*)to + literals);
    c[1] = 1;                               // the group c252-c255
    c[4] = 0x14;
    c[5] = vertex ? 0x00FC0010 : 0x01FC0010;
    float* values = (float*)((BYTE*)to + to[1]);
    DWORD first = (vertex ? 0x300 : 0x1300) + 252 * 16;     // where the old list counts from: the device's fetch constants
    for (const DWORD* e = (const DWORD*)(old + from[3] + 0x18); *e & 0xFFFF; e += 1 + (*e & 0xFFFF)) {
        DWORD at = *e >> 16, count = *e & 0xFFFF;
        if (at < first || at + count * 4 > first + 64) return false;
        memcpy((BYTE*)values + at - first, e + 1, count * 4);
    }
    memcpy((BYTE*)values + 0x40, old + from[1], from[2]);
    return true;
}
static int VideoCreate(const void* layout, const DWORD* vertex, const DWORD* plain, const DWORD* converting,
    void** layoutOut, void** vertexOut, void** plainOut, void** convertingOut)
{
    __declspec(align(16)) DWORD shader[SHADER_WORDS];
    *layoutOut = ((void* (*)(const void*))0x81837340)(layout);          // 2205 D3DDevice_CreateVertexDeclaration
    *vertexOut = Convert(vertex, shader) ? ((void* (*)(const DWORD*))0x81837808)(shader) : NULL;    // 2200
    *plainOut = Convert(plain, shader) ? ((void* (*)(const DWORD*))0x81837620)(shader) : NULL;      // 2201
    *convertingOut = Convert(converting, shader) ? ((void* (*)(const DWORD*))0x81837620)(shader) : NULL;
    return 0;                               // the page looks at the four pointers
}
static int VideoRelease(void** layout, void** vertex, void** plain, void** converting)
{
    void** all[4] = { layout, vertex, plain, converting };
    for (int i = 0; i < 4; i++) if (*all[i]) {
        ((DWORD (*)(void*))0x81835D40)(*all[i]);                        // 2218 D3DResource_Release
        *all[i] = NULL;
    }
    return 0;
}

// ---- 2115: one picture ----
typedef void (*Set)(void* device, DWORD value);
typedef void (*SetSampler)(void* device, DWORD sampler, DWORD value);
typedef void (*SetObject)(void* device, void* object);
typedef void (*SetConstants)(void* device, DWORD first, const float* data, DWORD count, ULONGLONG mask);
#define SET_LAYOUT   ((SetObject)0x81837238)
#define SET_VERTEX   ((SetObject)0x81837020)
#define SET_PIXEL    ((SetObject)0x81836E18)
#define SET_VERTEX_C ((SetConstants)0x81836BD0)
#define SET_PIXEL_C  ((SetConstants)0x81836CA8)
#define SET_TEXTURE  ((void (*)(void*, DWORD, void*, ULONGLONG))0x81839590)
static int VideoDraw(void* layout, void* vertex, void* plain, void* converting, void* texture, void** render, HANDLE object)
{
    void* dc = render[0];
    int space = ((int (*)(void*))0x8177E3C8)(dc);                       // 2099 XuiRenderGetColorSpace: 0 RGB, 1 and 2 video
    void* device = NULL;
    if (((int (*)(void*, void**))0x8177DC50)(dc, &device) < 0 || !device) return 0;    // 2095, adds a reference
    if (texture) {
        __declspec(align(16)) float world[4][4], view[4][4], matrix[4][4], color[4];
        __declspec(align(16)) DWORD saved[32];
        float width = 0, height = 0, opacity = 1;
        ((int (*)(HANDLE, void*))0x817BCFF8)(object, world);            // 2097 XuiElementGetFullXForm
        ((int (*)(void*, void*))0x8177DDD8)(dc, view);                  // 2098 XuiRenderGetViewTransform
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++)         // world * view, as columns
            matrix[j][i] = world[i][0] * view[0][j] + world[i][1] * view[1][j] + world[i][2] * view[2][j] + world[i][3] * view[3][j];
        ((int (*)(HANDLE, float*, float*))0x816A9E68)(object, &width, &height);     // XM_GET_BOUNDS
        ((int (*)(HANDLE, void*, void*))0x817BE1C8)(object, render, saved);         // 936 XuiElementBeginRender
        SET_LAYOUT(device, layout);
        SET_VERTEX(device, vertex);
        SET_VERTEX_C(device, 0, matrix[0], 4, 0x8000000000000000ull);
        if (space == 1 || space == 2) {
            SET_PIXEL(device, converting);
            SET_PIXEL_C(device, 4, (const float*)(0x816049A0 + (space - 1) * 64), 4, 0x4000000000000000ull);  // xam's own two, same as 9199's
        } else SET_PIXEL(device, plain);
        ((int (*)(HANDLE, float*))0x817BD3E0)(object, &opacity);        // 893 XuiElementGetOpacity
        color[0] = color[1] = color[2] = 1; color[3] = opacity;
        SET_PIXEL_C(device, 0, color, 1, 0x8000000000000000ull);
        ((SetSampler)0x8183C638)(device, 0, 1);     // 2252 MINFILTER linear
        ((SetSampler)0x8183C7E0)(device, 0, 1);     // 2251 MAGFILTER linear
        ((SetSampler)0x8183CDB0)(device, 0, 2);     // 2253 ADDRESSU clamp
        ((SetSampler)0x8183CE00)(device, 0, 2);     // 2254 ADDRESSV clamp
        ((Set)0x8183B4C0)(device, 0);               // 2244 ZENABLE
        ((Set)0x8183AD98)(device, 0);               // 2245 CULLMODE none. HIGHPRECISIONBLENDENABLE = 0 isn't exported; it is off
        ((Set)0x8183AE30)(device, 1);               // 2246 ALPHABLENDENABLE
        ((Set)0x8183AF50)(device, 6);               // 2215 SRCBLEND source alpha (as xam does it at 816CA648)
        ((Set)0x8183AFE0)(device, 7);               // 2216 DESTBLEND 1 - source alpha
        SET_TEXTURE(device, 0, texture, 0x80000000ull);
        const float corners[4][5] = {               // mirrored, as in 9199
            { width, 0, 0, 0, 0 }, { 0, 0, 0, 1, 0 }, { 0, height, 0, 1, 1 }, { width, height, 0, 0, 1 } };
        ((void (*)(void*, DWORD, DWORD, const void*, DWORD))0x81839C18)(device, 5, 4, corners, 20);     // 2227 DrawVerticesUP, a fan
        SET_LAYOUT(device, NULL);
        SET_VERTEX(device, NULL);
        SET_PIXEL(device, NULL);
        SET_TEXTURE(device, 0, NULL, 0x80000000ull);
        ((int (*)(HANDLE, void*, void*))0x817BE238)(object, render, saved);         // 937 XuiElementEndRender
        ((int (*)(void*))0x8177DC08)(dc);           // 2096 XuiRenderRestoreState
    }
    ((DWORD (*)(void*))0x8183E638)(device);         // 2219
    return 0;
}

static const Shim kVoicemail[] = {
    { 2110, (void*)SetupTexture }, { 2113, (void*)VideoCreate }, { 2114, (void*)VideoRelease }, { 2115, (void*)VideoDraw },
};
