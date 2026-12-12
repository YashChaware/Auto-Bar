#include <windows.h>
#include <shellapi.h>
#include <dwmapi.h>

#define WM_TRAYICON (WM_APP + 1)
#define ID_TOGGLE_ACTIVE 1001
#define ID_POPUP_ON 1002
#define ID_POPUP_OFF 1003
#define ID_POPUP_AUTO 1004
#define ID_DESKTOP_KEEP_UP 1005
#define ID_RUN_AT_STARTUP 1006
#define ID_QUIT 1007
#define ID_TIMER_CHECK 9001
#define TIMER_INTERVAL_MS 100    // Polling interval in milliseconds
#define HOVER_REVEAL_TICKS 10    // 10 * 100ms = 1 second temporary reveal
#define EDGE_TRIGGER_PX 3        // Screen-edge hover strip width in pixels

// Global Settings
bool g_isActive = true;
int g_popupSetting = 2; // 0 = Off, 1 = On, 2 = Auto
bool g_keepTaskbarOnDesktop = true; 
bool g_isCurrentlyHidden = false;
bool g_isStateInitialized = false;
int g_tempShowTicks = 0; // Countdown timer for temporary reveals
bool g_isTrayMenuOpen = false; // Tracks AutoBar's own tray popup menu
LONG g_cachedTrayThickness[4] = { 0, 0, 0, 0 }; // Cached taskbar size per edge (ABE_LEFT..ABE_BOTTOM)

HWINEVENTHOOK g_hHookForeground = NULL;
HWINEVENTHOOK g_hHookMinimize = NULL;
HWINEVENTHOOK g_hHookDestroy = NULL;
NOTIFYICONDATA nid = {};
HWND g_hwndApp = NULL;

// --- REGISTRY SETTINGS & STARTUP MANAGEMENT ---

