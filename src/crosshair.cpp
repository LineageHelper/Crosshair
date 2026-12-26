// Прицел поверх окон со значком в трее (Windows, WinAPI)
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shellapi.h>
#include <commdlg.h>
#include <string>
#include <cmath>
#include <objidl.h>
#include <gdiplus.h>
#include <dwmapi.h>
#include <cstdio>
#include <winhttp.h>
#include <wincrypt.h>
#include "update.h"
#define WIDE2(x) L##x
#define WIDE(x) WIDE2(x)
#define APP_VERSION_W WIDE(APP_VERSION)
using namespace Gdiplus;

const int WIN = 201;                       // размер окна прицела
const COLORREF KEY = RGB(255, 0, 255);     // прозрачный цвет
const UINT WM_TRAY = WM_APP + 1;

struct Cfg { int color, len, gap, thick, dot, outline, lines, circle, visible, lang, size, keyMenu, keyShow, ccolor, crad, shape; } g;
HWND g_overlay, g_main;
NOTIFYICONDATA g_nid = {};
UINT g_taskbarMsg;
HWND g_set;                                // окно настроек
int g_dpi = 96;
int S(int v) { return MulDiv(v, g_dpi, 96); }

const wchar_t* NAMES[] = { L"color", L"len", L"gap", L"thick", L"dot", L"outline", L"lines", L"circle", L"visible", L"lang", L"size", L"keyMenu", L"keyShow", L"ccolor", L"crad", L"shape" };
const int DEF[]  = { 0x00FF00, 8, 4, 2, 0, 1, 1, 0, 1, 0, 0, 0x034D, 0x0348, 0x0000FF, 30, 0 };
const int LOW[]  = { 0, 2, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 0 };
const int HIGH[] = { 0xFFFFFF, 60, 30, 8, 1, 1, 1, 1, 1, 2, 5000, 0xFFFF, 0xFFFF, 0xFFFFFF, 90, 6 };

const wchar_t* REG = L"Software\\TEzwiz\\Pricel";
void Load()
{
    int* v = &g.color;
    for (int i = 0; i < 16; i++) {
        DWORD d = 0, n = sizeof(d);
        bool ok = RegGetValue(HKEY_CURRENT_USER, REG, NAMES[i], RRF_RT_REG_DWORD, nullptr, &d, &n) == ERROR_SUCCESS;
        v[i] = ok && (int)d >= LOW[i] && (int)d <= HIGH[i] ? (int)d : DEF[i];
    }
}
void Save()
{
    const int* v = &g.color;
    for (int i = 0; i < 16; i++) {
        DWORD d = v[i];
        RegSetKeyValue(HKEY_CURRENT_USER, REG, NAMES[i], REG_DWORD, &d, sizeof(d));
    }
}

// готовые формы: 1 точка, 2 круг с точкой, 3 уголок, 4 диагональный, 5 разорванный круг, 6 снайперский
void Shape(HDC dc, int shape)
{
    const int c = WIN / 2, t = g.thick, a = g.gap + 2, b = a + g.len, R = g.crad;
    auto safe = [](int v) { return (COLORREF)v == KEY ? RGB(254, 0, 255) : (COLORREF)v; };
    for (int pass = g.outline ? 0 : 1; pass < 2; pass++) {
        const COLORREF col = pass ? safe(g.color) : RGB(0, 0, 0);
        const COLORREF col2 = pass ? safe(g.ccolor) : RGB(0, 0, 0);
        const int e = pass ? 0 : 1;
        HPEN pen = CreatePen(PS_SOLID, t + 2 * e, col);
        HGDIOBJ oldP = SelectObject(dc, pen);
        HGDIOBJ oldB = SelectObject(dc, GetStockObject(NULL_BRUSH));
        auto line = [&](int x1, int y1, int x2, int y2) {
            MoveToEx(dc, c + x1, c + y1, nullptr); LineTo(dc, c + x2, c + y2);
        };
        auto ring = [&](int rad) { Ellipse(dc, c - rad, c - rad, c + rad + 1, c + rad + 1); };
        auto dot = [&](int rad, COLORREF cl) {
            HBRUSH br = CreateSolidBrush(cl);
            HGDIOBJ p0 = SelectObject(dc, GetStockObject(NULL_PEN)), b0 = SelectObject(dc, br);
            ring(rad + e);
            SelectObject(dc, p0); SelectObject(dc, b0); DeleteObject(br);
        };
        if (shape == 1) dot(t + 2, col);
        if (shape == 2) { ring(R); dot(t, col); }
        if (shape == 3) { line(-b, b, 0, 0); line(0, 0, b, b); }
        if (shape == 4) {
            line(-b, -b, -a, -a); line(a, a, b, b); line(b, -b, a, -a); line(-a, a, -b, b);
            dot(t / 2 + 1, col2);
        }
        if (shape == 5) {                  // три дуги с разрывами
            SetArcDirection(dc, AD_COUNTERCLOCKWISE);
            for (int i = 0; i < 3; i++) {
                const double s0 = (32 + i * 120) * 3.14159265 / 180, s1 = s0 + 80 * 3.14159265 / 180;
                Arc(dc, c - R, c - R, c + R + 1, c + R + 1,
                    c + int(100 * cos(s0)), c - int(100 * sin(s0)), c + int(100 * cos(s1)), c - int(100 * sin(s1)));
            }
            dot(t, col2);
        }
        if (shape == 6) {
            ring(R);
            line(-R - g.len - 8, 0, -a - 6, 0); line(a + 6, 0, R + g.len + 8, 0); line(0, a + 6, 0, R + g.len + 8);
            dot(t / 2 + 1, col2);
        }
        SelectObject(dc, oldB);
        SelectObject(dc, oldP);
        DeleteObject(pen);
    }
}

