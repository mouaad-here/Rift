<p align="center">
  <img src="previews/rift.png" width="96" height="96" alt="Rift portal icon">
</p>

<h1 align="center">Rift</h1>

<p align="center">
  Click the portal gun, pick an open window and jump through to it.
</p>

<p align="center">
  <strong><a href="https://github.com/mouaad-here/Rift-/releases/latest/download/Rift.exe">Download Rift.exe for Windows x64</a></strong>
  &nbsp; · &nbsp; <a href="https://github.com/mouaad-here/Rift-/releases">Releases</a>
  &nbsp; · &nbsp; <a href="previews/window-throw.mp4">Watch with sound</a>
</p>

<p align="center">
  <img src="previews/window-throw.gif" width="840" alt="Clicking the device reveals four open windows. Selecting Chrome and clicking inside the portal pulls the view through to the browser. A second shot shows the reversible window throw.">
</p>

## Take your first trip

1. **Run [Rift.exe](https://github.com/mouaad-here/Rift-/releases/latest/download/Rift.exe)** with at least two windows open. The little device appears near the lower-right corner. Drag its handle to move it.
2. **Click the device** to see your open windows together. Pick a thumbnail, then click where you want the portal. To use the highlighted window, click directly outside the grid.
3. **Click inside the portal** to fly through to the selected window. Scroll over the portal to change destinations first, or press **Esc** to cancel.

The grid fits the windows on your current desktop beside the device. Your active window is marked **Current**. Clicking it closes the grid and keeps you where you are.

For a faster switch, press **Alt + Q**, keep **Alt** held while you scroll, then release **Alt** to travel.

## Throw a window

Grab a window by its title bar and move the pointer toward the portal. The window shrinks as you get closer. **Pull away** and it grows back. **Let go inside** to minimize it. You can restore it from the taskbar.

With multiple displays, hold **Shift** as you drop to send the window to the next monitor. On a single display, a Shift drop leaves the window alone.

## Controls

| Gesture | What happens |
| --- | --- |
| Scroll while aiming | Pick a destination before firing. |
| Scroll over the device or portal | Cycle through windows, then available browser tabs. |
| Click the dial while aiming or drag it up and down | Step through destinations. |
| Spin the wheel quickly over the dial | Jump to a random destination when at least two are available. |
| Esc or right-click while aiming | Cancel the shot. |
| Ctrl + Alt + P or click the tray icon | Hide or show the device. |
| Right-click the idle device or tray icon | Toggle sound, hide the device or quit Rift. |

The display reads **C-137** at rest. When you aim, it shows the selected app or tab number. About one in fifty animated shots sputters a little green slime before opening.

## What runs on your PC

Rift is a portable Windows x64 executable with its artwork and sound effects built in. No installer, browser extension or separate runtime download is needed. The green portal icon lives in the notification area, sometimes behind the **^** arrow. Rift has no separate taskbar button.

- **Windows** use Desktop Window Manager thumbnails. Minimized windows may show the last available frame. Some apps restrict previews.
- **Browser tabs** appear by title when the browser exposes them through Windows UI Automation. They can take a moment to load. A background tab has no separate window preview, so its title appears over the green swirl. Tab switching was tested in Chrome.
- **Window throws** temporarily change the window’s opacity and scale a live thumbnail. Try a regular, unmaximized window. Elevated apps, custom title bars and windows that manage their own transparency can limit the effect.
- **Settings** for device position and sound are stored in `%LOCALAPPDATA%\Rift\preferences.ini`. Rift follows the Windows animation setting at launch.

The release app does not record the desktop, send data over the network, install a service or start automatically at login.

## Build from source

Use Windows x64 with MSYS2 UCRT64 `g++` and `windres` on your PATH. Quit any running copy of Rift, then run these commands in PowerShell.

```powershell
git clone https://github.com/mouaad-here/Rift-.git
Set-Location Rift-
.\build.ps1
.\Rift.exe
```

<details>
<summary>Testing and recreating the demo</summary>

Run `.\build.ps1 -Test` to open the sample windows and run the integration checks. The log is written to `build/test.txt`. If Windows keeps another app in front, bring the Rift test workspace forward.

The demo uses clean Chrome and VS Code captures from a separate Windows desktop. The test harness displays them in sample windows and sends clicks through Rift’s window picker and portal. It also scripts a reversible window throw. The cursor rings mark clicks in the recording. The portal animations run at their original speed.

With Chrome, VS Code, Python and FFmpeg installed, run the following from the project root. Keep other always-on-top windows out of the capture area.

```powershell
.\demo\prepare.ps1
.\build.ps1 -Isolated
.\demo\export.ps1
```

The isolated mode uses thread-local activation and records the test monitor. Use `-Test` separately for system foreground behavior. The recording and test code are excluded from the release executable.

</details>

---

Rift is an unofficial fan project inspired by *Rick and Morty*. The artwork was generated from visual references. The sound effects were created with Sound and edited for Rift.