void LoadSettings() {
    HKEY hKey;
    if (RegOpenKeyEx(HKEY_CURRENT_USER, "Software\\AutoBar", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD val = 0, size = sizeof(DWORD);
        if (RegQueryValueEx(hKey, "IsActive", NULL, NULL, (LPBYTE)&val, &size) == ERROR_SUCCESS) g_isActive = (val != 0);
        if (RegQueryValueEx(hKey, "PopupSetting", NULL, NULL, (LPBYTE)&val, &size) == ERROR_SUCCESS) g_popupSetting = (int)val;
        if (RegQueryValueEx(hKey, "KeepTaskbarOnDesktop", NULL, NULL, (LPBYTE)&val, &size) == ERROR_SUCCESS) g_keepTaskbarOnDesktop = (val != 0);
        RegCloseKey(hKey);
    }
}

void SaveSettings() {
    HKEY hKey;
    if (RegCreateKeyEx(HKEY_CURRENT_USER, "Software\\AutoBar", 0, NULL, 0, KEY_WRITE, NULL, &hKey, NULL) == ERROR_SUCCESS) {
        DWORD val;
        val = g_isActive ? 1 : 0;
        RegSetValueEx(hKey, "IsActive", 0, REG_DWORD, (LPBYTE)&val, sizeof(DWORD));
        val = (DWORD)g_popupSetting;
        RegSetValueEx(hKey, "PopupSetting", 0, REG_DWORD, (LPBYTE)&val, sizeof(DWORD));
        val = g_keepTaskbarOnDesktop ? 1 : 0;
        RegSetValueEx(hKey, "KeepTaskbarOnDesktop", 0, REG_DWORD, (LPBYTE)&val, sizeof(DWORD));
        RegCloseKey(hKey);
    }
}

bool IsStartupEnabled() {
    HKEY hKey;
    bool enabled = false;
    const char* subKey = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    if (RegOpenKeyEx(HKEY_CURRENT_USER, subKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char path[MAX_PATH];
        DWORD pathLen = sizeof(path);
        if (RegQueryValueEx(hKey, "AutoBar", NULL, NULL, (LPBYTE)&path, &pathLen) == ERROR_SUCCESS) {
            enabled = true;
        }
        RegCloseKey(hKey);
    }
    return enabled;
}

void SetStartupEnabled(bool enable) {
    HKEY hKey;
    const char* subKey = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    // Fixed: 5 parameters only (removed the extra NULL)
    if (RegOpenKeyEx(HKEY_CURRENT_USER, subKey, 0, KEY_WRITE, &hKey) == ERROR_SUCCESS) {
        if (enable) {
            char exePath[MAX_PATH];
            GetModuleFileName(NULL, exePath, MAX_PATH);
            RegSetValueEx(hKey, "AutoBar", 0, REG_SZ, (LPBYTE)exePath, (DWORD)(strlen(exePath) + 1));
        } else {
            RegDeleteValue(hKey, "AutoBar");
        }
        RegCloseKey(hKey);
    }
}

void CheckAndPromptStartup() {
    HKEY hKey;
    const char* subKey = "Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    const char* valueName = "AutoBar";

    if (RegOpenKeyEx(HKEY_CURRENT_USER, subKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        char path[MAX_PATH];
        DWORD pathLen = sizeof(path);
        LONG res = RegQueryValueEx(hKey, valueName, NULL, NULL, (LPBYTE)path, &pathLen);
        RegCloseKey(hKey);
        if (res == ERROR_SUCCESS) return;
    }

    int msgBoxID = MessageBox(NULL, 
        "Would you like AutoBar to run automatically when Windows starts?", 
        "AutoBar Startup Setup", 
        MB_ICONQUESTION | MB_YESNO);

    if (msgBoxID == IDYES) {
        SetStartupEnabled(true);
    }
}

// Programmatically create an embedded system tray icon (GDI-based)
HICON CreateEmbeddedIcon() {
    int cx = GetSystemMetrics(SM_CXSMICON);
    int cy = GetSystemMetrics(SM_CYSMICON);

    HDC hdcScreen = GetDC(NULL);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hBmp = CreateCompatibleBitmap(hdcScreen, cx, cy);
    HBITMAP hOldBmp = (HBITMAP)SelectObject(hdcMem, hBmp);

    HBRUSH hBrush = CreateSolidBrush(RGB(30, 144, 255)); // Dodger Blue
    RECT rc = { 0, 0, cx, cy };
    FillRect(hdcMem, &rc, hBrush);
    DeleteObject(hBrush);

    HBRUSH hBarBrush = CreateSolidBrush(RGB(255, 255, 255));
    RECT rcBar = { 2, cy - 6, cx - 2, cy - 2 };
    FillRect(hdcMem, &rcBar, hBarBrush);
    DeleteObject(hBarBrush);

    SelectObject(hdcMem, hOldBmp);
    DeleteDC(hdcMem);
    ReleaseDC(NULL, hdcScreen);

    ICONINFO ii = {};
    ii.fIcon = TRUE;
    ii.hbmColor = hBmp;
    ii.hbmMask = hBmp;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hBmp);
    return hIcon;
}

// --- SHELL MENU, FLYOUT & WINDOW HELPERS ---

// Ignore hidden or DWM-cloaked background shell windows
bool IsWindowVisibleAndUncloaked(HWND hwnd) {
    if (!hwnd || !IsWindowVisible(hwnd)) return false;
    BOOL isCloaked = FALSE;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &isCloaked, sizeof(isCloaked))) && isCloaked) {
        return false;
    }
    return true;
}

bool IsClassInList(const char* className, const char* const* list, int count) {
    for (int i = 0; i < count; i++) {
        if (strcmp(className, list[i]) == 0) return true;
    }
    return false;
}

// --- TASKBAR EDGE DETECTION & WORK AREA SYNC ---