void Draw(HDC dc)
{
    RECT all = { 0, 0, WIN, WIN };
    HBRUSH bg = CreateSolidBrush(KEY);
    FillRect(dc, &all, bg);
    DeleteObject(bg);

    if (g.shape) { Shape(dc, g.shape); return; }

    const int c = WIN / 2, t = g.thick, o = c - t / 2;
    HBRUSH black = CreateSolidBrush(RGB(0, 0, 0));
    HBRUSH color = CreateSolidBrush((COLORREF)g.color == KEY ? RGB(254, 0, 255) : (COLORREF)g.color);

    auto part = [&](RECT r) {
        if (g.outline) { RECT b = r; InflateRect(&b, 1, 1); FillRect(dc, &b, black); }
        FillRect(dc, &r, color);
    };
    if (g.circle) {                        // свой цвет и радиус, с метками
        const int rad = g.crad, k = 5;
        COLORREF cv = (COLORREF)g.ccolor == KEY ? RGB(254, 0, 255) : (COLORREF)g.ccolor;
        HGDIOBJ oldB = SelectObject(dc, GetStockObject(NULL_BRUSH));
        for (int pass = g.outline ? 0 : 1; pass < 2; pass++) {
            HPEN p = CreatePen(PS_SOLID, pass ? 2 : 4, pass ? cv : RGB(0, 0, 0));
            HGDIOBJ oldP = SelectObject(dc, p);
            Ellipse(dc, c - rad, c - rad, c + rad + 1, c + rad + 1);
            const int m[4][4] = { { -rad - k, 0, -rad + k, 0 }, { rad - k, 0, rad + k, 0 },
                                  { 0, -rad - k, 0, -rad + k }, { 0, rad - k, 0, rad + k } };
            for (auto& l : m) { MoveToEx(dc, c + l[0], c + l[1], nullptr); LineTo(dc, c + l[2], c + l[3]); }
            SelectObject(dc, oldP);
            DeleteObject(p);
        }
        SelectObject(dc, oldB);
    }
    if (g.lines) {
        part({ c - g.gap - g.len, o, c - g.gap, o + t });
        part({ c + g.gap, o, c + g.gap + g.len, o + t });
        part({ o, c - g.gap - g.len, o + t, c - g.gap });
        part({ o, c + g.gap, o + t, c + g.gap + g.len });
    }
    if (g.dot) part({ o, o, o + t, o + t });
    DeleteObject(black);
    DeleteObject(color);
}

void Center()
{
    SetWindowPos(g_overlay, HWND_TOPMOST,
        GetSystemMetrics(SM_CXSCREEN) / 2 - WIN / 2,
        GetSystemMetrics(SM_CYSCREEN) / 2 - WIN / 2,
        WIN, WIN, SWP_NOACTIVATE);
}
void Apply()
{
    ShowWindow(g_overlay, g.visible ? SW_SHOWNA : SW_HIDE);
    InvalidateRect(g_overlay, nullptr, FALSE);
    Save();
}

const int COLOR_V[] = { 0x00FF00, 0x0000FF, 0xFFFF00, 0x00FFFF, 0xFFFFFF };  // 0x00BBGGRR
const wchar_t* COLOR_N[] = { L"Зелёный", L"Красный", L"Голубой", L"Жёлтый", L"Белый" };

// идентификаторы элементов
enum { ID_SHOW = 100, ID_EXIT, ID_SETTINGS, ID_RESET, ID_OTHER,
       ID_LINES, ID_DOT, ID_CIRCLE, ID_OUTLINE, ID_CCOLOR, ID_SHAPE = 500,
       ID_COLOR = 200, ID_SLIDER = 300, ID_VALUE = 400 };

int* SLIDER_F[] = { &g.len, &g.gap, &g.thick, &g.crad };
const int SLIDER_FIELD[] = { 1, 2, 3, 14 };    // индексы в LOW/HIGH
const wchar_t* SLIDER_N[] = { L"Длина / радиус", L"Зазор", L"Толщина", L"Радиус круга" };
struct Check { int id; int* v; const wchar_t* name; };
Check CHECKS[] = { { ID_SHOW, &g.visible, L"Показывать прицел" },
                   { ID_LINES, &g.lines, L"Линии" },
                   { ID_DOT, &g.dot, L"Точка в центре" },
                   { ID_CIRCLE, &g.circle, L"Круг" },
                   { ID_OUTLINE, &g.outline, L"Чёрная обводка" } };

void Sync();

void PickColor()
{
    static COLORREF custom[16];
    CHOOSECOLOR cc = { sizeof(cc) };
    cc.hwndOwner = g_set;
    cc.rgbResult = g.color;
    cc.lpCustColors = custom;
    cc.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (ChooseColor(&cc)) { g.color = cc.rgbResult; Apply(); }
}

void Command(int id)
{
    if (id >= ID_COLOR && id < ID_COLOR + 5) g.color = COLOR_V[id - ID_COLOR];
    for (auto& c : CHECKS) if (c.id == id) *c.v ^= 1;
    if (id >= ID_SHAPE && id < ID_SHAPE + 7) g.shape = id - ID_SHAPE;
    if (id == ID_OTHER) { PickColor(); return; }
    if (id == ID_CCOLOR) {                  // следующий цвет круга по очереди
        int n = 0;
        for (int i = 0; i < 5; i++) if (COLOR_V[i] == g.ccolor) n = (i + 1) % 5;
        g.ccolor = COLOR_V[n];
    }
    if (id == ID_EXIT) { DestroyWindow(g_main); return; }
    if (id == ID_RESET) { int* v = &g.color; for (int k = 0; k < 9; k++) v[k] = DEF[k]; g.shape = 0; g.ccolor = DEF[13]; g.crad = DEF[14]; }
    Apply();
    Sync();
}

// ---------- окно настроек (своя отрисовка, координаты макета) ----------
const int UW = 974, UH = 1782;
float g_k = 0.5f;                       // масштаб макета
int g_drag = -1, g_hover = -1;          // ползунок / флаг под мышью
const wchar_t* TELEGRAM = L"TEzwiz";
int g_knob[4] = { -1, -1, -1, -1 };         // точное положение бегунка, px макета

int ValueAt(int i, int off)
{
    int lo = LOW[SLIDER_FIELD[i]], hi = HIGH[SLIDER_FIELD[i]], w = 470;
    return lo + (off * (hi - lo) + w / 2) / w;
}

