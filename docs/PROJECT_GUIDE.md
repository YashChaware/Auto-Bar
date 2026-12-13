# AutoBar: A Beginner-Friendly Guide to the Windows C++ Project

## 1. What this project does

AutoBar is a Windows desktop application that controls whether the Windows taskbar is visible. It runs mainly in the background and appears as an icon in the notification area (the system tray).

The program:

1. Checks for maximized or fullscreen windows.
2. Hides or shows the taskbar across any monitor edge (`Top`, `Bottom`, `Left`, or `Right`) according to its settings.
3. Reveals a hidden taskbar temporarily on screen-edge hover and keeps it open for shell menus, tray overflows, and flyouts.
4. Watches for foreground-window, minimize, and destroy events alongside a 100 ms polling timer.
5. Saves settings in the Windows Registry.
6. Can add or remove itself from Windows startup.
7. Provides a tray-menu interface with `On`, `Off`, and `Auto` modes.

This is a native Win32 application written in C++, not a web application or a .NET application. It uses Windows APIs directly.

## 2. Files in the project

- `Autobar.cpp` — the complete application source code.
- `README.md` — a short project description, features, changelog, and build information.
- `docs/PROJECT_GUIDE.md` — this detailed beginner guide.

The executable produced by the compiler might be named `AutoBar.exe`.

## 3. Windows development terms you need first

### Handle

A handle is an opaque value that identifies a Windows resource. For example:

- `HWND` identifies a window.
- `HICON` identifies an icon.
- `HKEY` identifies an open registry key.
- `HDC` identifies a device context used for drawing.
- `HBRUSH` identifies a brush used to fill areas.
- `HBITMAP` identifies a bitmap image.
- `HWINEVENTHOOK` identifies a registered WinEvent hook.

You normally do not interpret the value yourself; you pass it back to Windows APIs.

### `NULL`

`NULL` means that a pointer or handle is empty or does not point to a resource. In modern C++ code, `nullptr` is usually clearer, but this project uses `NULL`, which is common in Win32 code.

### Window procedure

Every native window has a window procedure. It is a callback function that receives messages from Windows. This project registers `WindowProc` as the callback for its hidden application window.

### Messages

Windows communicates by sending messages such as:

- `WM_CREATE`: the window was created.
- `WM_TIMER`: a timer has elapsed.
- `WM_DESTROY`: the window is being destroyed.
- `WM_TRAYICON`: the application's tray icon was clicked.
- `WM_APP + 1`: a custom application-specific tray message.

### Message loop

`WinMain` executes:

```cpp
while (GetMessage(&msg, NULL, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessage(&msg);
}
```

This loop retrieves messages and dispatches them to the correct window procedure. Windows applications keep running by processing this loop.

### Registry

The Windows Registry is a hierarchical configuration database. The application stores settings below:

```text
HKEY_CURRENT_USER\Software\AutoBar
```

It also uses:

```text
HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run
```

for the Run-at-startup setting.

`HKEY_CURRENT_USER` means settings belong to the account that is currently logged in. They do not require administrator privileges.

## 4. Includes and build dependencies

```cpp
#include <windows.h>
#include <shellapi.h>
#include <dwmapi.h>
```

- `windows.h` — core Win32 types and APIs: windows, timers, menus, registry, system metrics, work-area updates (`SystemParametersInfo`), and message handling.
- `shellapi.h` — shell APIs such as `SHAppBarMessage`, system tray icons, and startup interactions.
- `dwmapi.h` — Desktop Window Manager APIs, including `DwmGetWindowAttribute` (`DWMWA_CLOAKED` and `DWMWA_EXTENDED_FRAME_BOUNDS`).

The executable may need these libraries:

```text
user32.lib
shell32.lib
advapi32.lib
dwmapi.lib
gdi32.lib
```

A MinGW build command from the project folder is:

```powershell
g++ Autobar.cpp -o AutoBar.exe -mwindows -lshell32 -luser32 -ladvapi32 -ldwmapi -lgdi32
```

## 5. Constants and identifiers

### `WM_TRAYICON`

```cpp
#define WM_TRAYICON (WM_APP + 1)
```

Creates a custom message for tray-icon events. `WM_APP` is reserved for application-defined messages, and adding 1 makes this application's tray message.

### Menu command identifiers

```cpp
#define ID_TOGGLE_ACTIVE 1001
#define ID_POPUP_ON 1002
#define ID_POPUP_OFF 1003
#define ID_POPUP_AUTO 1004
#define ID_DESKTOP_KEEP_UP 1005
#define ID_RUN_AT_STARTUP 1006
#define ID_QUIT 1007
```

Each menu item has a unique integer ID. When the user chooses a menu item, `TrackPopupMenu` returns this ID and `WindowProc` uses it to execute the action.

### Timer and hover constants

```cpp
#define ID_TIMER_CHECK 9001
#define TIMER_INTERVAL_MS 100
#define HOVER_REVEAL_TICKS 10
#define EDGE_TRIGGER_PX 3
```

- `ID_TIMER_CHECK` identifies the polling timer (separate from the menu IDs).
- `TIMER_INTERVAL_MS` sets the polling interval to `100 ms`.
- `HOVER_REVEAL_TICKS` sets the temporary hover reveal duration to `10` timer ticks (`10 * 100 ms = 1 second`).
- `EDGE_TRIGGER_PX` defines the `3`-pixel strip along a monitor's docked taskbar edge that triggers a hover reveal.

## 6. Global variables

The variables in this section belong to the whole program. They are declared outside functions and keep their values while the message loop is running.

### `g_isActive`

```cpp
bool g_isActive = true;
```