// Determine which monitor edge (Top/Bottom/Left/Right) a taskbar is docked to
UINT GetTaskbarEdge(HWND hwndTray, RECT* outMonitorRect = NULL) {
    RECT rcTray = {};
    GetWindowRect(hwndTray, &rcTray);

    HMONITOR hMon = MonitorFromWindow(hwndTray, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(MONITORINFO) };
    if (GetMonitorInfo(hMon, &mi)) {
        if (outMonitorRect) *outMonitorRect = mi.rcMonitor;

        // Compare taskbar rect against monitor center to support all 4 edges
        LONG width = rcTray.right - rcTray.left;
        LONG height = rcTray.bottom - rcTray.top;
        if (width > 0 && height > 0) {
            LONG trayCenterX = (rcTray.left + rcTray.right) / 2;
            LONG trayCenterY = (rcTray.top + rcTray.bottom) / 2;
            LONG monCenterX = (mi.rcMonitor.left + mi.rcMonitor.right) / 2;
            LONG monCenterY = (mi.rcMonitor.top + mi.rcMonitor.bottom) / 2;

            if (width >= height) {
                return (trayCenterY < monCenterY) ? ABE_TOP : ABE_BOTTOM;
            } else {
                return (trayCenterX < monCenterX) ? ABE_LEFT : ABE_RIGHT;
            }
        }
    }

    // Fallback to shell appbar query if taskbar rect is unavailable
    APPBARDATA abd = { sizeof(APPBARDATA) };
    abd.hWnd = hwndTray;
    if (SHAppBarMessage(ABM_GETTASKBARPOS, &abd)) {
        return abd.uEdge;
    }
    return ABE_BOTTOM;
}

// Check if cursor lies within the trigger strip along the taskbar's monitor edge
bool IsPointAtMonitorEdge(POINT pt, const RECT& rcMon, UINT edge) {
    if (!PtInRect(&rcMon, pt)) return false;
    switch (edge) {
        case ABE_LEFT:   return pt.x <= rcMon.left + EDGE_TRIGGER_PX - 1;
        case ABE_TOP:    return pt.y <= rcMon.top + EDGE_TRIGGER_PX - 1;
        case ABE_RIGHT:  return pt.x >= rcMon.right - EDGE_TRIGGER_PX;
        case ABE_BOTTOM: return pt.y >= rcMon.bottom - EDGE_TRIGGER_PX;
    }
    return false;
}

// Check if cursor is hovering the active edge of any primary or secondary taskbar
bool IsCursorAtAnyTaskbarEdge() {
    POINT pt;
    if (!GetCursorPos(&pt)) return false;

    HWND hwndMain = FindWindow("Shell_TrayWnd", NULL);
    if (hwndMain) {
        RECT rcMon = {};
        UINT edge = GetTaskbarEdge(hwndMain, &rcMon);
        if (IsPointAtMonitorEdge(pt, rcMon, edge)) return true;
    }

    HWND hwndSec = NULL;
    while ((hwndSec = FindWindowEx(NULL, hwndSec, "Shell_SecondaryTrayWnd", NULL)) != NULL) {
        RECT rcMon = {};
        UINT edge = GetTaskbarEdge(hwndSec, &rcMon);
        if (IsPointAtMonitorEdge(pt, rcMon, edge)) return true;
    }
    return false;
}

// Keep revealed taskbar open while the cursor remains inside it
bool IsCursorOverAnyTaskbar() {
    POINT pt;
    if (!GetCursorPos(&pt)) return false;

    HWND hwndMain = FindWindow("Shell_TrayWnd", NULL);
    if (hwndMain && IsWindowVisible(hwndMain)) {
        RECT rc = {};
        if (GetWindowRect(hwndMain, &rc) && PtInRect(&rc, pt)) return true;
    }

    HWND hwndSec = NULL;
    while ((hwndSec = FindWindowEx(NULL, hwndSec, "Shell_SecondaryTrayWnd", NULL)) != NULL) {
        if (IsWindowVisible(hwndSec)) {
            RECT rc = {};
            if (GetWindowRect(hwndSec, &rc) && PtInRect(&rc, pt)) return true;
        }
    }
    return false;
}

// Cache visible taskbar thickness before hiding so work area can be restored cleanly
void CacheTaskbarThickness(HWND hwndTray) {
    if (!hwndTray) return;

    RECT rcMon = {};
    UINT edge = GetTaskbarEdge(hwndTray, &rcMon);
    if (edge > ABE_BOTTOM) return;

    RECT rcTray = {};
    if (!GetWindowRect(hwndTray, &rcTray)) return;

    LONG thickness = (edge == ABE_LEFT || edge == ABE_RIGHT)
        ? (rcTray.right - rcTray.left)
        : (rcTray.bottom - rcTray.top);
    LONG maxReasonable = ((edge == ABE_LEFT || edge == ABE_RIGHT)
        ? (rcMon.right - rcMon.left)
        : (rcMon.bottom - rcMon.top)) / 2;

    if (thickness > 12 && thickness < maxReasonable) {
        g_cachedTrayThickness[edge] = thickness;
    }
}

