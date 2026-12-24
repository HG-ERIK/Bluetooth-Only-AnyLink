// AnyLink 360 Manager: one screen that lists the Bluetooth devices and three settings.
#include <xtl.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/anylink_ipc.h"
#include "../build/vs.h" // made from shader.hlsl by build.bat
#include "../build/ps.h"
#include "qr.h"

extern "C" {
    LONG __stdcall XexGetModuleHandle(LPCSTR name, PHANDLE module);
    LONG __stdcall XexGetProcedureAddress(HANDLE module, DWORD ordinal, PVOID address);
}

namespace {

// ---- plugin -------------------------------------------------------------

unsigned long Call(AnyLinkOrdinal ordinal, const void* argument = NULL) {
    typedef unsigned long (__stdcall *Fn)(const void*);
    HANDLE module = NULL;
    Fn fn = NULL;
    if ((XexGetModuleHandle("plugin.xex", &module) != 0 &&
         XexGetModuleHandle("AnyLink360.xex", &module) != 0) ||
        XexGetProcedureAddress(module, ordinal, &fn) != 0 || !fn) return 0;
    return fn(argument);
}

unsigned long Call(AnyLinkOrdinal ordinal, int value) {
    return Call(ordinal, reinterpret_cast<const void*>(value));
}

// ---- drawing ------------------------------------------------------------

enum Font { TITLE, TEXT, SMALL };
enum Icon { PAD, PHONES, KEYBOARD, MOUSE, SEARCH, SPEAKER, DOT };

const int   kFirst = 0x20, kLast = 0x17F, kGlyphs = kLast - kFirst + 1;
const int   kIcons = kGlyphs * 3;
const DWORD WHITE = 0xFFFFFFFF, GREEN = 0xFF6BA81E, GREY = 0xFF5B6062, DARK = 0xFF34393B, FAINT = 0xFFD0D3D4;

struct Glyph  { short x, y, w, h, ox, oy, advance; };
struct Vertex { float x, y, u, v; DWORD color; };

D3DDevice*  g_dev;
Glyph       g_glyphs[kIcons + 7];
Vertex      g_quads[4 * 2000];
int         g_vertices;
float       g_atlasW, g_atlasH;

void Quad(float x, float y, float w, float h, float u, float v, float uw, float vh, DWORD top, DWORD bottom) {
    if (g_vertices + 4 > ARRAYSIZE(g_quads)) return;
    const Vertex q[4] = {
        { x,     y,     u / g_atlasW,        v / g_atlasH,        top },
        { x + w, y,     (u + uw) / g_atlasW, v / g_atlasH,        top },
        { x + w, y + h, (u + uw) / g_atlasW, (v + vh) / g_atlasH, bottom },
        { x,     y + h, u / g_atlasW,        (v + vh) / g_atlasH, bottom } };
    memcpy(g_quads + g_vertices, q, sizeof(q));
    g_vertices += 4;
}

void Rect(float x, float y, float w, float h, DWORD color) { Quad(x, y, w, h, 1, 1, 0, 0, color, color); }

void DrawIcon(Icon icon, float x, float y, float size, DWORD color) {
    const Glyph& g = g_glyphs[kIcons + icon];
    Quad(x, y, size, size, g.x, g.y, g.w, g.h, color, color);
}

const Glyph& NextGlyph(const char*& s, Font font) {
    unsigned c = static_cast<unsigned char>(*s++);
    if (c >= 0xC0) { // UTF-8
        c &= c >= 0xE0 ? 0x0F : 0x1F;
        while ((*s & 0xC0) == 0x80) c = (c << 6) | (*s++ & 0x3F);
    }
    if (c < kFirst || c > kLast) c = '?';
    return g_glyphs[font * kGlyphs + c - kFirst];
}

float Width(const char* s, Font font) {
    float w = 0;
    while (*s) w += NextGlyph(s, font).advance;
    return w;
}

// Text that does not fit into maxWidth is cut.
void Text(const char* s, float x, float y, Font font, DWORD color, float maxWidth = 1280) {
    const float end = x + maxWidth;
    while (*s) {
        const Glyph& g = NextGlyph(s, font);
        if (x + g.advance > end) break;
        Quad(floorf(x + g.ox), floorf(y + g.oy), g.w, g.h, g.x, g.y, g.w, g.h, color, color);
        x += g.advance;
    }
}

void TextRight(const char* s, float right, float y, Font font, DWORD color) {
    Text(s, right - Width(s, font), y, font, color);
}

bool LoadAtlas() {
    FILE* f = fopen("game:\\atlas.bin", "rb");
    if (!f) return false;
    unsigned short head[4];
    bool ok = fread(head, sizeof(head), 1, f) == 1 && memcmp(head, "ATL1", 4) == 0 &&
              fread(g_glyphs, sizeof(g_glyphs), 1, f) == 1;
    D3DTexture* texture = NULL;
    D3DLOCKED_RECT lock;
    ok = ok && SUCCEEDED(g_dev->CreateTexture(head[2], head[3], 1, 0, D3DFMT_LIN_L8, 0, &texture, NULL)) &&
         SUCCEEDED(texture->LockRect(0, &lock, NULL, 0));
    for (int y = 0; ok && y < head[3]; ++y)
        ok = fread(static_cast<char*>(lock.pBits) + y * lock.Pitch, head[2], 1, f) == 1;
    fclose(f);
    if (!ok) return false;
    texture->UnlockRect(0);
    g_dev->SetTexture(0, texture);
    g_atlasW = head[2];
    g_atlasH = head[3];
    return true;
}

bool InitDrawing() {
    D3DPRESENT_PARAMETERS pp;
    memset(&pp, 0, sizeof(pp));
    pp.BackBufferWidth = 1280;
    pp.BackBufferHeight = 720;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    Direct3D* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d || FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &g_dev)))
        return false;

    D3DVertexShader* vertexShader = NULL;
    D3DPixelShader* pixelShader = NULL;
    D3DVertexDeclaration* layout = NULL;
    const D3DVERTEXELEMENT9 elements[] = {
        { 0, 0,  D3DDECLTYPE_FLOAT2,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
        { 0, 8,  D3DDECLTYPE_FLOAT2,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        { 0, 16, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0 },
        D3DDECL_END() };
    if (FAILED(g_dev->CreateVertexShader(reinterpret_cast<const DWORD*>(g_xvs_vs), &vertexShader)) ||
        FAILED(g_dev->CreatePixelShader(reinterpret_cast<const DWORD*>(g_xps_ps), &pixelShader)) ||
        FAILED(g_dev->CreateVertexDeclaration(elements, &layout)) || !LoadAtlas()) return false;
    g_dev->SetVertexShader(vertexShader);
    g_dev->SetPixelShader(pixelShader);
    g_dev->SetVertexDeclaration(layout);
    g_dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    g_dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    g_dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    g_dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    g_dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    g_dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    g_dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    g_dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    g_dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    return true;
}

void Present() {
    g_dev->DrawPrimitiveUP(D3DPT_QUADLIST, g_vertices / 4, g_quads, sizeof(Vertex));
    g_dev->Present(NULL, NULL, NULL, NULL);
    g_vertices = 0;
}

// ---- input --------------------------------------------------------------

// Buttons pressed since the last call on any controller; held directions repeat.
WORD Pressed() {
    static WORD  s_old = 0;
    static DWORD s_repeatAt = 0;
    WORD now = 0;
    for (DWORD i = 0; i < XUSER_MAX_COUNT; ++i) {
        XINPUT_STATE st;
        if (XInputGetState(i, &st) != ERROR_SUCCESS) continue;
        now |= st.Gamepad.wButtons;
        if (st.Gamepad.sThumbLX < -20000) now |= XINPUT_GAMEPAD_DPAD_LEFT;
        if (st.Gamepad.sThumbLX >  20000) now |= XINPUT_GAMEPAD_DPAD_RIGHT;
        if (st.Gamepad.sThumbLY >  20000) now |= XINPUT_GAMEPAD_DPAD_UP;
        if (st.Gamepad.sThumbLY < -20000) now |= XINPUT_GAMEPAD_DPAD_DOWN;
    }
    WORD pressed = now & ~s_old;
    const DWORD t = GetTickCount();
    if (now != s_old) s_repeatAt = t + 400;
    else if (now && static_cast<LONG>(t - s_repeatAt) >= 0) {
        s_repeatAt = t + 120;
        pressed = now & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y);
    }
    s_old = now;
    return pressed;
}