Controls whether AutoBar is enabled. When it is `false`, `CheckAndToggleTaskbar` and `ApplyTaskbarState` force the taskbar to remain visible.

### `g_popupSetting`

```cpp
int g_popupSetting = 2;
```

The source text defines the intended values as:

- `0` — Off: the taskbar should remain hidden in auto-hide mode.
- `1` — On: the taskbar should remain visible.
- `2` — Auto: the taskbar follows maximized/fullscreen window state.

The actual declaration is `int g_popupSetting = 2;`. It starts in Auto mode.

### `g_keepTaskbarOnDesktop`

```cpp
bool g_keepTaskbarOnDesktop = true;
```

If `true`, the taskbar remains visible whenever the desktop shell (`Progman` or `WorkerW`) or a shell desktop surface is in focus.

### `g_isCurrentlyHidden`

```cpp
bool g_isCurrentlyHidden = false;
```

A local cache of the taskbar state maintained by this program:

- `false` means the program has represented the taskbar as visible.
- `true` means the program has represented the taskbar as hidden.

It is used to avoid calling the taskbar APIs repeatedly and to support the timer logic.

### `g_isStateInitialized`

```cpp
bool g_isStateInitialized = false;
```

Marks whether `ApplyTaskbarState` has already established an initial state. Once `true`, `ApplyTaskbarState` uses it together with `g_isCurrentlyHidden` to skip redundant shell calls unless `force` is `true`.

### `g_tempShowTicks`

```cpp
int g_tempShowTicks = 0;
```

Stores the remaining temporary-reveal timer ticks. When the taskbar is hidden and the cursor hovers its docked monitor edge (`IsCursorAtAnyTaskbarEdge()`), `CheckAndToggleTaskbar` sets `g_tempShowTicks` to `HOVER_REVEAL_TICKS` (`10`), which keeps the taskbar visible for 1 second at the `100 ms` polling interval (`10 * 100 ms`).

While the cursor remains over any visible taskbar (`IsCursorOverAnyTaskbar()`) or its edge, `g_tempShowTicks` is refreshed back to `10`. Otherwise, each `WM_TIMER` tick (`fromTimer == true`) decrements it by `1` until it reaches `0`.

### `g_isTrayMenuOpen`

```cpp
bool g_isTrayMenuOpen = false;
```

Tracks whether AutoBar's own tray popup menu (`TrackPopupMenu`) is open. While `true`, `IsShellMenuOrFlyoutOpen()` returns `true` so the `100 ms` timer does not hide the taskbar underneath the user's menu.

### `g_cachedTrayThickness`

```cpp
LONG g_cachedTrayThickness[4] = { 0, 0, 0, 0 };
```

Caches the visible taskbar size (width for Left/Right, height for Top/Bottom) indexed by the Windows appbar edge constants `ABE_LEFT` (`0`), `ABE_TOP` (`1`), `ABE_RIGHT` (`2`), and `ABE_BOTTOM` (`3`). Because Explorer collapses a taskbar when hiding it, storing this thickness beforehand lets `SyncWorkAreaForTaskbar` restore the exact reserved monitor work area when showing it again.

### `g_hHookForeground`

```cpp
HWINEVENTHOOK g_hHookForeground = NULL;
```

Handle for the foreground-window WinEvent hook.

### `g_hHookMinimize`

```cpp
HWINEVENTHOOK g_hHookMinimize = NULL;
```

Handle for the hook that observes minimize/restore transitions.

### `g_hHookDestroy`

```cpp
HWINEVENTHOOK g_hHookDestroy = NULL;
```

Handle for the hook that observes window destruction.

### `nid`

```cpp
NOTIFYICONDATA nid = {};
```

Stores the configuration for the system tray icon. It contains fields such as the owning window, icon handle, callback message, and tooltip.

### `g_hwndApp`

```cpp
HWND g_hwndApp = NULL;
```

Handle to the application's hidden message-only window.

## 7. Function overview

The source contains these functions:

1. `LoadSettings`
2. `SaveSettings`
3. `IsStartupEnabled`
4. `SetStartupEnabled`
5. `CheckAndPromptStartup`
6. `CreateEmbeddedIcon`
7. `IsWindowVisibleAndUncloaked`
8. `IsClassInList`
9. `GetTaskbarEdge`
10. `IsPointAtMonitorEdge`
11. `IsCursorAtAnyTaskbarEdge`
12. `IsCursorOverAnyTaskbar`
13. `CacheTaskbarThickness`
14. `SyncWorkAreaForTaskbar`
15. `RefreshMaximizedWindowsProc`
16. `RefreshMaximizedWindows`
17. `ApplyTaskbarState`
18. `IsShellMenuOrFlyoutOpen`
19. `IsDesktopFocused`
20. `CheckOpenWindowsProc`
21. `CheckAndToggleTaskbar`
22. `WinEventProc`
23. `HookEvents`
24. `UnhookEvents`
25. `WindowProc`
26. `EnableDpiAwareness`
27. `WinMain`

## 8. Registry settings

### `LoadSettings()`

```cpp
void LoadSettings()
```

**Purpose:** reads saved settings when the application starts.

**Parameters:** none.

**Returns:** nothing.

**Windows APIs used:**

- `RegOpenKeyEx`: opens the `Software\AutoBar` registry key with read access.
- `RegQueryValueEx`: reads each named value.
- `RegCloseKey`: closes the registry key.

**Variables local to this function:**

- `HKEY hKey`: handle for the opened registry key.
- `DWORD val`: receives the numeric registry value.
- `DWORD size`: size of `val`, in bytes.

For each value:

