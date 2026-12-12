# AutoBar

A lightweight C++ system tray application that automatically manages your Windows taskbar behavior when working with maximized or fullscreen windows, delivering an immersive, distraction-free workspace. Features fine-grained popup controls, desktop persistence, smart hover reveal, and automated Windows startup configuration.

---

## Key Features

- **Multi-Window & Fullscreen Detection:** Uses global window scanning (`EnumWindows`) and monitor-boundary calculation to auto-hide the taskbar whenever *any* window on your system is maximized or running borderless fullscreen (games, media players, IDEs).
- **Smart Edge Hover & Menu Reveal:** Temporarily reveals the hidden taskbar for 1 second when mouse-hovering its docked screen edge (**Top**, **Bottom**, **Left**, or **Right**), keeps it open while the cursor remains over the taskbar, and stays visible for open Start Menu, system tray overflow, shell flyouts, and context menus.
- **Desktop Persistence:** Option to permanently pin the taskbar whenever you return to the desktop (`Progman` / `WorkerW`), ignoring auto-hide rules.
- **Multi-Monitor & DPI Support:** Seamlessly handles the primary (`Shell_TrayWnd`) and all secondary monitor taskbars (`Shell_SecondaryTrayWnd`) with Per-Monitor V2 DPI awareness for mixed-DPI setups.
- **System Tray Controls:** Easily toggle between **Off**, **On**, and **Auto** modes, configure desktop behavior, or exit via a right-click tray menu.
- **Automated Windows Startup:** Prompts on first launch to configure run-on-startup via the Windows Registry (`HKCU\...\Run`).
- **Clean Work Area & Layout Sync:** Uses native shell state flags, per-monitor work-area syncing (`SPI_SETWORKAREA`), and DWM-aware window snapping so maximized layouts adjust cleanly without gaps or clipping across all four taskbar edges.

---

## Version History & Changelog

### 🚀 v1.1.0 — Velocity
#### ✨ What's New & Improved
- **Settings Persistence:** User preferences (activation status, popup modes, and desktop behavior) now automatically save to the Windows Registry (`HKEY_CURRENT_USER\Software\AutoBar`) and persist across system reboots.
- **Tray Menu Startup Toggle:** Added a direct "Run at Startup" checkbox right inside the right-click system tray menu for effortless startup management.
- **Smart DWM Window Filtering:** Integrated the Desktop Window Manager (`DWMWA_CLOAKED`) check to ensure background UWP apps, suspended store tasks, and hidden helper windows never falsely trigger full-screen mode.
- **Butter-Smooth Performance:** Completely eliminated CPU spikes and micro-stutters during window dragging by removing heavy location-change hooks.
- **Refined Edge Hover Timer:** Fixed and fine-tuned edge hover detection and timer logic to ensure smooth, responsive taskbar popups when approaching the bottom screen edge in Auto mode.
- **Automated Sync & CI/CD Pipeline:** Fully validated MinGW compilation pipeline with robust library linking (`-ldwmapi`) and streamlined automation for seamless updates.

---

### 🚀 v1.0.0 — Dawn
- **Production Release:** Official stable release combining global window scanning, smart auto hover reveal, desktop persistence, popup controls, and registry startup integration.
- **Global Window Scanning:** Upgraded from single-window tracking to global window enumeration (`EnumWindows`), ensuring taskbar state accurately reflects all background or foreground maximized/fullscreen windows.
- **Smart Focus & Edge Reveal:** Implemented 3-second temporary taskbar reveals upon window focus/launch and bottom edge hover triggers in Auto mode.
- **Desktop Override:** Integrated **"Keep Taskbar on Desktop"** logic (`g_keepTaskbarOnDesktop`) that forces taskbar visibility whenever shell desktop surfaces (`Progman` / `WorkerW`) are focused.
- **Startup Integration:** First-launch prompt adding background persistence via `HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run`.

#### 🔧 Patch v1.0.3 — Compilation Path for Dawn
- **Feature:** Replaced compiler pipeline to MinGW.

#### 🔧 Patch v1.0.2 — Patch for Dawn
- **Feature:** Fixed auto-hide toggle state bug.

#### 🔧 Patch v1.0.1 — Dawn Patch 01
- **Fix:** Fixed taskbar behavior on non-maximized windows.

---

### 🧪 Pre-Release Development Milestones

- **`v0.5` — Multi-Window & Fullscreen Engine:** Added `EnumWindows` scanning and monitor-boundary calculations for borderless fullscreen apps.
- **`v0.4` — Smart Auto Hover & Focus:** Added 3-second temporary taskbar reveal on window focus and screen edge hover events.
- **`v0.3` — Startup Configuration:** Implemented registry key checks and automated first-launch startup prompt.
- **`v0.2` — Desktop Persistence & Popup Modes:** Introduced **"Keep Taskbar on Desktop"** override along with **On**, **Off**, and **Auto** popup control menu.
- **`v0.1` — Proof of Concept:** Initial background WinEvent hook engine (`EVENT_SYSTEM_FOREGROUND`) targeting `IsZoomed` window state toggles.

---

## How to Build

Compile `Autobar.cpp` using any standard C++ compiler linked with Windows API libraries (`user32`, `shell32`, `advapi32`, `dwmapi`, `gdi32`):

### Using MinGW (GCC)
```bash
g++ Autobar.cpp -o AutoBar.exe -mwindows -lshell32 -luser32 -ladvapi32 -ldwmapi -lgdi32
```