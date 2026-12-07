# Win-Fi
![Win-Fi Logo](/winfi_logo.png)

[![Buy Me A Coffee](https://img.shields.io/badge/Buy%20Me%20a%20Coffee-FFDD00?style=for-the-badge&logo=buy-me-a-coffee&logoColor=black)](https://buymeacoffee.com/ihabahmed)

OS | License | Compatibility
--- | --- | ---
Windows | GNU GPL v2.0 | Windows 10, 11

**Win-Fi** is a lightweight, native C++ app that turns your Windows PC into a Wi-Fi hotspot and generates an **instant scannable QR code** so phones and tablets can connect in seconds without typing a password.

> **Project Status:** Win-Fi started back when sharing internet on Windows required running `netsh` commands in the terminal. Modern Windows now includes a built-in Mobile Hotspot toggle, though it still doesn't provide a QR code to connect phones easily. This project is now **feature-complete** and no longer actively maintained, but remains available as a clean, standalone utility.

### Features
- **Instant Wi-Fi QR Code:** Live QR code (`WIFI:T:WPA;...`) updates as you type — just point your phone camera at the screen to join.
- **Native & Fast:** Built with pure C++17, Win32, and C++/WinRT (`NetworkOperatorTetheringManager`) with zero external runtime dependencies.
- **Live Status & Device Count:** Auto-loads your existing Windows hotspot settings, shows live on/off status, and displays how many devices are connected.
- **Clean UX:** HiDPI-aware interface with a Show/Hide Password toggle.

### Support the Project
If Win-Fi saved you time or you found the code useful, you can support my work here:

☕ **[buymeacoffee.com/ihabahmed](https://buymeacoffee.com/ihabahmed)**

### How to Build
To build Win-Fi, you need a C++ compiler that supports C++17 and the Windows SDK.

#### Using Visual Studio (Recommended)
1. Open the folder in Visual Studio (or open `CMakeLists.txt`).
2. Ensure you have the **"Desktop development with C++"** workload installed.
3. Build the project as a **Release** x64 target.

#### Using CMake (CLI)
```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

### Important Notes
- **Administrator Privileges:** Managing the Windows Mobile Hotspot is a system-level operation. You may need to run `WinFi.exe` as an **Administrator**.
- **Hardware Support:** Your Wi-Fi adapter must support Mobile Hotspot / Wi-Fi Direct (most modern laptops and USB Wi-Fi adapters do).

### Legacy Manual Setup (netsh)
On older Windows versions (Windows 7/8) with compatible drivers, you can still manage the legacy "Hosted Network" manually via Command Prompt:

```bash
# Setup
netsh wlan set hostednetwork mode=allow ssid=winfi key=password123
# Start
netsh wlan start hostednetwork
# Stop
netsh wlan stop hostednetwork
```

### Credits & License
- QR code generation powered by [Project Nayuki's QR Code generator library](https://www.nayuki.io/page/qr-code-generator-library) (MIT License).
- Win-Fi is licensed under the GNU GPL v2.0 License — see the [LICENSE](LICENSE) file for details.