- `IsActive` becomes `g_isActive`.
- `PopupSetting` becomes `g_popupSetting`.
- `KeepTaskbarOnDesktop` becomes `g_keepTaskbarOnDesktop`.

A registry `1` means `true`; `0` means `false`.

If the key does not exist, the existing in-memory defaults remain unchanged.

### `SaveSettings()`

```cpp
void SaveSettings()
```

**Purpose:** writes current settings to the registry.

**Parameters:** none.

**Returns:** nothing.

**Windows APIs used:**

- `RegCreateKeyEx`: creates or opens `Software\AutoBar` with write access.
- `RegSetValueEx`: writes each setting as a `REG_DWORD` value.
- `RegCloseKey`: closes the key.

**Variables local to this function:**

- `HKEY hKey`: handle for the registry key.
- `DWORD val`: temporary numeric value written to the registry.

The settings are saved as integer values even though the in-memory settings use `bool` for some fields.

## 9. Run-at-startup functions

### `IsStartupEnabled()`

```cpp
bool IsStartupEnabled()
```

**Purpose:** checks whether the `AutoBar` value exists in the user's Run registry key.

**Parameters:** none.

**Returns:**

- `true` if the AutoBar Run entry exists.
- `false` otherwise.

**Variables local to this function:**

- `HKEY hKey`: handle for the registry key.
- `bool enabled`: return value initialized to `false`.
- `const char* subKey`: the Run registry path.
- `char path[MAX_PATH]`: buffer for the stored executable path.
- `DWORD pathLen`: size of `path`.

It only checks that a value exists. It does not verify whether the stored path still points to a valid executable.

### `SetStartupEnabled(bool enable)`

```cpp
void SetStartupEnabled(bool enable)
```

**Purpose:** enables or disables launch at Windows startup.

**Parameter:**

- `enable`: `true` creates the registry entry; `false` removes it.

**Variables local to this function:**

- `HKEY hKey`: handle for the Run registry key.
- `const char* subKey`: registry path.
- `char exePath[MAX_PATH]`: buffer for the executable path.

When enabling, `GetModuleFileName` retrieves the full path of the current executable, and `RegSetValueEx` writes it as a `REG_SZ` string.

The entry is stored as:

```text
AutoBar = C:\path\to\AutoBar.exe
```

Windows reads this Run entry during sign-in and launches the executable.

### `CheckAndPromptStartup()`

```cpp
void CheckAndPromptStartup()
```

**Purpose:** asks the user once whether AutoBar should start automatically.

**Parameters:** none.

**Returns:** nothing.

**Variables local to this function:**

- `HKEY hKey`: handle for the Run key.
- `const char* subKey`: Run registry path.
- `const char* valueName`: name `AutoBar`.
- `char path[MAX_PATH]`: buffer for the existing executable path.
- `DWORD pathLen`: size of `path`.
- `LONG res`: result of the registry query.
- `int msgBoxID`: identifies whether the user chose Yes or No.

`MessageBox` creates a modal Yes/No dialog. If the user chooses `IDYES`, `SetStartupEnabled(true)` creates the startup entry.

## 10. Icon creation

### `CreateEmbeddedIcon()`

```cpp
HICON CreateEmbeddedIcon()
```

**Purpose:** creates a small blue tray icon with a white bar using GDI drawing APIs.

**Parameters:** none.

**Returns:** an `HICON` for use in `NOTIFYICONDATA`.

**Local variables:**

- `int cx`: icon width in pixels.
- `int cy`: icon height in pixels.
- `HDC hdcScreen`: screen device context.
- `HDC hdcMem`: memory device context used as a drawing surface.
- `HBITMAP hBmp`: bitmap holding the icon's pixel image.
- `HBITMAP hOldBmp`: previously selected bitmap, saved so it can be restored.
- `HBRUSH hBrush`: blue background brush.
- `HBRUSH hBarBrush`: white bar brush.
- `RECT rc`: rectangle covering the icon background.
- `RECT rcBar`: rectangle for the white bar near the bottom.
- `ICONINFO ii`: describes the icon's bitmap and mask.
- `HICON hIcon`: final icon handle.

`GetSystemMetrics(SM_CXSMICON)` and `SM_CYSMICON` retrieve the Windows-standard small-icon dimensions.

GDI has a shared-resource rule: the code selects a bitmap into a device context, draws, restores the old object, and deletes temporary resources. This reduces resource leaks.

## 11. Taskbar edge detection, work-area sync, and state management

### `IsWindowVisibleAndUncloaked(HWND hwnd)`

```cpp
bool IsWindowVisibleAndUncloaked(HWND hwnd)
```

**Purpose:** checks whether a window handle is valid, visible, and not cloaked by Desktop Window Manager (DWM).

**Parameters:**

- `hwnd`: window handle to check.

**Returns:** `true` if the window is visible and uncloaked; `false` otherwise.

### `IsClassInList(const char* className, const char* const* list, int count)`

```cpp
bool IsClassInList(const char* className, const char* const* list, int count)
```

**Purpose:** compares `className` against an array of Win32 window class names.

**Returns:** `true` if `className` matches any entry in `list`; `false` otherwise.

### `GetTaskbarEdge(HWND hwndTray, RECT* outMonitorRect = NULL)`

```cpp
UINT GetTaskbarEdge(HWND hwndTray, RECT* outMonitorRect = NULL)
```

**Purpose:** determines which monitor edge (`ABE_LEFT`, `ABE_TOP`, `ABE_RIGHT`, or `ABE_BOTTOM`) a primary or secondary taskbar is docked to.

**Parameters:**

- `hwndTray`: handle to `Shell_TrayWnd` or `Shell_SecondaryTrayWnd`.
- `outMonitorRect`: optional pointer that receives the taskbar monitor's full bounds (`mi.rcMonitor`).