// Ensure monitor work area releases/reserves taskbar space for non-bottom positions
void SyncWorkAreaForTaskbar(HWND hwndTray, bool showTaskbar) {
    if (!hwndTray) return;

    HMONITOR hMon = MonitorFromWindow(hwndTray, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(MONITORINFO) };
    if (!GetMonitorInfo(hMon, &mi)) return;

    if (!showTaskbar) {
        // Expand work area to full monitor if Explorer did not release it (e.g. Top/Left/Right)
        if (!EqualRect(&mi.rcWork, &mi.rcMonitor)) {
            RECT rcFull = mi.rcMonitor;
            SystemParametersInfo(SPI_SETWORKAREA, 0, &rcFull, SPIF_SENDCHANGE);
        }
        return;
    }

    // Restore reserved taskbar work area when showing if Explorer left it full-screen
    if (EqualRect(&mi.rcWork, &mi.rcMonitor)) {
        UINT edge = GetTaskbarEdge(hwndTray, NULL);
        if (edge > ABE_BOTTOM) return;

        RECT rcTray = {};
        GetWindowRect(hwndTray, &rcTray);

        LONG thickness = (edge == ABE_LEFT || edge == ABE_RIGHT)
            ? (rcTray.right - rcTray.left)
            : (rcTray.bottom - rcTray.top);
        LONG maxReasonable = ((edge == ABE_LEFT || edge == ABE_RIGHT)
            ? (mi.rcMonitor.right - mi.rcMonitor.left)
            : (mi.rcMonitor.bottom - mi.rcMonitor.top)) / 2;

        if (thickness <= 12 || thickness >= maxReasonable) {
            thickness = g_cachedTrayThickness[edge];
        }
        if (thickness <= 12 || thickness >= maxReasonable) return;

        RECT rcWork = mi.rcMonitor;
        if (edge == ABE_TOP)         rcWork.top += thickness;
        else if (edge == ABE_BOTTOM) rcWork.bottom -= thickness;
        else if (edge == ABE_LEFT)   rcWork.left += thickness;
        else if (edge == ABE_RIGHT)  rcWork.right -= thickness;

        SystemParametersInfo(SPI_SETWORKAREA, 0, &rcWork, SPIF_SENDCHANGE);
    }
}

// Resize already-maximized windows whose visible frame does not match the monitor work area
BOOL CALLBACK RefreshMaximizedWindowsProc(HWND hwnd, LPARAM lParam) {
    if (!IsWindowVisibleAndUncloaked(hwnd) || IsIconic(hwnd) || !IsZoomed(hwnd)) {
        return TRUE;
    }

    char className[256] = {};
    GetClassName(hwnd, className, sizeof(className));
    static const char* const ignoredClasses[] = {
        "Shell_TrayWnd",
        "Shell_SecondaryTrayWnd",
        "TaskbarHiderTrayApp",
        "Progman",
        "WorkerW",
        "Windows.UI.Core.CoreWindow"
    };
    if (IsClassInList(className, ignoredClasses, sizeof(ignoredClasses) / sizeof(ignoredClasses[0]))) {
        return TRUE;
    }

    HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(MONITORINFO) };
    if (!GetMonitorInfo(hMon, &mi)) return TRUE;

    RECT rcWin = {};
    if (!GetWindowRect(hwnd, &rcWin)) return TRUE;

    // Compare visible DWM frame against rcWork so invisible resize borders are preserved
    RECT rcVisible = rcWin;
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rcVisible, sizeof(rcVisible)))) {
        rcVisible = rcWin;
    }
    if (EqualRect(&rcVisible, &mi.rcWork)) return TRUE;

    LONG padLeft   = rcVisible.left   - rcWin.left;
    LONG padTop    = rcVisible.top    - rcWin.top;
    LONG padRight  = rcWin.right  - rcVisible.right;
    LONG padBottom = rcWin.bottom - rcVisible.bottom;

    if (padLeft < 0 || padLeft > 32)     padLeft = 0;
    if (padTop < 0 || padTop > 32)       padTop = 0;
    if (padRight < 0 || padRight > 32)   padRight = 0;
    if (padBottom < 0 || padBottom > 32) padBottom = 0;

    LONG newLeft   = mi.rcWork.left   - padLeft;
    LONG newTop    = mi.rcWork.top    - padTop;
    LONG newRight  = mi.rcWork.right  + padRight;
    LONG newBottom = mi.rcWork.bottom + padBottom;

    SetWindowPos(hwnd, NULL, newLeft, newTop, newRight - newLeft, newBottom - newTop,
                 SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    return TRUE;
}

