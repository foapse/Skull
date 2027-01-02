#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <xinput.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define HELD 1
#define WENT_DOWN 2

typedef struct {
    uint32_t open, width, height, buttons, pad, pad_buttons;
    float mouse_x, mouse_y, wheel, scale;
    float left_x, left_y, right_x, right_y, left_trigger, right_trigger;
    float look_x, look_y;
    uint32_t text_count;
    uint8_t text[64];
} State;

static struct {
    HWND hwnd;
    int closed;
    uint8_t keys[256];
    uint32_t text_count;
    uint8_t text[64];
    uint32_t buttons, tapped;
    float mouse_x, mouse_y, wheel;
    float look_x, look_y;
    /* What the program asked for, and what the window holds right now. */
    int capture, held;
    /* Where the window was before it covered the screen. */
    int full;
    WINDOWPLACEMENT place;
    DWORD pad_retry;
    DWORD(WINAPI *pad_state)(DWORD, XINPUT_STATE *);
} g;

static void button(HWND hwnd, uint32_t which, int down) {
    if (down) {
        g.buttons |= which;
        g.tapped |= which;
        SetCapture(hwnd);
    } else {
        g.buttons &= ~which;
        if (!g.buttons) ReleaseCapture();
    }
}

static void key(WPARAM code, LPARAM flags, int down) {
    if (code > 255) return;
    if (!down) g.keys[code] &= ~HELD;
    else {
        if (!(flags & (1 << 30))) g.keys[code] |= WENT_DOWN;
        g.keys[code] |= HELD;
    }
}

/* Holding works only while the window has the focus, so it is redone when that comes back. */
static void hold(int on) {
    if (on == g.held) return;
    g.held = on;
    if (on) {
        RECT area;
        GetClientRect(g.hwnd, &area);
        MapWindowPoints(g.hwnd, NULL, (POINT *)&area, 2);
        ClipCursor(&area);
        ShowCursor(FALSE);
    } else {
        ClipCursor(NULL);
        ShowCursor(TRUE);
    }
}