enum { T_TITLE, T_APP, T_COLOR, T_LEN, T_GAP, T_THICK, T_CRAD, T_SHOW, T_LINES, T_DOT, T_CIRCLE, T_OUTLINE,
       T_RESET, T_TRAY, T_SETTINGS, T_EXIT, T_COUNT };
const wchar_t* TXT[3][T_COUNT] = {
 { L"Настройки прицела", L"Прицел", L"Цвет", L"Длина / радиус", L"Зазор", L"Толщина", L"Радиус круга", L"Показывать прицел",
   L"Линии", L"Точка в центре", L"Круг", L"Чёрная обводка", L"Сбросить", L"Свернуть в трей", L"Настройки…", L"Выход" },
 { L"Налаштування прицілу", L"Приціл", L"Колір", L"Довжина / радіус", L"Зазор", L"Товщина", L"Радіус кола", L"Показувати приціл",
   L"Лінії", L"Точка в центрі", L"Коло", L"Чорна обводка", L"Скинути", L"Згорнути в трей", L"Налаштування…", L"Вихід" },
 { L"Crosshair settings", L"Crosshair", L"Color", L"Length / radius", L"Gap", L"Thickness", L"Circle radius", L"Show crosshair",
   L"Lines", L"Center dot", L"Circle", L"Black outline", L"Reset", L"Minimize to tray", L"Settings…", L"Exit" } };
const wchar_t* LANG_N[] = { L"Русский", L"Українська", L"English" };
const wchar_t* Tr(int id) { return TXT[g.lang][id]; }

void Sync() { if (g_set) InvalidateRect(g_set, nullptr, FALSE); }

const Color C_BG(255, 9, 14, 21), C_HEAD(255, 14, 21, 30), C_CARD(255, 23, 31, 44), C_LINE(255, 44, 57, 77),
            C_TEXT(255, 238, 241, 248), C_DIM(255, 120, 133, 160), C_ACC(255, 30, 240, 140), C_DARK(255, 6, 14, 14);

// области в координатах макета
Rect FlagR(int i)   { return Rect(674 + i * 94, 94, 74, 62); }
Rect SwatchR(int i) { return Rect(56 + i * 117, 680, 78, 78); }
Rect RowR(int i)    { return Rect(24, 788 + i * 83, 926, 74); }
Rect ShapeR(int i) { return Rect(24 + i * 133, 1122, 128, 76); }
Rect TrackR(int i)  { return Rect(352, 811 + i * 83, 470, 28); }
Rect ToggleR(int i) { return Rect(24 + (i % 2) * 474, 1216 + (i / 2) * 83, 452, 76); }
const Rect RESET_R(26, 1556, 452, 94), HIDE_R(498, 1556, 452, 94), TG_R(680, 1706, 224, 58), GRIP_R(914, 1722, 60, 60),
           MIN_R(662, 2, 76, 62), CLOSE_R(884, 2, 76, 62);

// ---------- горячие клавиши (слот 0: меню, слот 1: прицел) ----------
int g_capture = -1;                     // какой слот ждёт клавишу
int g_busy = -1;                        // слот, где клавиша оказалась занята
const int KEY_ID[2] = { ID_SETTINGS, ID_SHOW };
const wchar_t* BIND_N[3][2] = { { L"Открыть меню", L"Вкл/выкл прицел" },
                                { L"Відкрити меню", L"Увімк/вимк приціл" },
                                { L"Open menu", L"Toggle crosshair" } };
const wchar_t* BIND_ST[3][3] = { { L"нажмите…", L"занято", L"нет" },
                                 { L"натисніть…", L"зайнято", L"немає" },
                                 { L"press key…", L"in use", L"none" } };
int* BindKey(int i) { return i ? &g.keyShow : &g.keyMenu; }
Rect BindR(int i) { return Rect(24 + i * 474, 1465, 452, 76); }

bool Register(int i)
{
    UnregisterHotKey(g_main, KEY_ID[i]);
    int k = *BindKey(i);
    return !k || RegisterHotKey(g_main, KEY_ID[i], (k >> 8) | 0x4000 /* без автоповтора */, k & 0xFF);
}
std::wstring KeyName(int k)
{
    if (!k) return BIND_ST[g.lang][2];
    std::wstring s;
    if (k & (MOD_CONTROL << 8)) s += L"Ctrl+";
    if (k & (MOD_ALT << 8)) s += L"Alt+";
    if (k & (MOD_SHIFT << 8)) s += L"Shift+";
    UINT vk = k & 0xFF;
    if (vk >= VK_F1 && vk <= VK_F24) return s + L"F" + std::to_wstring(vk - VK_F1 + 1);
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return s + (wchar_t)vk;
    wchar_t name[32] = L"?";
    LONG lp = MapVirtualKey(vk, MAPVK_VK_TO_VSC) << 16;
    if (vk >= VK_PRIOR && vk <= VK_DELETE) lp |= 1 << 24;
    GetKeyNameText(lp, name, 32);
    return s + name;
}
void StopCapture()
{
    if (g_capture < 0) return;
    g_capture = -1;
    Register(0); Register(1);
    Sync();
}
void StartCapture(int i)
{
    StopCapture();
    g_capture = i; g_busy = -1;
    UnregisterHotKey(g_main, KEY_ID[0]);        // чтобы поймать и текущие сочетания
    UnregisterHotKey(g_main, KEY_ID[1]);
    Sync();
}
void Captured(UINT vk)
{
    if (vk == VK_CONTROL || vk == VK_MENU || vk == VK_SHIFT || vk == VK_LWIN || vk == VK_RWIN) return;
    int i = g_capture;
    if (vk != VK_ESCAPE) {
        int mods = (GetKeyState(VK_CONTROL) < 0 ? MOD_CONTROL : 0) |
                   (GetKeyState(VK_MENU) < 0 ? MOD_ALT : 0) |
                   (GetKeyState(VK_SHIFT) < 0 ? MOD_SHIFT : 0);
        int old = *BindKey(i);
        *BindKey(i) = (vk == VK_DELETE || vk == VK_BACK) ? 0 : (mods << 8) | vk;
        Register(1 - i);
        if (!Register(i)) { *BindKey(i) = old; g_busy = i; }
        Save();
    }
    StopCapture();
}