void RefreshMaximizedWindows() {
    EnumWindows(RefreshMaximizedWindowsProc, 0);
}

void ApplyTaskbarState(bool showTaskbar, bool force = false) {
    if (!g_isActive) {
        showTaskbar = true;
    }

    // Skip redundant shell calls when taskbar is already in the desired state
    bool wantHidden = !showTaskbar;
    if (!force && g_isStateInitialized && g_isCurrentlyHidden == wantHidden) {
        return;
    }

    APPBARDATA abd = { sizeof(APPBARDATA) };
    HWND trayMain = FindWindow("Shell_TrayWnd", NULL);
    abd.hWnd = trayMain;

    if (showTaskbar) {
        abd.lParam = ABS_ALWAYSONTOP;
        SHAppBarMessage(ABM_SETSTATE, &abd);

        // Show without stealing focus from active apps or Start Menu
        if (trayMain) {
            ShowWindow(trayMain, SW_SHOW);
            SetWindowPos(trayMain, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            SyncWorkAreaForTaskbar(trayMain, true);
        }

        // Apply to all secondary monitor taskbars
        HWND traySec = NULL;
        while ((traySec = FindWindowEx(NULL, traySec, "Shell_SecondaryTrayWnd", NULL)) != NULL) {
            ShowWindow(traySec, SW_SHOW);
            SetWindowPos(traySec, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
            SyncWorkAreaForTaskbar(traySec, true);
        }
        g_isCurrentlyHidden = false;
    } else {
        // Cache visible taskbar thickness before Explorer collapses it
        if (trayMain) CacheTaskbarThickness(trayMain);
        HWND traySecCache = NULL;
        while ((traySecCache = FindWindowEx(NULL, traySecCache, "Shell_SecondaryTrayWnd", NULL)) != NULL) {
            CacheTaskbarThickness(traySecCache);
        }

        abd.lParam = ABS_AUTOHIDE;
        SHAppBarMessage(ABM_SETSTATE, &abd);

        if (trayMain) {
            ShowWindow(trayMain, SW_HIDE);
            SyncWorkAreaForTaskbar(trayMain, false);
        }

        HWND traySec = NULL;
        while ((traySec = FindWindowEx(NULL, traySec, "Shell_SecondaryTrayWnd", NULL)) != NULL) {
            ShowWindow(traySec, SW_HIDE);
            SyncWorkAreaForTaskbar(traySec, false);
        }
        g_isCurrentlyHidden = true;
    }

    // Ensure maximized windows snap to the updated monitor work area
    RefreshMaximizedWindows();
    g_isStateInitialized = true;
}

// --- SHELL MENU, FLYOUT & WINDOW DETECTION ---

// Detect Start Menu, System Tray overflow (Win10/Win11), flyouts, and context menus
bool IsShellMenuOrFlyoutOpen() {
    if (g_isTrayMenuOpen) return true;

    // Explicit check for Win10 and Win11 system tray overflow popups
    if (IsWindowVisibleAndUncloaked(FindWindow("NotifyIconOverflowWindow", NULL)) ||
        IsWindowVisibleAndUncloaked(FindWindow("TopLevelWindowForOverflowXamlIsland", NULL))) {
        return true;
    }

    HWND hwnd = GetForegroundWindow();
    if (!hwnd) return true; // Treat brief null-foreground transitions as active shell interaction

    char className[256] = {};
    GetClassName(hwnd, className, sizeof(className));

    static const char* const shellPopupClasses[] = {
        "Shell_TrayWnd",
        "Shell_SecondaryTrayWnd",
        "Windows.UI.Core.CoreWindow",
        "Xaml_WindowedPopupClass",
        "XamlExplorerHostIslandWindow",
        "NotifyIconOverflowWindow",
        "TopLevelWindowForOverflowXamlIsland",
        "TaskListThumbnailWnd",
        "DV2ControlHost",
        "TaskbarHiderTrayApp"
    };
    if (IsClassInList(className, shellPopupClasses, sizeof(shellPopupClasses) / sizeof(shellPopupClasses[0]))) {
        return true;
    }

    // Keep taskbar visible for #32768 context menus opened from taskbar or tray
    if (strcmp(className, "#32768") == 0) {
        if (!g_isCurrentlyHidden) return true;
        POINT pt;
        if (GetCursorPos(&pt)) {
            HWND hwndUnder = WindowFromPoint(pt);
            if (hwndUnder) {
                char underClass[256] = {};
                GetClassName(hwndUnder, underClass, sizeof(underClass));
                if (IsClassInList(underClass, shellPopupClasses, sizeof(shellPopupClasses) / sizeof(shellPopupClasses[0])) ||
                    strcmp(underClass, "#32768") == 0) {
                    return true;
                }
            }
        }
    }

    return false;
}

// Detect desktop shell focus (Progman / WorkerW / desktop context menu)
bool IsDesktopFocused() {
    HWND hwnd = GetForegroundWindow();
    if (!hwnd) return false;

    char className[256] = {};
    GetClassName(hwnd, className, sizeof(className));

    if (strcmp(className, "Progman") == 0 || strcmp(className, "WorkerW") == 0) {
        return true;
    }

    if (strcmp(className, "#32768") == 0) {
        POINT pt;
        if (GetCursorPos(&pt)) {
            HWND hwndUnder = WindowFromPoint(pt);
            if (hwndUnder) {
                char underClass[256] = {};
                GetClassName(hwndUnder, underClass, sizeof(underClass));
                if (strcmp(underClass, "Progman") == 0 ||
                    strcmp(underClass, "WorkerW") == 0 ||
                    strcmp(underClass, "SysListView32") == 0) {
                    return true;
                }
            }
        }
    }
    return false;
}

struct EnumWindowData {
    bool hasMaxOrFullscreen = false;
};

BOOL CALLBACK CheckOpenWindowsProc(HWND hwnd, LPARAM lParam) {
    EnumWindowData* data = (EnumWindowData*)lParam;

    if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;

    BOOL isCloaked = FALSE;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &isCloaked, sizeof(isCloaked))) && isCloaked) {
        return TRUE;
    }

    char className[256];
    GetClassName(hwnd, className, sizeof(className));

    if (strcmp(className, "Shell_TrayWnd") == 0 || 
        strcmp(className, "Shell_SecondaryTrayWnd") == 0 || 
        strcmp(className, "TaskbarHiderTrayApp") == 0 ||
        strcmp(className, "Progman") == 0 || 
        strcmp(className, "WorkerW") == 0 ||
        strcmp(className, "Windows.UI.Core.CoreWindow") == 0) {
        return TRUE;
    }

    if (IsZoomed(hwnd)) {
        data->hasMaxOrFullscreen = true;
        return FALSE;
    }

    RECT rcWindow;
    if (GetWindowRect(hwnd, &rcWindow)) {
        HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi = { sizeof(MONITORINFO) };
        if (GetMonitorInfo(hMon, &mi)) {
            if (rcWindow.left <= mi.rcMonitor.left && rcWindow.top <= mi.rcMonitor.top &&
                rcWindow.right >= mi.rcMonitor.right && rcWindow.bottom >= mi.rcMonitor.bottom) {
                data->hasMaxOrFullscreen = true;
                return FALSE;
            }
        }
    }

    return TRUE;
}