// ---- screen -------------------------------------------------------------

const float LEFT = 92, RIGHT = 1184, TILE_W = 260, TILE_H = 196, GAP = 14;
enum Setting { SEARCH_TILE, SOUND_TILE, VIBRATION_TILE, REPORT_TILE, SETTINGS };

AnyLinkStatus g_status;
bool  g_online;            // the plugin answers
int   g_row, g_device, g_setting;
float g_scroll;
char  g_connectingMac[18]; // the tile that shows "Connecting..."
bool  g_showReport;
QrCode g_qr;

void ReadStatus() {
    char selected[18] = "";
    if (g_device < g_status.deviceCount) strcpy(selected, g_status.devices[g_device].mac);
    AnyLinkStatus fresh;
    memset(&fresh, 0, sizeof(fresh));
    g_online = Call(ANYLINK_ORD_GET_VERSION) == ANYLINK_IPC_VERSION && Call(ANYLINK_ORD_GET_STATUS, &fresh);
    g_status = fresh;
    for (int i = 0; i < g_status.deviceCount; ++i) // the list may have moved under the selection
        if (strcmp(g_status.devices[i].mac, selected) == 0) g_device = i;
    if (g_device >= g_status.deviceCount) g_device = g_status.deviceCount ? g_status.deviceCount - 1 : 0;
    if (!g_status.deviceCount) g_row = 1;
    if (!g_online) g_setting = REPORT_TILE;
    if (!g_status.connecting) g_connectingMac[0] = '\0';
}