void Path(GraphicsPath& p, const Rect& r, int rad)
{
    int d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}
void Box2(Graphics& gr, const Rect& r, int rad, Color fill, Color edge = Color(0, 0, 0, 0))
{
    GraphicsPath p;
    Path(p, r, rad);
    SolidBrush b(fill);
    gr.FillPath(&b, &p);
    Pen pen(edge, 2);
    if (edge.GetA()) gr.DrawPath(&pen, &p);
}
void Glow(Graphics& gr, const Rect& r, int rad)
{
    for (int i = 6; i >= 1; i--) {
        Rect o = r; o.Inflate(i * 2, i * 2);
        GraphicsPath p; Path(p, o, rad + i * 2);
        Pen pen(Color(34 - i * 4, 30, 240, 140), 3);
        gr.DrawPath(&pen, &p);
    }
}
void Text(Graphics& gr, const wchar_t* s, const Rect& r, REAL size, Color c, int style = FontStyleRegular,
          StringAlignment a = StringAlignmentNear)
{
    Font f(L"Segoe UI", size, style, UnitPixel);
    StringFormat sf;
    sf.SetAlignment(a);
    sf.SetLineAlignment(StringAlignmentCenter);
    sf.SetFormatFlags(StringFormatFlagsNoWrap);
    SolidBrush b(c);
    gr.DrawString(s, -1, &f, RectF(r.X, r.Y, r.Width, r.Height), &sf, &b);
}
void Cross(Graphics& gr, int x, int y, int rad, REAL w)
{
    Pen p(C_ACC, w);
    p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    gr.DrawEllipse(&p, x - rad, y - rad, rad * 2, rad * 2);
    int a = rad * 2 / 5, b = rad * 4 / 3;
    gr.DrawLine(&p, x, y - b, x, y - a); gr.DrawLine(&p, x, y + a, x, y + b);
    gr.DrawLine(&p, x - b, y, x - a, y); gr.DrawLine(&p, x + a, y, x + b, y);
}
void Flag(Graphics& gr, int lang, const Rect& r)
{
    Rect f(r.X + 13, r.Y + 11, 48, 40);
    GraphicsPath p; Path(p, f, 7);
    GraphicsState st = gr.Save();
    gr.SetClip(&p);
    if (lang == 0) {
        SolidBrush w(Color(255, 255, 255, 255)), bl(Color(255, 0, 57, 166)), rd(Color(255, 213, 43, 30));
        gr.FillRectangle(&w, f.X, f.Y, f.Width, 14);
        gr.FillRectangle(&bl, f.X, f.Y + 13, f.Width, 14);
        gr.FillRectangle(&rd, f.X, f.Y + 27, f.Width, 13);
    } else if (lang == 1) {
        SolidBrush bl(Color(255, 0, 87, 183)), ye(Color(255, 255, 215, 0));
        gr.FillRectangle(&bl, f.X, f.Y, f.Width, 20);
        gr.FillRectangle(&ye, f.X, f.Y + 20, f.Width, 20);
    } else {
        SolidBrush bl(Color(255, 1, 33, 105));
        gr.FillRectangle(&bl, f);
        Pen w(Color(255, 255, 255, 255), 9), rd(Color(255, 200, 16, 46), 4), W(Color(255, 255, 255, 255), 14), R(Color(255, 200, 16, 46), 8);
        gr.DrawLine(&w, f.X, f.Y, f.GetRight(), f.GetBottom());
        gr.DrawLine(&w, f.X, f.GetBottom(), f.GetRight(), f.Y);
        gr.DrawLine(&rd, f.X, f.Y, f.GetRight(), f.GetBottom());
        gr.DrawLine(&rd, f.X, f.GetBottom(), f.GetRight(), f.Y);
        gr.DrawLine(&W, f.X + 24, f.Y, f.X + 24, f.GetBottom());
        gr.DrawLine(&W, f.X, f.Y + 20, f.GetRight(), f.Y + 20);
        gr.DrawLine(&R, f.X + 24, f.Y, f.X + 24, f.GetBottom());
        gr.DrawLine(&R, f.X, f.Y + 20, f.GetRight(), f.Y + 20);
    }
    gr.Restore(st);
}
void Stripe(Graphics& gr, int x, int y, int h)     // косые зелёные полосы
{
    for (int i = 0; i < 2; i++) {
        int s = x + i * 90;
        Point q[] = { { s + h, y }, { s + h + 70, y }, { s + 70, y + h }, { s, y + h } };
        SolidBrush b(Color(30 - i * 14, 30, 240, 140));
        gr.FillPolygon(&b, q, 4);
    }
}