void CheckAndToggleTaskbar(bool fromTimer = false) {
    // Disabled or Popup = On: always keep taskbar visible
    if (!g_isActive || g_popupSetting == 1) {
        g_tempShowTicks = 0;
        ApplyTaskbarState(true);
        return;
    }

    // Start Menu, System Tray, or shell flyout open: stay visible until closed
    if (IsShellMenuOrFlyoutOpen()) {
        g_tempShowTicks = 0;
        ApplyTaskbarState(true);
        return;
    }

    // Desktop focused with Keep Taskbar on Desktop enabled
    if (g_keepTaskbarOnDesktop && IsDesktopFocused()) {
        g_tempShowTicks = 0;
        ApplyTaskbarState(true);
        return;
    }

    // Reveal hidden taskbar when mouse hovers at its docked screen edge
    if (g_isCurrentlyHidden && IsCursorAtAnyTaskbarEdge()) {
        g_tempShowTicks = HOVER_REVEAL_TICKS;
        ApplyTaskbarState(true);
        return;
    }

    // Refresh countdown while cursor stays on taskbar; only tick down on timer
    if (g_tempShowTicks > 0) {
        if (IsCursorOverAnyTaskbar() || IsCursorAtAnyTaskbarEdge()) {
            g_tempShowTicks = HOVER_REVEAL_TICKS;
            ApplyTaskbarState(true);
            return;
        }
        if (fromTimer) {
            g_tempShowTicks--;
        }
        if (g_tempShowTicks > 0) {
            return;
        }
    }

    // Popup = Off: keep hidden unless hovered or in a shell menu
    if (g_popupSetting == 0) {
        ApplyTaskbarState(false);
        return;
    }

    // Popup = Auto: hide if any visible window is maximized or fullscreen
    EnumWindowData winData = {};
    EnumWindows(CheckOpenWindowsProc, (LPARAM)&winData);
    ApplyTaskbarState(!winData.hasMaxOrFullscreen);
}