**How it works:**

1. Queries `GetWindowRect` for the taskbar and `MonitorFromWindow` / `GetMonitorInfo` for its monitor.
2. Compares the taskbar's center and aspect ratio (`width >= height`) against the monitor's center to distinguish `ABE_TOP`/`ABE_BOTTOM` or `ABE_LEFT`/`ABE_RIGHT`.
3. Falls back to `SHAppBarMessage(ABM_GETTASKBARPOS, &abd)` and finally `ABE_BOTTOM` if the taskbar rectangle is unavailable.

### `IsPointAtMonitorEdge(POINT pt, const RECT& rcMon, UINT edge)`

```cpp
bool IsPointAtMonitorEdge(POINT pt, const RECT& rcMon, UINT edge)
```

**Purpose:** checks whether cursor coordinates `pt` lie inside `rcMon` and within the `EDGE_TRIGGER_PX` (`3`-pixel) trigger strip along `edge`.

### `IsCursorAtAnyTaskbarEdge()`

```cpp
bool IsCursorAtAnyTaskbarEdge()
```

**Purpose:** checks whether the mouse cursor is hovering the docked edge of the primary taskbar (`Shell_TrayWnd`) or any secondary monitor taskbar (`FindWindowEx` loop over `Shell_SecondaryTrayWnd`).

### `IsCursorOverAnyTaskbar()`

```cpp
bool IsCursorOverAnyTaskbar()
```

**Purpose:** checks whether the mouse cursor is currently inside the rectangle of any visible primary or secondary taskbar. `CheckAndToggleTaskbar` uses this to keep a revealed taskbar open while the user moves across it.

### `CacheTaskbarThickness(HWND hwndTray)`

```cpp
void CacheTaskbarThickness(HWND hwndTray)
```

**Purpose:** records the taskbar's visible thickness (width for Left/Right, height for Top/Bottom) into `g_cachedTrayThickness[edge]` before hiding it, provided the thickness is between `13` pixels and half the monitor size.

### `SyncWorkAreaForTaskbar(HWND hwndTray, bool showTaskbar)`

```cpp
void SyncWorkAreaForTaskbar(HWND hwndTray, bool showTaskbar)
```

**Purpose:** keeps the monitor's work area (`mi.rcWork`) synchronized with taskbar visibility, especially for `Top`, `Left`, and `Right` taskbar positions where Windows Explorer may not release or restore work-area space cleanly.

- When `showTaskbar` is `false`: if `mi.rcWork` does not already equal `mi.rcMonitor`, expands the work area to `mi.rcMonitor` using `SystemParametersInfo(SPI_SETWORKAREA, 0, &rcFull, SPIF_SENDCHANGE)`.
- When `showTaskbar` is `true`: if `mi.rcWork` still equals `mi.rcMonitor`, calculates the reserved strip from the taskbar's current size (or `g_cachedTrayThickness[edge]`) and shrinks the corresponding edge of `rcWork` via `SystemParametersInfo(SPI_SETWORKAREA, ...)`.

### `RefreshMaximizedWindowsProc(HWND hwnd, LPARAM lParam)` and `RefreshMaximizedWindows()`

```cpp
BOOL CALLBACK RefreshMaximizedWindowsProc(HWND hwnd, LPARAM lParam)
void RefreshMaximizedWindows()
```

**Purpose:** enumerates visible, uncloaked, non-minimized, maximized (`IsZoomed`) application windows and resizes any whose visible DWM frame (`DWMWA_EXTENDED_FRAME_BOUNDS`) does not match their monitor's `mi.rcWork`.

By measuring the difference between `GetWindowRect` and `DWMWA_EXTENDED_FRAME_BOUNDS` (clamped to `0..32` pixels per side), it preserves invisible resize borders while snapping maximized windows to the updated work area via `SetWindowPos(..., SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS)`.

### `ApplyTaskbarState(bool showTaskbar, bool force = false)`

**Purpose:** translates application decisions into actual Windows taskbar behavior.

**Parameters:**

- `showTaskbar`: if `true`, requests a visible, always-on-top taskbar; if `false`, requests auto-hide and hides the taskbar windows.
- `force`: if `true`, bypasses the cached-state guard and re-applies the shell state (used on `WM_DESTROY` to guarantee restoration).

**Default parameters:**

- `force` defaults to `false`.

**Local variables:**

- `bool wantHidden`: `!showTaskbar`.
- `APPBARDATA abd`: structure used by `SHAppBarMessage` to control application bar state. It begins with `sizeof(APPBARDATA)`.
- `HWND trayMain`: handle for the primary taskbar (`Shell_TrayWnd`).
- `HWND traySec` / `traySecCache`: handles iterated via `FindWindowEx` across all secondary monitor taskbars (`Shell_SecondaryTrayWnd`).

**Behavior when inactive and state deduplication:**

```cpp
if (!g_isActive) {
    showTaskbar = true;
}

bool wantHidden = !showTaskbar;
if (!force && g_isStateInitialized && g_isCurrentlyHidden == wantHidden) {
    return;
}
```

When AutoBar is disabled (`g_isActive == false`), the taskbar is forced visible. If the taskbar is already in the requested state and `force` is `false`, the function returns early to avoid redundant shell and work-area updates.

**Visible state (`showTaskbar == true`):**

1. Set `ABS_ALWAYSONTOP` using `SHAppBarMessage(ABM_SETSTATE, &abd)`.
2. For `trayMain` and every `Shell_SecondaryTrayWnd`:
   - Call `ShowWindow(..., SW_SHOW)`.
   - Call `SetWindowPos(..., HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW)` so showing the taskbar never steals focus from active apps or the Start Menu.
   - Call `SyncWorkAreaForTaskbar(..., true)`.