int Clamp(int v, int low, int high) { return v < low ? low : v > high ? high : v; }

void HandleDevice(WORD keys) {
    const AnyLinkDevice& d = g_status.devices[g_device];
    if (keys & XINPUT_GAMEPAD_A) {
        if (d.connected) Call(ANYLINK_ORD_DISCONNECT, d.mac);
        else if (Call(ANYLINK_ORD_CONNECT, d.mac)) strcpy(g_connectingMac, d.mac);
    }
    if ((keys & XINPUT_GAMEPAD_X) && d.saved) Call(ANYLINK_ORD_FORGET, d.mac);
}

// The QR code opens a new GitHub issue with the report filled in. The user reads and sends it.
void ShowReport() {
    char body[400], url[QR_MAX_TEXT + 1] =
        "https://github.com/HG-ERIK/Bluetooth-Only-AnyLink/issues/new?title=Problem+report&body=";
    _snprintf(body, sizeof(body), "What happened?\n\n\n%s", g_online ? g_status.report : "The plugin is not running");
    body[sizeof(body) - 1] = '\0';
    char* out = url + strlen(url);
    for (const char* in = body; *in && out + 3 <= url + QR_MAX_TEXT; ++in) {
        if (*in == ' ') *out++ = '+';
        else if (isalnum(static_cast<unsigned char>(*in))) *out++ = *in;
        else out += sprintf(out, "%%%02X", static_cast<unsigned char>(*in));
    }
    *out = '\0';
    g_showReport = QrEncode(url, g_qr);
}

void HandleSetting(WORD keys) {
    const int step = (keys & XINPUT_GAMEPAD_Y) ? 10 : (keys & XINPUT_GAMEPAD_X) ? -10 : 0;
    const bool a = (keys & XINPUT_GAMEPAD_A) != 0;
    if (g_setting == SEARCH_TILE && a) Call(g_status.scanning ? ANYLINK_ORD_STOP_SCAN : ANYLINK_ORD_START_SCAN);
    if (g_setting == SOUND_TILE) {
        if (a) Call(ANYLINK_ORD_SET_MUTE, !g_status.muted);
        if (step) Call(ANYLINK_ORD_SET_VOLUME, Clamp(g_status.volume + step, 0, 100));
    }
    if (g_setting == VIBRATION_TILE) {
        if (a) Call(ANYLINK_ORD_SET_VIBRATION, g_status.vibration ? 0 : 100);
        if (step) Call(ANYLINK_ORD_SET_VIBRATION, Clamp(g_status.vibration + step, 0, 100));
    }
    if (g_setting == REPORT_TILE && a) ShowReport();
}