static void motion(LPARAM l) {
    RAWINPUT input;
    UINT size = sizeof(input);
    if (GetRawInputData((HRAWINPUT)l, RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1) return;
    if (input.header.dwType != RIM_TYPEMOUSE || (input.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) return;
    if (!g.held) return;
    g.look_x += (float)input.data.mouse.lLastX;
    g.look_y += (float)input.data.mouse.lLastY;
}

static LRESULT CALLBACK handle(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_CLOSE: g.closed = 1; return 0;
    case WM_KEYDOWN: key(w, l, 1); return 0;
    case WM_KEYUP: key(w, l, 0); return 0;
    case WM_CHAR:
        if (w == 8 || (w >= 32 && w <= 126)) {
            uint32_t repeats = LOWORD(l);
            while (repeats-- && g.text_count < sizeof(g.text)) g.text[g.text_count++] = (uint8_t)w;
        }
        return 0;
    case WM_SYSKEYDOWN: key(w, l, 1); break;
    case WM_SYSKEYUP: key(w, l, 0); break;
    case WM_INPUT: motion(l); break;
    case WM_KILLFOCUS:
        hold(0);
        memset(g.keys, 0, sizeof(g.keys));
        g.text_count = 0;
        g.buttons = 0;
        return 0;
    case WM_LBUTTONDOWN: button(hwnd, 1, 1); return 0;
    case WM_LBUTTONUP: button(hwnd, 1, 0); return 0;
    case WM_RBUTTONDOWN: button(hwnd, 2, 1); return 0;
    case WM_RBUTTONUP: button(hwnd, 2, 0); return 0;
    case WM_MBUTTONDOWN: button(hwnd, 4, 1); return 0;
    case WM_MBUTTONUP: button(hwnd, 4, 0); return 0;
    case WM_MOUSEMOVE:
        g.mouse_x = (float)GET_X_LPARAM(l);
        g.mouse_y = (float)GET_Y_LPARAM(l);
        return 0;
    case WM_MOUSEWHEEL:
        g.wheel += (float)GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA;
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: ValidateRect(hwnd, NULL); return 0;
    }
    return DefWindowProcW(hwnd, message, w, l);
}

uint64_t skull_win_open(const uint8_t *title, size_t len, uint32_t width, uint32_t height) {
    if (g.hwnd) return 0;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW window_class = {0};
    window_class.lpfnWndProc = handle;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursor(NULL, IDC_ARROW);
    window_class.lpszClassName = L"skull";
    RegisterClassW(&window_class);

    wchar_t name[256];
    int chars = MultiByteToWideChar(CP_UTF8, 0, (const char *)title, (int)len, name, 255);
    name[chars] = 0;

    UINT dpi = GetDpiForSystem();
    RECT area = {0, 0, (LONG)MulDiv((int)width, dpi, 96), (LONG)MulDiv((int)height, dpi, 96)};
    AdjustWindowRectExForDpi(&area, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    g.hwnd = CreateWindowExW(0, L"skull", name, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                             area.right - area.left, area.bottom - area.top, NULL, NULL, instance, NULL);
    if (!g.hwnd) return 0;
    BOOL dark = TRUE;
    DwmSetWindowAttribute(g.hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
    g.closed = 0;
    /* Mouse motion as the device reports it, unaffected by the pointer stopping at an edge. */
    RAWINPUTDEVICE mouse = {0x01, 0x02, 0, g.hwnd};
    RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
    ShowWindow(g.hwnd, SW_SHOWDEFAULT);
    return (uint64_t)(uintptr_t)g.hwnd;
}

static float stick(SHORT value) {
    float v = value / 32767.0f;
    if (v > -0.2f && v < 0.2f) return 0.0f;
    return v < -1.0f ? -1.0f : (v - (v > 0 ? 0.2f : -0.2f)) / 0.8f;
}

static void read_pad(State *state) {
    XINPUT_STATE pad;
    DWORD now = GetTickCount();
    if (g.pad_retry && now < g.pad_retry) return;
    if (!g.pad_state) {
        /* Loaded by name, so a system without XInput still starts. */
        HMODULE library = LoadLibraryW(L"xinput1_4.dll");
        if (library) g.pad_state = (void *)GetProcAddress(library, "XInputGetState");
    }
    if (!g.pad_state || g.pad_state(0, &pad) != ERROR_SUCCESS) {
        /* Asking for a missing pad is slow, so only look again after a while. */
        g.pad_retry = now + 1000;
        return;
    }
    g.pad_retry = 0;
    state->pad = 1;
    state->pad_buttons = pad.Gamepad.wButtons;
    state->left_x = stick(pad.Gamepad.sThumbLX);
    state->left_y = stick(pad.Gamepad.sThumbLY);
    state->right_x = stick(pad.Gamepad.sThumbRX);
    state->right_y = stick(pad.Gamepad.sThumbRY);
    state->left_trigger = pad.Gamepad.bLeftTrigger / 255.0f;
    state->right_trigger = pad.Gamepad.bRightTrigger / 255.0f;
}

void skull_win_poll(uint64_t handle_value, State *state, uint8_t *keys, size_t key_count) {
    memset(state, 0, sizeof(*state));
    if (!g.hwnd || handle_value != (uint64_t)(uintptr_t)g.hwnd) return;

    for (int i = 0; i < 256; i++) g.keys[i] &= HELD;
    g.text_count = 0;
    g.tapped = 0;
    g.wheel = 0;
    g.look_x = g.look_y = 0;
    MSG message;
    while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    hold(g.capture && GetFocus() == g.hwnd && !IsIconic(g.hwnd));

    RECT area = {0};
    GetClientRect(g.hwnd, &area);
    state->open = !g.closed;
    state->width = IsIconic(g.hwnd) ? 0 : (uint32_t)area.right;
    state->height = IsIconic(g.hwnd) ? 0 : (uint32_t)area.bottom;
    state->scale = GetDpiForWindow(g.hwnd) / 96.0f;
    state->buttons = g.buttons | g.tapped;
    state->mouse_x = g.mouse_x;
    state->mouse_y = g.mouse_y;
    state->wheel = g.wheel;
    state->look_x = g.look_x;
    state->look_y = g.look_y;
    state->text_count = g.text_count;
    memcpy(state->text, g.text, g.text_count);
    read_pad(state);
    memcpy(keys, g.keys, key_count < 256 ? key_count : 256);
}

void skull_win_capture(uint64_t handle_value, uint32_t on) {
    if (g.hwnd && handle_value == (uint64_t)(uintptr_t)g.hwnd) g.capture = on != 0;
}

void skull_win_fullscreen(uint64_t handle_value, uint32_t on) {
    if (!g.hwnd || handle_value != (uint64_t)(uintptr_t)g.hwnd || g.full == (on != 0)) return;
    g.full = on != 0;
    LONG style = GetWindowLongW(g.hwnd, GWL_STYLE);
    if (g.full) {
        MONITORINFO screen = {sizeof(screen)};
        g.place.length = sizeof(g.place);
        GetWindowPlacement(g.hwnd, &g.place);
        GetMonitorInfoW(MonitorFromWindow(g.hwnd, MONITOR_DEFAULTTOPRIMARY), &screen);
        SetWindowLongW(g.hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(g.hwnd, HWND_TOP, screen.rcMonitor.left, screen.rcMonitor.top,
                     screen.rcMonitor.right - screen.rcMonitor.left,
                     screen.rcMonitor.bottom - screen.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        SetWindowLongW(g.hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g.hwnd, &g.place);
        SetWindowPos(g.hwnd, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    /* A held pointer is fenced in again, by the new edges. */
    hold(0);
}

void skull_win_close(uint64_t handle_value) {
    if (g.hwnd && handle_value == (uint64_t)(uintptr_t)g.hwnd) {
        g.capture = 0;
        hold(0);
        DestroyWindow(g.hwnd);
        g.hwnd = NULL;
        g.full = 0;
    }
}