3. Set `g_isCurrentlyHidden = false`.

**Auto-hide state (`showTaskbar == false`):**

1. Call `CacheTaskbarThickness` for `trayMain` and every `Shell_SecondaryTrayWnd` before Explorer collapses them.
2. Set `ABS_AUTOHIDE` using `SHAppBarMessage(ABM_SETSTATE, &abd)`.
3. For `trayMain` and every `Shell_SecondaryTrayWnd`:
   - Hide the taskbar window with `ShowWindow(..., SW_HIDE)`.
   - Call `SyncWorkAreaForTaskbar(..., false)`.
4. Set `g_isCurrentlyHidden = true`.

Finally, `ApplyTaskbarState` calls `RefreshMaximizedWindows()` so maximized windows snap to the new work area, and sets `g_isStateInitialized = true`.

## 12. Window enumeration and maximized/fullscreen detection

### `struct EnumWindowData`

```cpp
struct EnumWindowData {
    bool hasMaxOrFullscreen = false;
};
```

This is a C++ structure passed to `EnumWindows`. It is how the callback communicates a result back to the calling function.

### `CheckOpenWindowsProc(HWND hwnd, LPARAM lParam)`

```cpp
BOOL CALLBACK CheckOpenWindowsProc(HWND hwnd, LPARAM lParam)
```

**Purpose:** examines one visible top-level window and updates `EnumWindowData` if it is maximized or fullscreen.

**Parameters:**

- `HWND hwnd`: handle for the window currently being examined.
- `LPARAM lParam`: a pointer to `EnumWindowData`, passed through Windows' callback mechanism.

**Returns:**

- `TRUE` means continue enumerating more windows.
- `FALSE` means stop enumeration early.

**Local variables:**

- `EnumWindowData* data`: deserializes `lParam` as a pointer to the shared result structure.
- `BOOL isCloaked`: receives the DWM cloaked status.
- `char className[256]`: stores the window class name.
- `RECT rcWindow`: stores the window's top, left, right, and bottom coordinates.
- `HMONITOR hMon`: handle for the monitor nearest to the window.
- `MONITORINFO mi`: structure containing monitor boundaries.

**Step 1: skip invalid windows**

`IsWindowVisible` checks visibility, and `IsIconic` checks whether the window is minimized.

**Step 2: skip cloaked DWM windows**

`DwmGetWindowAttribute(..., DWMWA_CLOAKED, ...)` asks Desktop Window Manager whether the window is hidden or cloaked. Cloaked windows include some suspended or hidden Store/modern UI helper windows.

**Step 3: skip shell and helper windows**

The callback ignores known shell and helper class names:

- `Shell_TrayWnd` — primary taskbar.
- `Shell_SecondaryTrayWnd` — secondary taskbar.
- `TaskbarHiderTrayApp` — this application's hidden window name.
- `Progman` — desktop/window manager class.
- `WorkerW` — desktop wallpaper worker window.
- `Windows.UI.Core.CoreWindow` — modern UI core window.

**Step 4: detect maximized windows**

`IsZoomed(hwnd)` returns `true` if the window has the maximized style.

**Step 5: detect borderless fullscreen**

For nonmaximized-looking windows, `GetWindowRect` retrieves the window rectangle.

`MonitorFromWindow` finds the nearest monitor. `GetMonitorInfo` obtains the monitor's boundary rectangle.

If the window rectangle covers every side of the monitor (`<=` on left/top and `>=` on right/bottom, accounting for invisible borders), it is considered fullscreen:

- left edge is at or beyond monitor left,
- top edge is at or beyond monitor top,
- right edge is at or beyond monitor right,
- bottom edge is at or beyond monitor bottom.

This can classify borderless games or media players as fullscreen.

### `EnumWindows` in `CheckAndToggleTaskbar`

`EnumWindows(CheckOpenWindowsProc, (LPARAM)&winData)` calls `CheckOpenWindowsProc` once for every top-level window in the system. The callback fills `winData.hasMaxOrFullscreen`.

This makes the scan global: the program is not limited to only the currently foreground window.

## 13. Main decision logic

### `IsShellMenuOrFlyoutOpen()`

```cpp
bool IsShellMenuOrFlyoutOpen()
```

**Purpose:** detects whether a shell menu, Start Menu, system tray overflow, shell flyout, or taskbar context menu is open so the taskbar remains visible while the user interacts with it.

**Checks performed:**