void Handle(WORD keys) {
    if (g_showReport || !keys) return;
    const int move = ((keys & XINPUT_GAMEPAD_DPAD_RIGHT) != 0) - ((keys & XINPUT_GAMEPAD_DPAD_LEFT) != 0);
    if ((keys & XINPUT_GAMEPAD_DPAD_UP) && g_status.deviceCount) g_row = 0;
    if (keys & XINPUT_GAMEPAD_DPAD_DOWN) g_row = 1;
    if (g_row == 0) {
        g_device = Clamp(g_device + move, 0, g_status.deviceCount - 1);
        HandleDevice(keys);
    } else {
        g_setting = Clamp(g_setting + move, g_online ? 0 : REPORT_TILE, SETTINGS - 1);
        HandleSetting(keys);
    }
    ReadStatus();
}

void Tile(float x, float y, float w, float h, DWORD color, Icon icon, const char* name, const char* state, bool selected) {
    if (selected) Rect(x - 5, y - 5, w + 10, h + 10, WHITE);
    Rect(x, y, w, h, color);
    const bool wide = h < 120;
    DrawIcon(icon, wide ? x + 12 : x + (w - 96) / 2, wide ? y + (h - 60) / 2 : y + 22, wide ? 60.f : 96.f, WHITE);
    const float textX = wide ? x + 88 : x + 14, textY = wide ? y + 16 : y + h - 66;
    const float room = x + w - 10 - textX;
    const bool fits = Width(name, TEXT) <= room;
    Text(name, textX, fits ? textY : textY + 6, fits ? TEXT : SMALL, WHITE, room);
    Text(state, textX, textY + 34, SMALL, FAINT, room);
}

void DrawDevices() {
    if (!g_status.deviceCount) {
        Text(g_status.scanning ? "Searching..." : "No devices yet", LEFT, 256, TITLE, WHITE);
        Text("Hold the pairing button on the controller or headset until its light flashes, then choose Search.",
             LEFT, 326, SMALL, WHITE);
        return;
    }
    const float x = g_device * (TILE_W + GAP), room = RIGHT - LEFT - TILE_W;
    float target = g_scroll;
    if (x < target) target = x;
    if (x > target + room) target = x - room;
    g_scroll += (target - g_scroll) * 0.25f;
    for (int i = 0; i < g_status.deviceCount; ++i) {
        const AnyLinkDevice& d = g_status.devices[i];
        const Icon icon = d.kind == 1 ? PHONES : d.kind == 3 ? KEYBOARD : d.kind == 4 ? MOUSE : PAD;
        char state[32];
        strcpy(state, d.saved ? "Not connected" : "New");
        if (d.connected) strcpy(state, "Connected");
        if (d.connected && d.player) _snprintf(state, sizeof(state), "Player %d", d.player);
        if (!d.connected && strcmp(d.mac, g_connectingMac) == 0) strcpy(state, "Connecting...");
        Tile(LEFT + i * (TILE_W + GAP) - g_scroll, 200, TILE_W, TILE_H, d.connected ? GREEN : GREY, icon,
             d.name[0] ? d.name : d.mac, state, g_row == 0 && i == g_device);
    }
}

void DrawSettings() {
    char sound[24], vibration[24];
    _snprintf(sound, sizeof(sound), g_status.muted ? "Muted" : "%d %%", g_status.volume);
    _snprintf(vibration, sizeof(vibration), g_status.vibration ? "%d %%" : "Off", g_status.vibration);
    const struct { Icon icon; const char* name; const char* state; } tiles[SETTINGS] = {
        { SEARCH,  "Search",    g_status.scanning ? "Searching..." : "Find new devices" },
        { SPEAKER, "Sound",     sound },
        { PAD,     "Vibration", vibration },
        { PHONES,  "Problem?",  "Report it" } };
    for (int i = g_online ? 0 : REPORT_TILE; i < SETTINGS; ++i)
        Tile(LEFT + i * (TILE_W + GAP), 432, TILE_W, 92, DARK, tiles[i].icon, tiles[i].name, tiles[i].state,
             g_row == 1 && i == g_setting);
}

void Button(float& x, char letter, DWORD color, const char* text) {
    if (!text) return;
    const char label[2] = { letter, '\0' };
    DrawIcon(DOT, x, 646, 28, color);
    Text(label, x + 14 - Width(label, SMALL) / 2, 646, SMALL, WHITE);
    Text(text, x + 36, 646, SMALL, DARK);
    x += 36 + Width(text, SMALL) + 28;
}