void CALLBACK WinEventProc(HWINEVENTHOOK hWinEventHook, DWORD event, HWND hwnd, 
                           LONG idObject, LONG idChild, DWORD dwEventThread, DWORD dwmsEventTime) {
    if (idObject == OBJID_WINDOW && idChild == CHILDID_SELF) {
        CheckAndToggleTaskbar(false);
    }
}

void HookEvents() {
    if (!g_hHookForeground) g_hHookForeground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    if (!g_hHookMinimize)  g_hHookMinimize  = SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
    if (!g_hHookDestroy)   g_hHookDestroy   = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_DESTROY, NULL, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);
}

void UnhookEvents() {
    if (g_hHookForeground) { UnhookWinEvent(g_hHookForeground); g_hHookForeground = NULL; }
    if (g_hHookMinimize)  { UnhookWinEvent(g_hHookMinimize);  g_hHookMinimize = NULL; }
    if (g_hHookDestroy)   { UnhookWinEvent(g_hHookDestroy);   g_hHookDestroy = NULL; }
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_CREATE:
            SetTimer(hwnd, ID_TIMER_CHECK, TIMER_INTERVAL_MS, NULL);
            return 0;

        case WM_TIMER:
            if (wParam == ID_TIMER_CHECK) {
                CheckAndToggleTaskbar(true);
            }
            return 0;

        case WM_TRAYICON:
            if (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP) {
                POINT pt;
                GetCursorPos(&pt);
                HMENU hMenu = CreatePopupMenu();
                
                AppendMenu(hMenu, MF_STRING | (g_isActive ? MF_CHECKED : 0), ID_TOGGLE_ACTIVE, "Auto-Hide on Maximize");
                AppendMenu(hMenu, MF_STRING | (g_keepTaskbarOnDesktop ? MF_CHECKED : 0), ID_DESKTOP_KEEP_UP, "Keep Taskbar on Desktop");
                AppendMenu(hMenu, MF_STRING | (IsStartupEnabled() ? MF_CHECKED : 0), ID_RUN_AT_STARTUP, "Run at Startup");

                HMENU hSubMenu = CreatePopupMenu();
                AppendMenu(hSubMenu, MF_STRING | (g_popupSetting == 1 ? MF_CHECKED : 0), ID_POPUP_ON, "On");
                AppendMenu(hSubMenu, MF_STRING | (g_popupSetting == 0 ? MF_CHECKED : 0), ID_POPUP_OFF, "Off");
                AppendMenu(hSubMenu, MF_STRING | (g_popupSetting == 2 ? MF_CHECKED : 0), ID_POPUP_AUTO, "Auto");

                AppendMenu(hMenu, MF_POPUP, (UINT_PTR)hSubMenu, "Popup Settings");

                AppendMenu(hMenu, MF_SEPARATOR, 0, NULL);
                AppendMenu(hMenu, MF_STRING, ID_QUIT, "Quit");

                // Track AutoBar's own tray menu so WM_TIMER keeps the taskbar visible
                SetForegroundWindow(hwnd); 
                g_isTrayMenuOpen = true;
                int cmd = TrackPopupMenu(hMenu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, NULL);
                g_isTrayMenuOpen = false;
                DestroyMenu(hMenu);

                if (cmd == ID_TOGGLE_ACTIVE) {
                    g_isActive = !g_isActive;
                    SaveSettings();
                    CheckAndToggleTaskbar();
                } else if (cmd == ID_DESKTOP_KEEP_UP) {
                    g_keepTaskbarOnDesktop = !g_keepTaskbarOnDesktop;
                    SaveSettings();
                    CheckAndToggleTaskbar();
                } else if (cmd == ID_RUN_AT_STARTUP) {
                    bool currentStartup = IsStartupEnabled();
                    SetStartupEnabled(!currentStartup);
                } else if (cmd == ID_POPUP_ON) {
                    g_popupSetting = 1;
                    SaveSettings();
                    CheckAndToggleTaskbar();
                } else if (cmd == ID_POPUP_OFF) {
                    g_popupSetting = 0;
                    SaveSettings();
                    CheckAndToggleTaskbar();
                } else if (cmd == ID_POPUP_AUTO) {
                    g_popupSetting = 2;
                    SaveSettings();
                    CheckAndToggleTaskbar();
                } else if (cmd == ID_QUIT) {
                    DestroyWindow(hwnd);
                }
            }
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd, ID_TIMER_CHECK);
            Shell_NotifyIcon(NIM_DELETE, &nid);
            UnhookEvents();
            ApplyTaskbarState(true, true); // Force restore taskbar on exit
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}

