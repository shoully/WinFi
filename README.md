<div align="center">

<img src="winfi_logo.png" alt="Win-Fi Logo" width="120" />

# Win-Fi

**Share your Windows PC's internet as a Wi-Fi hotspot — and connect your phone in seconds with a QR code.**

[![Download WinFi.exe](https://img.shields.io/badge/⬇_Download_WinFi.exe-Windows_10_%2F_11-0078D4?style=for-the-badge)](https://github.com/shoully/WinFi/releases/latest)
[![Buy Me a Coffee](https://img.shields.io/badge/Buy_Me_a_Coffee-FFDD00?style=for-the-badge&logo=buy-me-a-coffee&logoColor=black)](https://buymeacoffee.com/ihabahmed)

<br /><br />

<img src="screenshot.png" alt="Win-Fi Screenshot" width="560" />

</div>

---

### Why Win-Fi?
Windows 10 and 11 have a built-in hotspot switch, but they still make you type the password manually on every phone. **Win-Fi** is a tiny, single-file app (no installer needed) that gives you a live scannable QR code, a system tray menu, and a list of connected devices.

### Features
- **Instant Wi-Fi QR Code** — Scan with any iPhone or Android camera to join right away.
- **System Tray** — Runs quietly in the tray with quick Start/Stop controls and status notifications.
- **Connected Devices** — See who is connected (device name and MAC address).
- **Start with Windows** — Optional checkbox to launch quietly in the tray when your PC starts.
- **Tiny & Portable** — Just one small `.exe` file. No installer, no `.NET`, no background bloat.

### How to Use
1. Download `WinFi.exe` from the **[Latest Release](https://github.com/shoully/WinFi/releases/latest)**.
2. Run `WinFi.exe` *(run as Administrator if Windows asks)*.
3. Click **Start Hotspot** and point your phone camera at the QR code.

### Build from Source
Requires Windows 10/11, CMake, and Visual Studio with the **Desktop development with C++** workload:

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### Support & Status
Win-Fi is **feature-complete** and no longer actively maintained, but it remains free and open source for anyone who finds it useful.

If it saved you time, feel free to support my work: **[buymeacoffee.com/ihabahmed](https://buymeacoffee.com/ihabahmed)**

---

<sub>Created by **Ihab Ahmed** · Licensed under [GNU GPL v2.0](LICENSE) · QR code generation by [Project Nayuki](https://www.nayuki.io/page/qr-code-generator-library) (MIT)</sub>