void Paint(HDC dc)
{
    Graphics gr(dc);
    gr.ScaleTransform(g_k, g_k);
    gr.SetSmoothingMode(SmoothingModeAntiAlias);
    gr.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    gr.Clear(C_BG);

    // заголовок окна
    SolidBrush head(C_HEAD);
    gr.FillRectangle(&head, 0, 0, UW, 66);
    Cross(gr, 34, 33, 12, 3);
    Text(gr, Tr(T_TITLE), Rect(78, 0, 560, 66), 28, C_TEXT);
    Pen wp(C_TEXT, 2.5f);
    Text(gr, L"v" APP_VERSION_W, Rect(560, 0, 100, 66), 20, C_TEXT);
    gr.DrawLine(&wp, 680, 33, 706, 33);
    gr.DrawLine(&wp, 908, 21, 932, 45); gr.DrawLine(&wp, 908, 45, 932, 21);
    Pen sep(C_LINE, 2);
    gr.DrawLine(&sep, 0, 66, UW, 66);

    // шапка
    Stripe(gr, 450, 68, 150);
    Cross(gr, 92, 142, 42, 8);
    Text(gr, Tr(T_APP), Rect(188, 90, 470, 104), 66, C_TEXT, FontStyleBold);
    gr.DrawLine(&sep, 0, 219, UW, 219);
    Box2(gr, Rect(664, 89, 282, 72), 16, C_HEAD, C_LINE);
    Glow(gr, FlagR(g.lang), 14);
    Box2(gr, FlagR(g.lang), 14, C_CARD, C_ACC);
    for (int i = 0; i < 3; i++) Flag(gr, i, FlagR(i));

    // превью
    Box2(gr, Rect(26, 240, 922, 362), 20, Color(255, 27, 37, 54), Color(255, 62, 80, 108));

    // цвет
    SolidBrush white(C_TEXT), hole(C_BG);
    gr.FillEllipse(&white, 38, 622, 42, 40);
    const int dots[][2] = { { 46, 640 }, { 50, 630 }, { 61, 627 }, { 70, 634 } };
    for (auto& d : dots) gr.FillEllipse(&hole, d[0], d[1], 7, 7);
    gr.FillEllipse(&hole, 63, 648, 18, 14);
    Text(gr, Tr(T_COLOR), Rect(102, 618, 300, 50), 32, C_TEXT, FontStyleBold);
    for (int i = 0; i < 6; i++) {
        Rect r = SwatchR(i);
        if (i < 5) {
            COLORREF v = COLOR_V[i];
            if ((int)v == g.color) {
                Rect o = r; o.Inflate(9, 9);
                Glow(gr, o, 47);
                Pen sel(C_ACC, 4);
                gr.DrawEllipse(&sel, o);
            }
            SolidBrush b(Color(255, GetRValue(v), GetGValue(v), GetBValue(v)));
            gr.FillEllipse(&b, r);
        } else {
            Box2(gr, r, 39, C_CARD, C_LINE);
            Pen pl(C_TEXT, 4);
            gr.DrawLine(&pl, r.X + 24, r.Y + 39, r.X + 54, r.Y + 39);
            gr.DrawLine(&pl, r.X + 39, r.Y + 24, r.X + 39, r.Y + 54);
        }
    }

    // ползунки
    for (int i = 0; i < 4; i++) {
        Rect row = RowR(i), t = TrackR(i);
        int cy = row.Y + 37;
        Box2(gr, row, 16, C_CARD, C_LINE);
        Pen ic(C_TEXT, 4);
        ic.SetStartCap(LineCapRound); ic.SetEndCap(LineCapRound);
        if (i == 0) {
            gr.DrawLine(&ic, 48, cy, 82, cy);
            gr.DrawLine(&ic, 48, cy, 58, cy - 9); gr.DrawLine(&ic, 48, cy, 58, cy + 9);
            gr.DrawLine(&ic, 82, cy, 72, cy - 9); gr.DrawLine(&ic, 82, cy, 72, cy + 9);
        } else if (i == 1) {
            gr.DrawLine(&ic, 65, cy - 18, 65, cy + 18);
            gr.DrawLine(&ic, 65, cy - 18, 56, cy - 9); gr.DrawLine(&ic, 65, cy - 18, 74, cy - 9);
            gr.DrawLine(&ic, 65, cy + 18, 56, cy + 9); gr.DrawLine(&ic, 65, cy + 18, 74, cy + 9);
        } else if (i == 3) {
            gr.DrawEllipse(&ic, 49, cy - 16, 32, 32);
        } else {
            gr.DrawLine(&ic, 49, cy - 12, 49, cy + 12); gr.DrawLine(&ic, 81, cy - 12, 81, cy + 12);
            gr.DrawLine(&ic, 56, cy, 74, cy);
        }
        Text(gr, Tr(T_LEN + i), Rect(108, row.Y, 240, 74), 27, C_TEXT);
        int lo = LOW[SLIDER_FIELD[i]], hi = HIGH[SLIDER_FIELD[i]];
        int x = t.X + t.Width * (*SLIDER_F[i] - lo) / (hi - lo);
        if (g_knob[i] >= 0 && ValueAt(i, g_knob[i]) == *SLIDER_F[i]) x = t.X + g_knob[i];
        Box2(gr, Rect(t.X, cy - 7, t.Width, 14), 7, C_LINE);
        Box2(gr, Rect(t.X, cy - 7, x - t.X + 14, 14), 7, C_ACC);
        gr.FillEllipse(&white, x - 19, cy - 19, 38, 38);
        Box2(gr, Rect(862, row.Y + 9, 72, 56), 12, C_BG);
        Text(gr, std::to_wstring(*SLIDER_F[i]).c_str(), Rect(862, row.Y + 9, 72, 56), 32, C_TEXT,
             FontStyleBold, StringAlignmentCenter);
    }

    // формы прицела
    {
        const wchar_t* own[] = { L"Свой", L"Свій", L"Custom" };
        const wchar_t* sn[3][6] = {
            { L"Точка", L"Круг", L"Уголок", L"Диагон.", L"Разрыв", L"Снайпер" },
            { L"Точка", L"Коло", L"Кутик", L"Діагон.", L"Розрив", L"Снайпер" },
            { L"Dot", L"Circle", L"Chevron", L"Diagonal", L"Broken", L"Sniper" } };
        for (int i = 0; i < 7; i++) {
            Rect r = ShapeR(i);
            Box2(gr, r, 14, C_CARD, g.shape == i ? C_ACC : C_LINE);
            Text(gr, i ? sn[g.lang][i - 1] : own[g.lang], r, 24, g.shape == i ? C_ACC : C_TEXT,
                 FontStyleBold, StringAlignmentCenter);
        }
    }

    // переключатели (порядок CHECKS: показ, линии, точка, круг, обводка)
    for (int i = 0; i < 5; i++) {
        Rect r = ToggleR(i);
        bool on = *CHECKS[i].v;
        Box2(gr, r, 16, C_CARD, C_LINE);
        Box2(gr, Rect(r.X + 22, r.Y + 11, 108, 54), 27, on ? C_ACC : C_LINE);
        gr.FillEllipse(&white, r.X + (on ? 81 : 28), r.Y + 17, 42, 42);
        Text(gr, Tr(T_SHOW + i), Rect(r.X + 158, r.Y, 290, 76), 28, C_TEXT);
    }

    // кнопка цвета круга
    {
        Rect r = ToggleR(5);
        Box2(gr, r, 16, C_CARD, C_LINE);
        SolidBrush b(Color(255, GetRValue(g.ccolor), GetGValue(g.ccolor), GetBValue(g.ccolor)));
        gr.FillEllipse(&b, r.X + 49, r.Y + 11, 54, 54);
        const wchar_t* n[] = { L"Цвет круга", L"Колір кола", L"Circle color" };
        Text(gr, n[g.lang], Rect(r.X + 158, r.Y, 290, 76), 28, C_TEXT);
    }

    // слоты клавиш
    for (int i = 0; i < 2; i++) {
        Rect r = BindR(i), v(r.X + 242, r.Y + 10, 198, 56);
        Box2(gr, r, 16, C_CARD, C_LINE);
        Text(gr, BIND_N[g.lang][i], Rect(r.X + 14, r.Y, 228, 76), 24, C_TEXT);
        std::wstring k = g_capture == i ? BIND_ST[g.lang][0] : g_busy == i ? BIND_ST[g.lang][1] : KeyName(*BindKey(i));
        Box2(gr, v, 12, C_BG, g_capture == i ? C_ACC : C_LINE);
        Text(gr, k.c_str(), v, k.size() > 12 ? 19 : 25, C_ACC, FontStyleBold, StringAlignmentCenter);
    }

    // кнопки (нарисованы со сдвигом на высоту ряда клавиш)
    gr.TranslateTransform(0, 252);
    Rect reset(26, 1304, 452, 94), hide(498, 1304, 452, 94);
    Box2(gr, reset, 18, C_CARD, Color(255, 62, 80, 108));
    Pen ar(C_TEXT, 5);
    gr.DrawArc(&ar, 142, 1330, 42, 42, -20, 310);
    Point tip[] = { { 170, 1326 }, { 188, 1345 }, { 165, 1347 } };
    gr.FillPolygon(&white, tip, 3);
    Text(gr, Tr(T_RESET), Rect(212, 1304, 260, 94), 33, C_TEXT, FontStyleBold);
    Glow(gr, hide, 18);
    Box2(gr, hide, 18, C_ACC);
    Pen dk(C_DARK, 8);
    gr.DrawLine(&dk, 548, 1352, 548, 1374); gr.DrawLine(&dk, 544, 1374, 592, 1374);
    gr.DrawLine(&dk, 588, 1374, 588, 1352); gr.DrawLine(&dk, 568, 1324, 568, 1350);
    SolidBrush dkb(C_DARK);
    Point dn[] = { { 552, 1343 }, { 584, 1343 }, { 568, 1362 } };
    gr.FillPolygon(&dkb, dn, 3);
    Text(gr, Tr(T_TRAY), Rect(610, 1304, 336, 94), 31, C_DARK, FontStyleBold);

    // подвал: только Telegram
    gr.DrawLine(&sep, 0, 1434, UW, 1434);
    Stripe(gr, 520, 1436, 94);
    SolidBrush acc(C_ACC);
    Point plane[] = { { 690, 1484 }, { 730, 1467 }, { 722, 1502 }, { 711, 1493 }, { 704, 1500 }, { 703, 1490 } };
    gr.FillPolygon(&acc, plane, 6);
    Text(gr, (std::wstring(L"t.me/") + TELEGRAM).c_str(), Rect(742, 1454, 172, 58), 28, C_ACC, FontStyleUnderline);

    gr.TranslateTransform(0, -252);

    // уголок для изменения размера
    Pen grip(C_ACC, 5);
    grip.SetStartCap(LineCapRound); grip.SetEndCap(LineCapRound);
    for (int i = 0; i < 3; i++) {
        int o = 14 + i * 14;
        gr.DrawLine(&grip, UW - 10 - o, UH - 10, UW - 10, UH - 10 - o);
    }

    // подсказка языка
    if (g_hover >= 0) {
        Rect f = FlagR(g_hover);
        int x = f.X + 37 - 78; if (x > UW - 170) x = UW - 170;
        Box2(gr, Rect(x, 168, 156, 52), 12, C_CARD, C_LINE);
        Text(gr, LANG_N[g_hover], Rect(x, 168, 156, 52), 25, C_TEXT, FontStyleRegular, StringAlignmentCenter);
    }

    // прицел в превью (тот же, что на экране, увеличен в масштабе окна)
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, WIN, WIN);
    HGDIOBJ old = SelectObject(mem, bmp);
    Draw(mem);
    int saved = SaveDC(dc);
    IntersectClipRect(dc, int(32 * g_k), int(246 * g_k), int(942 * g_k), int(596 * g_k));
    int z = int(WIN * 2 * g_k + 0.5f);
    if (z < WIN) z = WIN;
    TransparentBlt(dc, int(487 * g_k) - z / 2, int(421 * g_k) - z / 2, z, z, mem, 0, 0, WIN, WIN, KEY);
    RestoreDC(dc, saved);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
}