// Enable Per-Monitor V2 DPI awareness so monitor, cursor, and DWM rects match
void EnableDpiAwareness() {
    HMODULE hUser32 = GetModuleHandle("user32.dll");
    if (!hUser32) return;

    typedef BOOL(WINAPI* SetDpiCtxFn)(HANDLE);
    SetDpiCtxFn setDpiCtx = (SetDpiCtxFn)(void*)GetProcAddress(hUser32, "SetProcessDpiAwarenessContext");
    if (setDpiCtx && setDpiCtx((HANDLE)(LONG_PTR)-4)) { // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
        return;
    }

    typedef BOOL(WINAPI* SetDpiAwareFn)();
    SetDpiAwareFn setDpiAware = (SetDpiAwareFn)(void*)GetProcAddress(hUser32, "SetProcessDPIAware");
    if (setDpiAware) setDpiAware();
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    EnableDpiAwareness();
    LoadSettings(); // Load saved preferences from registry on startup
    CheckAndPromptStartup();

    const char CLASS_NAME[] = "TaskbarHiderTrayApp";
    WNDCLASS wc = { };
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    RegisterClass(&wc);

    g_hwndApp = CreateWindowEx(0, CLASS_NAME, "AutoBar", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, hInstance, NULL);

    nid.cbSize = sizeof(NOTIFYICONDATA);
    nid.hWnd = g_hwndApp;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = CreateEmbeddedIcon();
    strcpy(nid.szTip, "AutoBar - Taskbar Hider");
    Shell_NotifyIcon(NIM_ADD, &nid);

    HookEvents();
    CheckAndToggleTaskbar();

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    return 0;
}