1. Returns `true` immediately if `g_isTrayMenuOpen` is `true` (AutoBar's own tray menu is open).
2. Explicitly checks whether Windows 10 (`NotifyIconOverflowWindow`) or Windows 11 (`TopLevelWindowForOverflowXamlIsland`) system tray overflow popups are visible and uncloaked via `IsWindowVisibleAndUncloaked`.
3. Checks `GetForegroundWindow()`:
   - If `NULL`, returns `true` to treat brief null-foreground transitions as active shell interaction.
   - Matches the foreground window class against `shellPopupClasses` (`Shell_TrayWnd`, `Shell_SecondaryTrayWnd`, `Windows.UI.Core.CoreWindow`, `Xaml_WindowedPopupClass`, `XamlExplorerHostIslandWindow`, `NotifyIconOverflowWindow`, `TopLevelWindowForOverflowXamlIsland`, `TaskListThumbnailWnd`, `DV2ControlHost`, `TaskbarHiderTrayApp`).
4. For standard Win32 popup menus (`#32768`): returns `true` if the taskbar is already visible (`!g_isCurrentlyHidden`) or if the window under the cursor (`WindowFromPoint`) belongs to `shellPopupClasses` or `#32768`.

### `IsDesktopFocused()`

```cpp
bool IsDesktopFocused()
```

**Purpose:** detects when the Windows desktop is in focus.

**Checks performed:**

- Returns `true` if the foreground window class is `Progman` or `WorkerW`.
- For `#32768` context menus, inspects the window under the cursor (`WindowFromPoint`) and returns `true` if it is `Progman`, `WorkerW`, or `SysListView32` (the desktop icon list view).

### `CheckAndToggleTaskbar(bool fromTimer = false)`

**Purpose:** decides how the taskbar should behave from active settings, shell menus/flyouts, desktop focus, edge hover, and open windows.

**Parameter:**

- `fromTimer`: `true` when invoked by `WM_TIMER` (`100 ms`), `false` when invoked by `WinEventProc`, startup, or tray-menu actions. Only `fromTimer == true` decrements `g_tempShowTicks`.

**Returns:** nothing.

**Decision flow in order:**

1. **Disabled or Popup = `On` (`!g_isActive || g_popupSetting == 1`):** resets `g_tempShowTicks = 0` and calls `ApplyTaskbarState(true)`.
2. **Shell menu or flyout open (`IsShellMenuOrFlyoutOpen()`):** resets `g_tempShowTicks = 0` and calls `ApplyTaskbarState(true)`.
3. **Desktop persistence (`g_keepTaskbarOnDesktop && IsDesktopFocused()`):** resets `g_tempShowTicks = 0` and calls `ApplyTaskbarState(true)`.
4. **Edge hover reveal (`g_isCurrentlyHidden && IsCursorAtAnyTaskbarEdge()`):** sets `g_tempShowTicks = HOVER_REVEAL_TICKS` (`10`) and calls `ApplyTaskbarState(true)`.
5. **Active hover reveal countdown (`g_tempShowTicks > 0`):**
   - If `IsCursorOverAnyTaskbar()` or `IsCursorAtAnyTaskbarEdge()` is `true`, refreshes `g_tempShowTicks = HOVER_REVEAL_TICKS` and keeps the taskbar visible.
   - Otherwise, decrements `g_tempShowTicks` when `fromTimer` is `true`, and returns early while `g_tempShowTicks > 0` so the taskbar stays visible until the 1-second countdown expires.
6. **Popup mode `0`: `Off` (`g_popupSetting == 0`):** calls `ApplyTaskbarState(false)` so the taskbar stays hidden unless hovered or in a shell menu.
7. **Popup mode `2`: `Auto`:** calls `EnumWindows(CheckOpenWindowsProc, (LPARAM)&winData)` and passes `!winData.hasMaxOrFullscreen` to `ApplyTaskbarState` (hides when a maximized/fullscreen window exists, shows otherwise).

## 14. WinEvent callbacks and hooks

### `WinEventProc(...)`

```cpp
void CALLBACK WinEventProc(HWINEVENTHOOK hWinEventHook, DWORD event,
                           HWND hwnd, LONG idObject, LONG idChild,
                           DWORD dwEventThread, DWORD dwmsEventTime)
```

This callback is called by Windows when a registered desktop event occurs.

**Parameters:**

- `hWinEventHook`: handle for this hook invocation.
- `event`: event ID.
- `hwnd`: window associated with the event.
- `idObject`: object ID, such as `OBJID_WINDOW`.
- `idChild`: child ID, usually `CHILDID_SELF` for a window itself.
- `dwEventThread`: thread that generated the event.
- `dwmsEventTime`: time of the event.

The callback calls `CheckAndToggleTaskbar(false)` only for window-level events (`idObject == OBJID_WINDOW && idChild == CHILDID_SELF`). Passing `false` ensures WinEvent callbacks do not decrement `g_tempShowTicks`.

The source does not use `dwEventThread` or `dwmsEventTime` in its logic.

### `HookEvents()`

Registers three WinEvent hooks:

- `EVENT_SYSTEM_FOREGROUND` to `EVENT_SYSTEM_FOREGROUND` — foreground-window changes.
- `EVENT_SYSTEM_MINIMIZESTART` to `EVENT_SYSTEM_MINIMIZEEND` — minimize and restore events.
- `EVENT_OBJECT_DESTROY` to `EVENT_OBJECT_DESTROY` — window destruction.

`SetWinEventHook` returns an `HWINEVENTHOOK`. `WINEVENT_OUTOFCONTEXT` tells Windows this callback does not run inside the target application's process.

`g_hHook...` handles are stored to prevent duplicate hooks and allow later removal.

### `UnhookEvents()`

Calls `UnhookWinEvent` for every active hook and resets the handle to `NULL`.

This is normally performed during shutdown to clean up system resources.

## 15. Hidden window and message handling

### `WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)`

This is the application's main Win32 window procedure.

**Parameters:**

- `hwnd`: handle to the hidden application window.
- `uMsg`: message ID.
- `wParam`: first message value.
- `lParam`: second message value.
- `LRESULT`: type returned to Windows.

### `WM_CREATE`

```cpp
case WM_CREATE:
    SetTimer(hwnd, ID_TIMER_CHECK, TIMER_INTERVAL_MS, NULL);
    return 0;
```

Creates a timer that posts `WM_TIMER` every `100 ms` (`TIMER_INTERVAL_MS`).

The timer is useful for repeated state checking and hover-reveal countdowns. The source does not create a non-NULL callback procedure, so `WM_TIMER` is sent directly to `WindowProc`.

### `WM_TIMER`

```cpp
case WM_TIMER:
    if (wParam == ID_TIMER_CHECK) {
        CheckAndToggleTaskbar(true);
    }
    return 0;
```

Delegates every `100 ms` tick directly to `CheckAndToggleTaskbar(true)` (`fromTimer = true`). Because `CheckAndToggleTaskbar` handles inactive state, shell menus/flyouts, desktop persistence, edge-hover countdowns, and `Off`/`On`/`Auto` modes in one place, no duplicate enumeration logic is needed inside `WindowProc`.

### `WM_TRAYICON`

The tray callback message is handled for both left and right mouse button releases:

- `WM_RBUTTONUP`
- `WM_LBUTTONUP`

The code:

1. Gets the cursor position with `GetCursorPos`.
2. Creates a popup menu.
3. Adds checked menu items according to in-memory settings.
4. Creates a nested popup menu for On/Off/Auto.
5. Calls `SetForegroundWindow` so the popup behaves correctly.
6. Sets `g_isTrayMenuOpen = true`, calls `TrackPopupMenu` to display the menu and receive the selected command, and resets `g_isTrayMenuOpen = false` afterward so `WM_TIMER` keeps the taskbar visible while the menu is open.
7. Executes the matching action.
8. Destroys the menu.

**Tray menu entries:**

- `Auto-Hide on Maximize` toggles `g_isActive`.
- `Keep Taskbar on Desktop` toggles desktop persistence.
- `Run at Startup` toggles the startup registry entry.
- `On`, `Off`, and `Auto` set `g_popupSetting`.
- `Quit` destroys the application window.

When a setting changes, `SaveSettings` writes it before `CheckAndToggleTaskbar` recalculates the taskbar state.

### `WM_DESTROY`

On shutdown:

1. Stop the timer.
2. Remove the tray icon with `Shell_NotifyIcon(NIM_DELETE, &nid)`.
3. Remove all WinEvent hooks.
4. Force-restore the taskbar to visible state with `ApplyTaskbarState(true, true)`.
5. Call `PostQuitMessage(0)` to stop `GetMessage`.

### Default message handling

```cpp
return DefWindowProc(...)
```

For every message not handled by this function, Windows provides its normal default behavior.

## 16. `EnableDpiAwareness` and `WinMain` — application entry point

### `EnableDpiAwareness()`

```cpp
void EnableDpiAwareness()
```

**Purpose:** enables Per-Monitor V2 DPI awareness at startup so monitor rectangles, cursor coordinates (`GetCursorPos`), taskbar bounds, and DWM frame bounds (`DWMWA_EXTENDED_FRAME_BOUNDS`) use consistent physical pixels across displays with different DPI scaling.

It dynamically loads `SetProcessDpiAwarenessContext` from `user32.dll` and passes `(HANDLE)(LONG_PTR)-4` (`DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2`), falling back to `SetProcessDPIAware()` on older Windows versions.

### `WinMain` signature

```cpp
int WINAPI WinMain(HINSTANCE hInstance,
                   HINSTANCE hPrevInstance,
                   LPSTR lpCmdLine,
                   int nCmdShow)
```

For a graphical Win32 application, `WinMain` is the entry point instead of `main`.

**Parameters:**

- `hInstance`: instance handle for this executable.
- `hPrevInstance`: legacy parameter from older 16-bit Windows code; usually unused.
- `lpCmdLine`: command-line arguments as a text string.
- `nCmdShow`: requested initial window display state; unused because this app creates a hidden window.

**Startup sequence:**

1. `EnableDpiAwareness()` configures Per-Monitor V2 DPI awareness.
2. `LoadSettings()` loads preferences from the registry.
3. `CheckAndPromptStartup()` asks on first startup whether to enable Run-at-startup.
4. Define `CLASS_NAME` as `TaskbarHiderTrayApp`.
5. Fill a `WNDCLASS` structure with:
   - `lpfnWndProc = WindowProc`
   - `hInstance = hInstance`
   - `lpszClassName = CLASS_NAME`
6. Call `RegisterClass` to register the window class.
7. Create a hidden message-only window with `CreateWindowEx` and `HWND_MESSAGE`.
8. Fill `NOTIFYICONDATA`:
   - `cbSize`: structure size.
   - `hWnd`: owner window.
   - `uID`: tray icon identifier.
   - `uFlags`: icon, callback message, and tooltip enabled.
   - `uCallbackMessage`: custom `WM_TRAYICON` message.
   - `hIcon`: generated embedded icon.
   - `szTip`: tooltip text.
9. Add the tray icon with `Shell_NotifyIcon(NIM_ADD, &nid)`.
10. Install WinEvent hooks.
11. Perform an initial taskbar-state calculation.
12. Enter the `GetMessage`/`DispatchMessage` message loop.
13. Return `0` after the loop terminates.

### `HWND_MESSAGE`

This creates a message-only window. It is not displayed on the desktop but can receive and dispatch Windows messages.

## 17. Complete data flow

```text
Program launch
    |
    v
Enable Per-Monitor V2 DPI awareness
    |
    v
Load registry settings
    |
    v
Optionally prompt for startup
    |
    v
Register hidden Win32 window
    |
    v
Create tray icon
    |
    v
Install WinEvent hooks
    |
    v
Perform initial taskbar check
    |
    +--------------------------+
    |                          |
    v                          v
WinEvent callback          100 ms timer
(fromTimer = false)        (fromTimer = true)
    |                          |
    +-----------+--------------+
                |
                v
Check active flag / On mode
                |
                v
Check shell menus, flyouts & tray overflows
                |
                v
Check desktop focus (Progman / WorkerW)
                |
                v
Check taskbar edge hover & 1 s countdown
                |
                v
Enum every top-level window (Auto mode)
                |
                v
Update taskbar state, work area & maximized windows
```

## 18. Popup modes in detail

| Mode | Meaning | Result in current code |
|---|---|---|
| Off | Do not auto-hide based on fullscreen detection | Calls `ApplyTaskbarState(false)` (auto-hide + hide), unless a shell menu/flyout is open or the cursor hovers a docked edge |
| On | Keep taskbar visible | Calls `ApplyTaskbarState(true)` (`ABS_ALWAYSONTOP` + show) |
| Auto | Decide based on open windows | Hides for maximized/fullscreen, shows otherwise (with edge-hover and shell-menu reveals) |

Note: the `Off` name is slightly misleading. `ApplyTaskbarState(false)` sets Windows to `ABS_AUTOHIDE` and hides the taskbar window (unless temporarily revealed by a shell menu, desktop override, or edge hover). It does not restore normal permanent taskbar mode—that is what `On` or turning `Auto-Hide on Maximize` off does.

## 19. Resource cleanup and lifecycle

The application creates several resources that should be released:

- Registry keys: closed with `RegCloseKey`.
- GDI objects: deleted or restored.
- Timer: killed in `WM_DESTROY`.
- Tray icon: removed in `WM_DESTROY`.
- WinEvent hooks: removed with `UnhookWinEvent`.

The icon handles and GDI resources have somewhat fragile cleanup if an API call fails. In normal Windows operation, the shown code is adequate, but a polished production version should check every API return value and release resources consistently.

## 20. Edge hover reveal and README alignment

`Autobar.cpp` implements the screen-edge hover reveal and shell-interaction protections described in `README.md`:

- `GetTaskbarEdge`, `IsPointAtMonitorEdge`, and `IsCursorAtAnyTaskbarEdge` detect the `EDGE_TRIGGER_PX` (`3`-pixel) strip on whichever edge (`Top`, `Bottom`, `Left`, or `Right`) each primary or secondary taskbar is docked to.
- When a hidden taskbar's edge is hovered, `CheckAndToggleTaskbar` sets `g_tempShowTicks = HOVER_REVEAL_TICKS` (`10` ticks at `TIMER_INTERVAL_MS = 100 ms`, giving a 1-second reveal).
- `IsCursorOverAnyTaskbar` refreshes `g_tempShowTicks` while the cursor remains over any visible taskbar, and `fromTimer` ensures only the `100 ms` `WM_TIMER` ticks decrement the countdown.
- `IsShellMenuOrFlyoutOpen` keeps the taskbar visible for AutoBar's own tray menu (`g_isTrayMenuOpen`), the Start Menu, Windows 10/11 system tray overflow popups, shell flyouts, and taskbar/tray context menus (`#32768`).
- `SyncWorkAreaForTaskbar` and `RefreshMaximizedWindows` keep monitor work areas and maximized window bounds synchronized across all four taskbar positions.

## 21. Common beginner debugging concepts

### `HWND`

Print or inspect it only for debugging. It is not a normal pointer to C++ memory, and the code should pass it to Windows APIs.

### `LONG` versus `LONG_PTR`

Several old Win32 APIs use `LONG` or `LPARAM`. This project uses the callback signature expected by `SetWinEventHook` and `EnumWindows`.

### `LPARAM` and `WPARAM`

These are message/callback parameter types, not ordinary C++ `int` parameters. `LPARAM` is used here to carry a pointer to `EnumWindowData` across `EnumWindows`.

### Class names versus window titles

This source usually checks `GetClassName`, not window title text. Window class names are stable implementation identifiers, while titles can change.

### Registry values

The application uses `REG_DWORD` for booleans and integer settings. It uses `REG_SZ` for the startup executable path.

## 22. Suggested study order

If you are learning Win32 programming, study this file in this order:

1. `EnableDpiAwareness` and `WinMain`: how a Windows application configures DPI awareness and starts.
2. `WindowProc`: how messages and the `100 ms` timer are handled.
3. `NOTIFYICONDATA` and `WM_TRAYICON`: how a tray application works.
4. `CheckAndToggleTaskbar`, `IsShellMenuOrFlyoutOpen`, and `IsDesktopFocused`: the main state and menu-protection decisions.
5. `GetTaskbarEdge`, `IsCursorAtAnyTaskbarEdge`, and `IsCursorOverAnyTaskbar`: 4-edge hover detection.
6. `CheckOpenWindowsProc`: the window enumeration callback.
7. `ApplyTaskbarState`, `SyncWorkAreaForTaskbar`, and `RefreshMaximizedWindows`: how decisions become shell, work-area, and window-layout changes.
8. `LoadSettings` and `SaveSettings`: registry persistence.
9. `HookEvents`: event-driven monitoring.
10. `CreateEmbeddedIcon`: GDI icon creation.

## 23. Quick file summary

- `windows.h`: core native Windows functionality.
- `shellapi.h`: taskbar and tray/shell functionality.
- `dwmapi.h`: modern window cloaking and extended frame bounds support.
- `EnableDpiAwareness`: Per-Monitor V2 DPI setup.
- Registry functions: save options and startup state.
- Tray menu: user controls.
- `100 ms` timer and WinEvent hooks: watch for state changes and drive hover countdowns.
- `IsShellMenuOrFlyoutOpen` & edge helpers: support 4-edge hover reveal, tray overflows, and shell menus.
- `EnumWindows`: scan all top-level windows.
- `CheckOpenWindowsProc`: detect maximized or fullscreen windows.
- `ApplyTaskbarState`, `SyncWorkAreaForTaskbar`, & `RefreshMaximizedWindows`: perform taskbar, work-area, and maximized-window updates.
- `WinMain`: initialize and run the application.