void SetSlider(int i, int v)    // перерисовка без записи в файл
{
    int lo = LOW[SLIDER_FIELD[i]], hi = HIGH[SLIDER_FIELD[i]];
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    if (v != *SLIDER_F[i]) {
        *SLIDER_F[i] = v;
        InvalidateRect(g_overlay, nullptr, FALSE);
    }
    Sync();
    UpdateWindow(g_set);
}
void Drag(int x)
{
    Rect r = TrackR(g_drag);
    int off = x - r.X;
    if (off < 0) off = 0;
    if (off > r.Width) off = r.Width;
    g_knob[g_drag] = off;
    SetSlider(g_drag, ValueAt(g_drag, off));
}

bool g_sizing = false;
POINT g_start;                          // где начали тянуть
float g_startK;

float ClampK(HWND h, float k)           // от мелкого до высоты экрана
{
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfo(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    float hi = (mi.rcWork.bottom - mi.rcWork.top - 16) / (float)UH;
    if (k < 0.3f) k = 0.3f;
    return k > hi ? hi : k;
}
void Resize(HWND h)
{
    POINT c; GetCursorPos(&c);
    g_k = ClampK(h, g_startK + ((c.x - g_start.x) / (float)UW + (c.y - g_start.y) / (float)UH) / 2);
    SetWindowPos(h, nullptr, 0, 0, int(UW * g_k), int(UH * g_k), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    InvalidateRect(h, nullptr, FALSE);
    UpdateWindow(h);
}

void SetLang(int i)
{
    g.lang = i;
    Save();
    SetWindowText(g_set, Tr(T_TITLE));
    lstrcpy(g_nid.szTip, Tr(T_APP));
    Shell_NotifyIcon(NIM_MODIFY, &g_nid);
    Sync();
}

bool Clickable(POINT p)
{
    auto hit = [&](const Rect& r) { return r.Contains(p.x, p.y) != 0; };
    for (int i = 0; i < 6; i++) if (hit(SwatchR(i))) return true;
    for (int i = 0; i < 5; i++) if (hit(ToggleR(i))) return true;
    for (int i = 0; i < 3; i++) if (hit(FlagR(i))) return true;
    for (int i = 0; i < 4; i++) if (hit(TrackR(i))) return true;
    if (hit(ToggleR(5))) return true;
    for (int i = 0; i < 7; i++) if (hit(ShapeR(i))) return true;
    return hit(BindR(0)) || hit(BindR(1)) || hit(RESET_R) || hit(HIDE_R) || hit(TG_R) || hit(MIN_R) || hit(CLOSE_R);
}

LRESULT CALLBACK SettingsProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    POINT p = { int((short)LOWORD(lp) / g_k), int((short)HIWORD(lp) / g_k) };
    auto hit = [&](const Rect& r) { return r.Contains(p.x, p.y) != 0; };
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
        HGDIOBJ old = SelectObject(mem, bmp);
        Paint(mem);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {                  // перетаскивание за заголовок
        POINT s = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(h, &s);
        POINT d = { int(s.x / g_k), int(s.y / g_k) };
        if (d.y < 66 && !Clickable(d)) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_SETCURSOR: {
        POINT c; GetCursorPos(&c); ScreenToClient(h, &c);
        POINT d = { int(c.x / g_k), int(c.y / g_k) };
        if (LOWORD(lp) == HTCLIENT && (g_sizing || GRIP_R.Contains(d.x, d.y))) {
            SetCursor(LoadCursor(nullptr, IDC_SIZENWSE)); return TRUE;
        }
        if (LOWORD(lp) == HTCLIENT && Clickable(d)) { SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE; }
        break;
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (g_capture >= 0) { Captured((UINT)wp); return 0; }
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { DestroyWindow(h); return 0; }
        break;
    case WM_KILLFOCUS: StopCapture(); break;
    case WM_LBUTTONDOWN:
        for (int i = 0; i < 2; i++) if (hit(BindR(i))) { SetFocus(h); StartCapture(i); return 0; }
        StopCapture();
        if (hit(GRIP_R)) {
            g_sizing = true; g_startK = g_k; GetCursorPos(&g_start);
            SetCapture(h); return 0;
        }
        if (hit(CLOSE_R) || hit(HIDE_R)) { DestroyWindow(h); return 0; }
        if (hit(MIN_R)) { ShowWindow(h, SW_MINIMIZE); return 0; }
        for (int i = 0; i < 3; i++) if (hit(FlagR(i))) { SetLang(i); return 0; }
        for (int i = 0; i < 6; i++)
            if (hit(SwatchR(i))) { Command(i < 5 ? ID_COLOR + i : ID_OTHER); return 0; }
        for (int i = 0; i < 4; i++) {
            Rect r = TrackR(i);
            r.Inflate(20, 8);
            if (hit(r)) { g_drag = i; SetCapture(h); Drag(p.x); return 0; }
        }
        for (int i = 0; i < 5; i++)
            if (hit(ToggleR(i))) { Command(CHECKS[i].id); return 0; }
        for (int i = 0; i < 7; i++)
            if (hit(ShapeR(i))) { Command(ID_SHAPE + i); return 0; }
        if (hit(ToggleR(5))) Command(ID_CCOLOR);
        else if (hit(RESET_R)) Command(ID_RESET);
        else if (hit(TG_R))
            ShellExecute(h, L"open", (std::wstring(L"https://t.me/") + TELEGRAM).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return 0;
    case WM_MOUSEMOVE: {
        if (g_sizing) { Resize(h); return 0; }
        if (g_drag >= 0) { Drag(p.x); return 0; }
        int hov = -1;
        for (int i = 0; i < 3; i++) if (hit(FlagR(i))) hov = i;
        if (hov != g_hover) { g_hover = hov; Sync(); }
        TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, h, 0 };
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_hover = -1; Sync(); return 0;
    case WM_LBUTTONUP: if (g_drag >= 0 || g_sizing) ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED:
        if (g_drag >= 0) Save();                 // сохраняем, когда отпустили
        g_drag = -1;
        if (g_sizing) { g.size = int(g_k * 1000); Save(); g_sizing = false; }
        return 0;
    case WM_MOUSEWHEEL: {                        // колесо мыши: по 1 px
        POINT c = { (short)LOWORD(lp), (short)HIWORD(lp) };
        ScreenToClient(h, &c);
        for (int i = 0; i < 4; i++)
            if (RowR(i).Contains(int(c.x / g_k), int(c.y / g_k))) {
                g_knob[i] = -1;
                SetSlider(i, *SLIDER_F[i] + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1 : -1));
                Save();
            }
        return 0;
    }
    case WM_DESTROY: StopCapture(); g_busy = -1; g_set = nullptr; g_hover = -1; return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

void OpenSettings()
{
    if (g_set) {
        ShowWindow(g_set, SW_RESTORE);
        SetForegroundWindow(g_set);
        return;
    }
    RECT wa;
    SystemParametersInfo(SPI_GETWORKAREA, 0, &wa, 0);
    g_k = 0.5f * g_dpi / 96.0f;
    float fit = (wa.bottom - wa.top - 16) / (float)UH;     // чтобы влезло по высоте
    if (g.size) g_k = g.size / 1000.0f;
    if (g_k > fit) g_k = fit;
    int w = int(UW * g_k), h = int(UH * g_k);
    g_set = CreateWindowEx(WS_EX_APPWINDOW, L"CrosshairSettings", Tr(T_TITLE),
                           WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                           wa.right - w - 40, wa.top + 8, w, h, nullptr, nullptr, GetModuleHandle(nullptr), nullptr);
    DWORD round = 2;                                        // скруглённые углы (Windows 11)
    DwmSetWindowAttribute(g_set, 33, &round, sizeof(round));
    ShowWindow(g_set, SW_SHOW);
    SetForegroundWindow(g_set);
}

const wchar_t* TXT_MENU(int i)
{
    static std::wstring t[3];
    t[0] = Tr(T_SETTINGS);
    t[1] = std::wstring(Tr(T_SHOW)) + L"\t" + (g.keyShow ? KeyName(g.keyShow) : L"");
    t[2] = std::wstring(Tr(T_EXIT)) + L"\tCtrl+Alt+Q";
    return t[i].c_str();
}

void ShowMenu()
{
    HMENU m = CreatePopupMenu();
    AppendMenu(m, MF_STRING, ID_SETTINGS, TXT_MENU(0));
    AppendMenu(m, MF_STRING | (g.visible ? MF_CHECKED : 0), ID_SHOW, TXT_MENU(1));
    AppendMenu(m, MF_SEPARATOR, 0, nullptr);
    AppendMenu(m, MF_STRING, ID_EXIT, TXT_MENU(2));
    SetMenuDefaultItem(m, ID_SETTINGS, FALSE);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(g_main);
    TrackPopupMenu(m, TPM_RIGHTBUTTON, p.x, p.y, 0, g_main, nullptr);
    PostMessage(g_main, WM_NULL, 0, 0);
    DestroyMenu(m);
}

LRESULT CALLBACK OverlayProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        Draw(BeginPaint(h, &ps));
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

HANDLE g_mutex;
bool g_restart = false;                     // после обновления запустить новую версию

LRESULT CALLBACK MainProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_taskbarMsg && msg == g_taskbarMsg) {    // перезапуск проводника
        Shell_NotifyIcon(NIM_ADD, &g_nid);
        return 0;
    }
    switch (msg) {
    case WM_TRAY:
        if (lp == WM_RBUTTONUP) ShowMenu();
        if (lp == WM_LBUTTONUP) OpenSettings();
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_SETTINGS) OpenSettings();
        else Command(LOWORD(wp));
        return 0;
    case WM_HOTKEY:
        if (wp != ID_SETTINGS) Command((int)wp);
        else if (g_set && !IsIconic(g_set)) DestroyWindow(g_set);   // повторное нажатие закрывает
        else OpenSettings();
        return 0;
    case WM_TIMER:   // только держим поверх окон, без перемещения
        if (g.visible) SetWindowPos(g_overlay, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        return 0;
    case WM_DISPLAYCHANGE: Center(); return 0;
    case WM_UPDATE:                         // новая версия уже на месте
        Save();
        g_restart = true;
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        Shell_NotifyIcon(NIM_DELETE, &g_nid);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int)
{
    g_mutex = CreateMutex(nullptr, TRUE, L"CrosshairOverlayMutex");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    SetProcessDPIAware();

    Load();

    WNDCLASS wc = {};
    wc.hInstance = inst;
    wc.lpfnWndProc = OverlayProc;
    wc.lpszClassName = L"CrosshairOverlay";
    RegisterClass(&wc);
    wc.lpfnWndProc = MainProc;
    wc.lpszClassName = L"CrosshairMain";
    RegisterClass(&wc);

    HDC screen = GetDC(nullptr);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    wc.lpfnWndProc = SettingsProc;
    wc.lpszClassName = L"CrosshairSettings";
    wc.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIcon(inst, MAKEINTRESOURCE(1));
    RegisterClass(&wc);

    GdiplusStartupInput gsi;
    ULONG_PTR token;
    GdiplusStartup(&token, &gsi, nullptr);

    g_main = CreateWindow(L"CrosshairMain", L"Прицел", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    g_overlay = CreateWindowEx(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        L"CrosshairOverlay", L"Crosshair", WS_POPUP, 0, 0, WIN, WIN, nullptr, nullptr, inst, nullptr);
    if (!g_main || !g_overlay) return 1;
    SetLayeredWindowAttributes(g_overlay, KEY, 0, LWA_COLORKEY);

    g_taskbarMsg = RegisterWindowMessage(L"TaskbarCreated");
    g_nid.cbSize = sizeof(g_nid);
    g_nid.hWnd = g_main;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAY;
    g_nid.hIcon = (HICON)LoadImage(inst, MAKEINTRESOURCE(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    lstrcpy(g_nid.szTip, Tr(T_APP));
    Shell_NotifyIcon(NIM_ADD, &g_nid);

    Register(0);
    Register(1);
    RegisterHotKey(g_main, ID_EXIT, MOD_CONTROL | MOD_ALT, 'Q');

    Center();
    ShowWindow(g_overlay, g.visible ? SW_SHOWNA : SW_HIDE);
    SetTimer(g_main, 1, 1000, nullptr);
    DeleteFileW((ExePath() + L".old").c_str());     // остаток прошлого обновления
    CloseHandle(CreateThread(nullptr, 0, UpdateThread, g_main, 0, nullptr));

    MSG m;
    while (GetMessage(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessage(&m);
    }
    if (g_restart) {
        CloseHandle(g_mutex);
        std::wstring cmd = L"\"" + ExePath() + L"\"";
        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
    }
    return 0;
}