void DrawButtons() {
    const char *a = NULL, *x = NULL, *y = NULL;
    if (g_showReport) {
    } else if (g_row == 0) {
        a = g_status.devices[g_device].connected ? "Disconnect" : "Connect";
        if (g_status.devices[g_device].saved) x = "Forget";
    } else {
        a = g_setting == SEARCH_TILE ? (g_status.scanning ? "Stop" : "Search")
          : g_setting == SOUND_TILE ? (g_status.muted ? "Unmute" : "Mute")
          : g_setting == VIBRATION_TILE ? (g_status.vibration ? "Turn off" : "Turn on") : "Show QR code";
        if (g_setting == SOUND_TILE) { x = "Quieter"; y = "Louder"; }
        if (g_setting == VIBRATION_TILE) { x = "Weaker"; y = "Stronger"; }
    }
    float pos = LEFT;
    Button(pos, 'A', 0xFF5CB615, a);
    Button(pos, 'B', 0xFFD02020, g_showReport ? "Back" : "Exit");
    Button(pos, 'X', 0xFF2461C4, x);
    Button(pos, 'Y', 0xFFE8A512, y);
}

void DrawReport() {
    const float dot = 7, x = LEFT, y = 80, quiet = 4 * dot;
    Rect(x, y, QR_SIZE * dot + 2 * quiet, QR_SIZE * dot + 2 * quiet, WHITE);
    for (int row = 0; row < QR_SIZE; ++row)
        for (int from = 0, to; from < QR_SIZE; from = to) { // one quad for each run of equal dots
            for (to = from + 1; to < QR_SIZE && g_qr.dark[row][to] == g_qr.dark[row][from];) ++to;
            if (g_qr.dark[row][from]) Rect(x + quiet + from * dot, y + quiet + row * dot, (to - from) * dot, dot, 0xFF000000);
        }
    const float text = x + QR_SIZE * dot + 2 * quiet + 40;
    Text("Report a problem", text, 80, TEXT, WHITE, RIGHT - text);
    Text("1. Scan the code with your phone.", text, 150, SMALL, WHITE, RIGHT - text);
    Text("2. Write down what went wrong.", text, 190, SMALL, WHITE, RIGHT - text);
    Text("3. Send it. You need a GitHub account.", text, 230, SMALL, WHITE, RIGHT - text);
}

void Draw() {
    // The grey room of the Xbox 360 dashboard.
    Quad(0, 0,   1280, 240, 1, 1, 0, 0, 0xFF3F4342, 0xFF7F7F7F);
    Quad(0, 240, 1280, 280, 1, 1, 0, 0, 0xFF7F7F7F, 0xFFDBDBDB);
    Quad(0, 520, 1280, 200, 1, 1, 0, 0, 0xFFDBDBDB, 0xFFA2A2A2);

    const char* line = !g_online ? "AnyLink 360 is not running"
                     : g_status.problem[0] ? g_status.problem
                     : !g_status.dongle ? "Plug in the Bluetooth dongle"
                     : !g_status.ready ? "Starting the dongle..." : "Choose a device";
    if (g_showReport) {
        DrawReport();
    } else {
        TextRight("bluetooth", RIGHT, 66, TITLE, WHITE);
        TextRight(line, RIGHT, 132, SMALL, WHITE);
        if (g_online) DrawDevices();
        DrawSettings();
    }
    DrawButtons();
    Present();
}

} // namespace

void __cdecl main() {
    if (!InitDrawing()) XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
    DWORD readAt = GetTickCount();
    for (;;) {
        if (static_cast<LONG>(GetTickCount() - readAt) >= 0) {
            ReadStatus();
            readAt = GetTickCount() + 250;
        }
        const WORD keys = Pressed();
        if ((keys & XINPUT_GAMEPAD_B) && !g_showReport) break;
        if (keys & XINPUT_GAMEPAD_B) g_showReport = false;
        Handle(keys);
        Draw();
    }
    Call(ANYLINK_ORD_STOP_SCAN);
    Call(ANYLINK_ORD_PREPARE_EXIT);
    XLaunchNewImage(XLAUNCH_KEYWORD_DEFAULT_APP, 0);
}
