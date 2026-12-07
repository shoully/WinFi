#ifndef UNICODE
#define UNICODE
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#pragma comment(linker, "\"/manifestdependency:type='win32' \
name='Microsoft.Windows.Common-Controls' version='6.0.0.0' \
processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Networking.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Networking.NetworkOperators.h>

#include <algorithm>
#include <cwchar>
#include <optional>
#include <string>
#include <vector>

#include "qrcodegen.hpp"

using namespace winrt;
using namespace Windows::Foundation;
using namespace Windows::Networking;
using namespace Windows::Networking::Connectivity;
using namespace Windows::Networking::NetworkOperators;

namespace {

// Palette (Modern Fluent Light)
constexpr COLORREF COL_CANVAS       = RGB(243, 245, 249);
constexpr COLORREF COL_CARD         = RGB(255, 255, 255);
constexpr COLORREF COL_BORDER       = RGB(226, 232, 240);
constexpr COLORREF COL_INPUT_BORDER = RGB(203, 213, 225);
constexpr COLORREF COL_TEXT_PRIMARY = RGB(15, 23, 42);
constexpr COLORREF COL_TEXT_MUTED   = RGB(100, 116, 139);
constexpr COLORREF COL_ACCENT       = RGB(0, 103, 192);
constexpr COLORREF COL_ACCENT_DARK  = RGB(0, 82, 153);
constexpr COLORREF COL_SUCCESS_BG   = RGB(220, 252, 231);
constexpr COLORREF COL_SUCCESS_DOT  = RGB(22, 163, 74);
constexpr COLORREF COL_SUCCESS_TXT  = RGB(22, 101, 52);
constexpr COLORREF COL_DANGER_BG    = RGB(254, 226, 226);
constexpr COLORREF COL_DANGER_BDR   = RGB(252, 165, 165);
constexpr COLORREF COL_DANGER_TXT   = RGB(220, 38, 38);
constexpr COLORREF COL_NEUTRAL_BG   = RGB(226, 232, 240);
constexpr COLORREF COL_DISABLED_BG  = RGB(241, 245, 249);
constexpr COLORREF COL_DISABLED_TXT = RGB(148, 163, 184);
constexpr COLORREF COL_AMBER_TXT    = RGB(180, 83, 9);

// Control & Menu IDs
constexpr int ID_EDIT_SSID       = 101;
constexpr int ID_EDIT_PASS       = 102;
constexpr int ID_CHK_SHOW_PASS   = 103;
constexpr int ID_CHK_AUTOSTART   = 104;
constexpr int ID_BTN_START       = 105;
constexpr int ID_BTN_STOP        = 106;
constexpr int ID_LIST_DEVICES    = 107;
constexpr int ID_LINK_ABOUT      = 108;
constexpr int ID_LINK_DONATE     = 109;

constexpr int ID_TRAY_SHOW       = 201;
constexpr int ID_TRAY_START      = 202;
constexpr int ID_TRAY_STOP       = 203;
constexpr int ID_TRAY_ABOUT      = 204;
constexpr int ID_TRAY_DONATE     = 205;
constexpr int ID_TRAY_EXIT       = 206;

constexpr UINT WM_TRAYICON       = WM_APP + 1;
constexpr UINT_PTR TIMER_STATUS  = 1;

constexpr wchar_t DONATE_URL[]   = L"https://buymeacoffee.com/ihabahmed";
constexpr wchar_t RUN_REG_KEY[]  = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t RUN_REG_NAME[] = L"WinFi";

enum class StatusKind { Neutral, Active, Error };

struct DeviceItem {
    std::wstring name;
    std::wstring mac;
    bool operator==(const DeviceItem& o) const { return name == o.name && mac == o.mac; }
};

// UI Handles & GDI Resources
HWND g_hwndMain        = nullptr;
HWND g_hwndSSID        = nullptr;
HWND g_hwndPass        = nullptr;
HWND g_hwndShowPass    = nullptr;
HWND g_hwndAutoStart   = nullptr;
HWND g_hwndStart       = nullptr;
HWND g_hwndStop        = nullptr;
HWND g_hwndDevicesList = nullptr;
HWND g_hwndAbout       = nullptr;
HWND g_hwndSep         = nullptr;
HWND g_hwndDonate      = nullptr;
HWND g_hwndTrayHint    = nullptr;

HFONT  g_fontTitle     = nullptr;
HFONT  g_fontSection   = nullptr;
HFONT  g_fontLabel     = nullptr;
HFONT  g_fontInput     = nullptr;
HFONT  g_fontButton    = nullptr;
HFONT  g_fontSmall     = nullptr;
HFONT  g_fontMono      = nullptr;
HFONT  g_fontLink      = nullptr;

HBRUSH g_brushCanvas   = nullptr;
HBRUSH g_brushWhite    = nullptr;
HICON  g_appIcon       = nullptr;

NOTIFYICONDATAW g_nid  = {};
bool g_trayAdded       = false;
bool g_trayTipShown    = false;
bool g_allowExit       = false;
bool g_hotspotActive   = false;
bool g_demoMode        = false;

int g_dpi = 96;
bool g_isUpdatingInputs = false;
std::wstring g_statusText = L"Checking...";
StatusKind   g_statusKind = StatusKind::Neutral;
std::optional<qrcodegen::QrCode> g_qrCode;
std::vector<DeviceItem> g_devices;

// DPI scaling helper
int S(int px) {
    return MulDiv(px, g_dpi, 96);
}

// Convert UTF-16 wstring to UTF-8 string
std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 0) return {};
    std::string utf8(static_cast<size_t>(sizeNeeded), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), utf8.data(), sizeNeeded, nullptr, nullptr);
    return utf8;
}

// Escape special characters in Wi-Fi QR payload (\, ;, ,, ", :)
std::string EscapeWifiField(const std::string& input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        if (c == '\\' || c == ';' || c == ',' || c == '"' || c == ':') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

std::wstring GetControlText(HWND hwnd) {
    int len = GetWindowTextLengthW(hwnd);
    if (len <= 0) return {};
    std::wstring text(static_cast<size_t>(len) + 1, L'\0');
    int copied = GetWindowTextW(hwnd, text.data(), len + 1);
    text.resize(static_cast<size_t>(std::max(0, copied)));
    return text;
}

// Create a crisp procedural 32x32 Wi-Fi app icon
HICON CreateAppIcon() {
    const int size = 32;
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);

    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = size;
    bmi.bmiHeader.biHeight = -size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP colorBmp = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HBITMAP maskBmp = CreateBitmap(size, size, 1, 1, nullptr);

    HGDIOBJ oldBmp = SelectObject(memDc, colorBmp);

    // Blue rounded square background
    HBRUSH bgBrush = CreateSolidBrush(COL_ACCENT);
    HPEN noPen = CreatePen(PS_NULL, 0, 0);
    SelectObject(memDc, bgBrush);
    SelectObject(memDc, noPen);
    RoundRect(memDc, 0, 0, size, size, 9, 9);
    DeleteObject(bgBrush);
    DeleteObject(noPen);

    // White Wi-Fi arcs
    HPEN arcPen = CreatePen(PS_SOLID, 3, RGB(255, 255, 255));
    SelectObject(memDc, arcPen);
    Arc(memDc, 5, 7, 27, 29, 25, 13, 7, 13);
    Arc(memDc, 9, 12, 23, 26, 22, 16, 10, 16);
    DeleteObject(arcPen);

    // Bottom dot
    HBRUSH dotBrush = CreateSolidBrush(RGB(255, 255, 255));
    HPEN dotPen = CreatePen(PS_NULL, 0, 0);
    SelectObject(memDc, dotBrush);
    SelectObject(memDc, dotPen);
    Ellipse(memDc, 13, 21, 19, 27);
    DeleteObject(dotBrush);
    DeleteObject(dotPen);

    SelectObject(memDc, oldBmp);
    DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);

    ICONINFO ii = {};
    ii.fIcon = TRUE;
    ii.hbmColor = colorBmp;
    ii.hbmMask = maskBmp;
    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(colorBmp);
    DeleteObject(maskBmp);
    return icon ? icon : LoadIconW(nullptr, IDI_APPLICATION);
}

void InvalidateHeader() {
    if (g_hwndMain) {
        RECT r = { 0, 0, S(620), S(58) };
        InvalidateRect(g_hwndMain, &r, FALSE);
    }
}

void InvalidateDevicesHeader() {
    if (g_hwndMain) {
        RECT r = { S(24), S(326), S(596), S(368) };
        InvalidateRect(g_hwndMain, &r, FALSE);
    }
}

void SetStatus(const std::wstring& text, StatusKind kind = StatusKind::Neutral) {
    if (g_statusText != text || g_statusKind != kind) {
        g_statusText = text;
        g_statusKind = kind;
        InvalidateHeader();
    }
}

// Auto-start registry helpers (HKCU\...\Run)
bool IsAutoStartEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_REG_KEY, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    bool exists = (RegQueryValueExW(hKey, RUN_REG_NAME, nullptr, &type, nullptr, &size) == ERROR_SUCCESS);
    RegCloseKey(hKey);
    return exists;
}

bool SetAutoStartEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_REG_KEY, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = false;
    if (enable) {
        wchar_t exePath[MAX_PATH] = {};
        DWORD len = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        if (len > 0 && len < MAX_PATH) {
            std::wstring cmd = L"\"" + std::wstring(exePath) + L"\" --minimized";
            DWORD bytes = static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t));
            ok = (RegSetValueExW(hKey, RUN_REG_NAME, 0, REG_SZ,
                reinterpret_cast<const BYTE*>(cmd.c_str()), bytes) == ERROR_SUCCESS);
        }
    } else {
        LONG res = RegDeleteValueW(hKey, RUN_REG_NAME);
        ok = (res == ERROR_SUCCESS || res == ERROR_FILE_NOT_FOUND);
    }
    RegCloseKey(hKey);
    return ok;
}

// System Tray helpers
void AddTrayIcon(HWND hwnd) {
    g_nid = {};
    g_nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = g_appIcon ? g_appIcon : LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(g_nid.szTip, L"Win-Fi Hotspot Manager", _TRUNCATE);
    g_trayAdded = (Shell_NotifyIconW(NIM_ADD, &g_nid) != FALSE);
}

void RemoveTrayIcon() {
    if (g_trayAdded) {
        Shell_NotifyIconW(NIM_DELETE, &g_nid);
        g_trayAdded = false;
    }
}

void UpdateTrayTooltip(const std::wstring& tip) {
    if (!g_trayAdded) return;
    NOTIFYICONDATAW nid = g_nid;
    nid.uFlags = NIF_TIP;
    wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void ShowTrayNotification(const std::wstring& title, const std::wstring& message) {
    if (!g_trayAdded) return;
    NOTIFYICONDATAW nid = g_nid;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    wcsncpy_s(nid.szInfoTitle, title.c_str(), _TRUNCATE);
    wcsncpy_s(nid.szInfo, message.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void RestoreFromTray(HWND hwnd) {
    ShowWindow(hwnd, SW_RESTORE);
    SetForegroundWindow(hwnd);
}

void ShowAboutDialog(HWND hwnd) {
    int choice = MessageBoxW(
        hwnd,
        L"Win-Fi — Windows Hotspot & QR Share\n\n"
        L"Turn your Windows PC into a Wi-Fi hotspot and connect your phone\n"
        L"in seconds by scanning a QR code.\n\n"
        L"Created by: Ihab Ahmed\n"
        L"GitHub: https://github.com/shoully/WinFi\n"
        L"Support: https://buymeacoffee.com/ihabahmed\n"
        L"License: GNU GPL v2.0\n\n"
        L"Would you like to open the Buy Me a Coffee page to support this project?",
        L"About Win-Fi",
        MB_YESNO | MB_ICONINFORMATION
    );
    if (choice == IDYES) {
        ShellExecuteW(hwnd, L"open", DONATE_URL, nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void ShowTrayContextMenu(HWND hwnd) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, ID_TRAY_SHOW, L"Show Win-Fi && QR Code");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_hotspotActive ? MF_GRAYED : MF_ENABLED), ID_TRAY_START, L"Start Hotspot");
    AppendMenuW(menu, MF_STRING | (g_hotspotActive ? MF_ENABLED : MF_GRAYED), ID_TRAY_STOP, L"Stop Hotspot");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_ABOUT, L"About Win-Fi");
    AppendMenuW(menu, MF_STRING, ID_TRAY_DONATE, L"Buy Me a Coffee");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Exit");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    PostMessageW(hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

RECT GetQrCardRect() {
    return { S(348), S(60), S(596), S(312) };
}

void RebuildQrCode() {
    std::wstring ssid = GetControlText(g_hwndSSID);
    std::wstring pass = GetControlText(g_hwndPass);

    if (ssid.empty() || pass.size() < 8) {
        g_qrCode.reset();
    } else {
        std::string payload = "WIFI:T:WPA;S:" + EscapeWifiField(WideToUtf8(ssid))
                            + ";P:" + EscapeWifiField(WideToUtf8(pass)) + ";;";
        try {
            g_qrCode = qrcodegen::QrCode::encodeText(payload.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
        } catch (...) {
            g_qrCode.reset();
        }
    }

    if (g_hwndMain) {
        RECT qrRect = GetQrCardRect();
        InvalidateRect(g_hwndMain, &qrRect, FALSE);
    }
}

void UpdateButtonStates(bool isActive) {
    g_hotspotActive = isActive;
    EnableWindow(g_hwndStart, isActive ? FALSE : TRUE);
    EnableWindow(g_hwndStop, isActive ? TRUE : FALSE);
    InvalidateRect(g_hwndStart, nullptr, FALSE);
    InvalidateRect(g_hwndStop, nullptr, FALSE);
}

void UpdateConnectedDevicesUI(const std::vector<DeviceItem>& devices) {
    if (devices == g_devices && SendMessageW(g_hwndDevicesList, LB_GETCOUNT, 0, 0) > 0) {
        return;
    }
    g_devices = devices;
    InvalidateDevicesHeader();

    if (g_hwndDevicesList) {
        SendMessageW(g_hwndDevicesList, LB_RESETCONTENT, 0, 0);
        if (g_devices.empty()) {
            SendMessageW(g_hwndDevicesList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L""));
        } else {
            for (const auto& d : g_devices) {
                SendMessageW(g_hwndDevicesList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(d.name.c_str()));
            }
        }
        InvalidateRect(g_hwndDevicesList, nullptr, TRUE);
    }
}

// Refresh live status, connected devices, and optionally load existing SSID/password on startup
void RefreshHotspotState(bool loadCredentials) {
    try {
        ConnectionProfile profile = NetworkInformation::GetInternetConnectionProfile();
        if (!profile) {
            SetStatus(L"No internet connection", StatusKind::Error);
            UpdateButtonStates(false);
            UpdateConnectedDevicesUI({});
            UpdateTrayTooltip(L"Win-Fi  —  No internet");
            return;
        }

        TetheringCapability capability =
            NetworkOperatorTetheringManager::GetTetheringCapabilityFromConnectionProfile(profile);
        if (capability != TetheringCapability::Enabled) {
            SetStatus(L"Hotspot unavailable", StatusKind::Error);
            g_hotspotActive = false;
            EnableWindow(g_hwndStart, FALSE);
            EnableWindow(g_hwndStop, FALSE);
            InvalidateRect(g_hwndStart, nullptr, FALSE);
            InvalidateRect(g_hwndStop, nullptr, FALSE);
            UpdateConnectedDevicesUI({});
            UpdateTrayTooltip(L"Win-Fi  —  Hotspot unavailable");
            return;
        }

        NetworkOperatorTetheringManager manager =
            NetworkOperatorTetheringManager::CreateFromConnectionProfile(profile);

        if (loadCredentials) {
            auto config = manager.GetCurrentAccessPointConfiguration();
            std::wstring currentSsid(config.Ssid().c_str());
            std::wstring currentPass(config.Passphrase().c_str());

            g_isUpdatingInputs = true;
            if (!currentSsid.empty()) {
                SetWindowTextW(g_hwndSSID, currentSsid.c_str());
            }
            if (currentPass.size() >= 8) {
                SetWindowTextW(g_hwndPass, currentPass.c_str());
            }
            g_isUpdatingInputs = false;
            RebuildQrCode();
        }

        auto state = manager.TetheringOperationalState();
        if (state == TetheringOperationalState::On) {
            std::vector<DeviceItem> deviceEntries;
            auto clients = manager.GetTetheringClients();
            for (auto const& client : clients) {
                std::wstring mac(client.MacAddress().c_str());
                std::wstring name;
                auto hosts = client.HostNames();
                if (hosts && hosts.Size() > 0) {
                    name = hosts.GetAt(0).DisplayName().c_str();
                }
                if (name.empty()) name = L"Connected Device";
                deviceEntries.push_back({ name, mac });
            }

            uint32_t count = manager.ClientCount();
            std::wstring deviceLabel = (count == 1) ? L"1 device connected" : (std::to_wstring(count) + L" devices connected");
            SetStatus(L"Active  •  " + deviceLabel, StatusKind::Active);
            UpdateButtonStates(true);
            UpdateConnectedDevicesUI(deviceEntries);
            UpdateTrayTooltip(L"Win-Fi  —  Active (" + deviceLabel + L")");
        } else if (state == TetheringOperationalState::InTransition) {
            SetStatus(L"Updating hotspot...", StatusKind::Neutral);
        } else {
            SetStatus(L"Hotspot Off", StatusKind::Neutral);
            UpdateButtonStates(false);
            UpdateConnectedDevicesUI({});
            UpdateTrayTooltip(L"Win-Fi  —  Stopped");
        }
    } catch (winrt::hresult_error const& ex) {
        SetStatus(std::wstring(ex.message().c_str()), StatusKind::Error);
    }
}

// Start or stop Windows Mobile Hotspot
void HandleHotspot(bool start) {
    try {
        ConnectionProfile profile = NetworkInformation::GetInternetConnectionProfile();
        if (!profile) {
            SetStatus(L"No internet connection", StatusKind::Error);
            return;
        }

        TetheringCapability capability =
            NetworkOperatorTetheringManager::GetTetheringCapabilityFromConnectionProfile(profile);
        if (capability != TetheringCapability::Enabled) {
            SetStatus(L"Hotspot blocked or unsupported", StatusKind::Error);
            return;
        }

        NetworkOperatorTetheringManager manager =
            NetworkOperatorTetheringManager::CreateFromConnectionProfile(profile);

        if (start) {
            std::wstring ssid = GetControlText(g_hwndSSID);
            std::wstring pass = GetControlText(g_hwndPass);

            if (ssid.empty()) {
                SetStatus(L"Enter a network name", StatusKind::Error);
                return;
            }
            if (pass.size() < 8) {
                SetStatus(L"Password must be 8+ chars", StatusKind::Error);
                return;
            }

            EnableWindow(g_hwndStart, FALSE);
            EnableWindow(g_hwndStop, FALSE);
            InvalidateRect(g_hwndStart, nullptr, FALSE);
            InvalidateRect(g_hwndStop, nullptr, FALSE);

            SetStatus(L"Starting hotspot...", StatusKind::Neutral);
            NetworkOperatorTetheringAccessPointConfiguration config = manager.GetCurrentAccessPointConfiguration();
            config.Ssid(ssid);
            config.Passphrase(pass);
            manager.ConfigureAccessPointAsync(config).get();

            auto result = manager.StartTetheringAsync().get();
            if (result.Status() == TetheringOperationStatus::Success) {
                RebuildQrCode();
                RefreshHotspotState(false);
                ShowTrayNotification(L"Hotspot Active", L"Network \"" + ssid + L"\" is now sharing internet.");
            } else {
                SetStatus(L"Failed to start hotspot", StatusKind::Error);
                UpdateButtonStates(false);
            }
        } else {
            EnableWindow(g_hwndStart, FALSE);
            EnableWindow(g_hwndStop, FALSE);
            InvalidateRect(g_hwndStart, nullptr, FALSE);
            InvalidateRect(g_hwndStop, nullptr, FALSE);

            SetStatus(L"Stopping hotspot...", StatusKind::Neutral);
            auto result = manager.StopTetheringAsync().get();
            if (result.Status() == TetheringOperationStatus::Success) {
                RefreshHotspotState(false);
                ShowTrayNotification(L"Hotspot Stopped", L"Mobile Hotspot has been turned off.");
            } else {
                SetStatus(L"Failed to stop hotspot", StatusKind::Error);
                UpdateButtonStates(true);
            }
        }
    } catch (winrt::hresult_error const& ex) {
        SetStatus(std::wstring(ex.message().c_str()), StatusKind::Error);
        RefreshHotspotState(false);
    }
}

void DrawRoundedCard(HDC hdc, RECT r, int radius, COLORREF fill, COLORREF border) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ oldB = SelectObject(hdc, brush);
    HGDIOBJ oldP = SelectObject(hdc, pen);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(hdc, oldP);
    SelectObject(hdc, oldB);
    DeleteObject(pen);
    DeleteObject(brush);
}

void PaintWindow(HWND hwnd, HDC targetDc) {
    RECT client;
    GetClientRect(hwnd, &client);
    int width = client.right - client.left;
    int height = client.bottom - client.top;

    // Double-buffered painting for zero flicker
    HDC hdc = CreateCompatibleDC(targetDc);
    HBITMAP memBmp = CreateCompatibleBitmap(targetDc, width, height);
    HGDIOBJ oldBmp = SelectObject(hdc, memBmp);

    FillRect(hdc, &client, g_brushCanvas);
    SetBkMode(hdc, TRANSPARENT);

    // 1. Header: Title + Subtitle
    HGDIOBJ oldFont = SelectObject(hdc, g_fontTitle);
    SetTextColor(hdc, COL_TEXT_PRIMARY);
    RECT titleRect = { S(24), S(16), S(120), S(46) };
    DrawTextW(hdc, L"Win-Fi", -1, &titleRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, g_fontSmall);
    SetTextColor(hdc, COL_TEXT_MUTED);
    RECT subRect = { S(96), S(19), S(280), S(46) };
    DrawTextW(hdc, L"Hotspot & QR Share", -1, &subRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // Status Pill Badge (right-aligned in header)
    COLORREF pillBg  = (g_statusKind == StatusKind::Active) ? COL_SUCCESS_BG
                     : (g_statusKind == StatusKind::Error)  ? COL_DANGER_BG : COL_NEUTRAL_BG;
    COLORREF pillDot = (g_statusKind == StatusKind::Active) ? COL_SUCCESS_DOT
                     : (g_statusKind == StatusKind::Error)  ? COL_DANGER_TXT : COL_TEXT_MUTED;
    COLORREF pillTxt = (g_statusKind == StatusKind::Active) ? COL_SUCCESS_TXT
                     : (g_statusKind == StatusKind::Error)  ? COL_DANGER_TXT : COL_TEXT_PRIMARY;

    SelectObject(hdc, g_fontLabel);
    SIZE textSize = {};
    GetTextExtentPoint32W(hdc, g_statusText.c_str(), static_cast<int>(g_statusText.size()), &textSize);
    int pillW = std::min(S(310), static_cast<int>(textSize.cx) + S(48));
    int pillH = S(28);
    RECT pillRect = { S(596) - pillW, S(17), S(596), S(17) + pillH };
    DrawRoundedCard(hdc, pillRect, pillH, pillBg, pillBg);

    HBRUSH dotBrush = CreateSolidBrush(pillDot);
    HPEN noPen = CreatePen(PS_NULL, 0, 0);
    HGDIOBJ oldB = SelectObject(hdc, dotBrush);
    HGDIOBJ oldP = SelectObject(hdc, noPen);
    int dotSize = S(8);
    int dotX = pillRect.left + S(12);
    int dotY = pillRect.top + (pillH - dotSize) / 2;
    Ellipse(hdc, dotX, dotY, dotX + dotSize, dotY + dotSize);
    SelectObject(hdc, oldP);
    SelectObject(hdc, oldB);
    DeleteObject(dotBrush);
    DeleteObject(noPen);

    SetTextColor(hdc, pillTxt);
    RECT pillTextRect = { dotX + dotSize + S(7), pillRect.top, pillRect.right - S(10), pillRect.bottom };
    DrawTextW(hdc, g_statusText.c_str(), -1, &pillTextRect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    // 2. Left Card: Hotspot Settings
    RECT leftCard = { S(24), S(60), S(332), S(312) };
    DrawRoundedCard(hdc, leftCard, S(14), COL_CARD, COL_BORDER);

    SelectObject(hdc, g_fontLabel);
    SetTextColor(hdc, COL_TEXT_MUTED);
    RECT lblSsid = { S(42), S(76), S(314), S(94) };
    DrawTextW(hdc, L"NETWORK NAME (SSID)", -1, &lblSsid, DT_LEFT | DT_SINGLELINE);

    RECT ssidBox = { S(42), S(96), S(314), S(130) };
    DrawRoundedCard(hdc, ssidBox, S(8), COL_CARD, COL_INPUT_BORDER);

    RECT lblPass = { S(42), S(142), S(314), S(160) };
    DrawTextW(hdc, L"PASSWORD (MIN 8 CHARS)", -1, &lblPass, DT_LEFT | DT_SINGLELINE);

    RECT passBox = { S(42), S(162), S(314), S(196) };
    DrawRoundedCard(hdc, passBox, S(8), COL_CARD, COL_INPUT_BORDER);

    // 3. Right Card: QR Code Share
    RECT qrCard = GetQrCardRect();
    DrawRoundedCard(hdc, qrCard, S(14), COL_CARD, COL_BORDER);

    if (g_qrCode.has_value()) {
        const auto& qr = *g_qrCode;
        int qrSize = qr.getSize();
        int quietModules = 2;
        int totalModules = qrSize + quietModules * 2;

        int availW = (qrCard.right - qrCard.left) - S(36);
        int availH = S(204);
        int availSize = std::min(availW, availH);
        int modulePx = std::max(1, availSize / totalModules);
        int drawnSize = modulePx * totalModules;

        int originX = qrCard.left + ((qrCard.right - qrCard.left) - drawnSize) / 2;
        int originY = qrCard.top + S(12) + (availH - drawnSize) / 2;

        HBRUSH qrBrush = CreateSolidBrush(COL_TEXT_PRIMARY);
        for (int y = 0; y < qrSize; ++y) {
            for (int x = 0; x < qrSize; ++x) {
                if (qr.getModule(x, y)) {
                    RECT cell = {
                        originX + (x + quietModules) * modulePx,
                        originY + (y + quietModules) * modulePx,
                        originX + (x + quietModules + 1) * modulePx,
                        originY + (y + quietModules + 1) * modulePx
                    };
                    FillRect(hdc, &cell, qrBrush);
                }
            }
        }
        DeleteObject(qrBrush);
    } else {
        SelectObject(hdc, g_fontSmall);
        SetTextColor(hdc, COL_TEXT_MUTED);
        RECT emptyQr = { qrCard.left + S(18), qrCard.top + S(30), qrCard.right - S(18), qrCard.bottom - S(40) };
        DrawTextW(hdc, L"Enter a network name and\nan 8+ character password\nto generate a Wi-Fi QR code.",
                  -1, &emptyQr, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
    }

    SelectObject(hdc, g_fontSmall);
    SetTextColor(hdc, COL_TEXT_MUTED);
    RECT qrCap = { qrCard.left + S(8), qrCard.bottom - S(30), qrCard.right - S(8), qrCard.bottom - S(8) };
    DrawTextW(hdc, L"Scan with phone camera to connect", -1, &qrCap, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // 4. Bottom Card: Connected Devices
    RECT devCard = { S(24), S(326), S(596), S(464) };
    DrawRoundedCard(hdc, devCard, S(14), COL_CARD, COL_BORDER);

    SelectObject(hdc, g_fontSection);
    SetTextColor(hdc, COL_TEXT_PRIMARY);
    RECT devTitle = { S(42), S(338), S(200), S(362) };
    DrawTextW(hdc, L"Connected Devices", -1, &devTitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    // Small count pill badge next to "Connected Devices"
    std::wstring countStr = std::to_wstring(g_devices.size());
    SelectObject(hdc, g_fontLabel);
    SIZE cntSize = {};
    GetTextExtentPoint32W(hdc, countStr.c_str(), static_cast<int>(countStr.size()), &cntSize);
    int badgeW = std::max(S(24), static_cast<int>(cntSize.cx) + S(14));
    RECT cntPill = { S(178), S(340), S(178) + badgeW, S(360) };
    DrawRoundedCard(hdc, cntPill, S(18), RGB(239, 246, 255), RGB(191, 219, 254));
    SetTextColor(hdc, COL_ACCENT);
    DrawTextW(hdc, countStr.c_str(), -1, &cntPill, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Subtle divider inside Connected Devices card
    HPEN divPen = CreatePen(PS_SOLID, 1, RGB(241, 245, 249));
    HGDIOBJ oldDivP = SelectObject(hdc, divPen);
    MoveToEx(hdc, S(42), S(366), nullptr);
    LineTo(hdc, S(578), S(366));
    SelectObject(hdc, oldDivP);
    DeleteObject(divPen);

    SelectObject(hdc, oldFont);

    BitBlt(targetDc, 0, 0, width, height, hdc, 0, 0, SRCCOPY);
    SelectObject(hdc, oldBmp);
    DeleteObject(memBmp);
    DeleteDC(hdc);
}

void DrawOwnerButton(const DRAWITEMSTRUCT* dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool isStart   = (dis->CtlID == ID_BTN_START);
    bool isDisabled = ((dis->itemState & ODS_DISABLED) != 0);
    bool isPressed  = ((dis->itemState & ODS_SELECTED) != 0);

    // Paint card background behind rounded corners
    FillRect(hdc, &rc, g_brushWhite);

    COLORREF fill, border, textCol;
    if (isDisabled) {
        fill    = COL_DISABLED_BG;
        border  = COL_BORDER;
        textCol = COL_DISABLED_TXT;
    } else if (isStart) {
        fill    = isPressed ? COL_ACCENT_DARK : COL_ACCENT;
        border  = fill;
        textCol = RGB(255, 255, 255);
    } else {
        fill    = isPressed ? RGB(254, 202, 202) : COL_DANGER_BG;
        border  = COL_DANGER_BDR;
        textCol = COL_DANGER_TXT;
    }

    DrawRoundedCard(hdc, rc, S(8), fill, border);

    wchar_t text[64] = {};
    GetWindowTextW(dis->hwndItem, text, 64);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textCol);
    HGDIOBJ oldFont = SelectObject(hdc, g_fontButton);
    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
}

void DrawDeviceListItem(const DRAWITEMSTRUCT* dis) {
    if (dis->itemID == static_cast<UINT>(-1)) return;

    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    FillRect(hdc, &rc, g_brushWhite);
    SetBkMode(hdc, TRANSPARENT);

    if (g_devices.empty()) {
        HGDIOBJ oldFont = SelectObject(hdc, g_fontSmall);
        SetTextColor(hdc, COL_TEXT_MUTED);
        DrawTextW(hdc, L"No devices connected yet — scan the QR code to join",
                  -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(hdc, oldFont);
        return;
    }

    if (dis->itemID >= g_devices.size()) return;
    const auto& dev = g_devices[dis->itemID];

    // Subtle zebra/row separator
    if (dis->itemID % 2 == 1) {
        HBRUSH altBrush = CreateSolidBrush(RGB(248, 250, 252));
        FillRect(hdc, &rc, altBrush);
        DeleteObject(altBrush);
    }

    // Green active dot
    HBRUSH dotBrush = CreateSolidBrush(COL_SUCCESS_DOT);
    HPEN noPen = CreatePen(PS_NULL, 0, 0);
    HGDIOBJ oldB = SelectObject(hdc, dotBrush);
    HGDIOBJ oldP = SelectObject(hdc, noPen);
    int dotSize = S(7);
    int dotX = rc.left + S(6);
    int dotY = rc.top + ((rc.bottom - rc.top) - dotSize) / 2;
    Ellipse(hdc, dotX, dotY, dotX + dotSize, dotY + dotSize);
    SelectObject(hdc, oldP);
    SelectObject(hdc, oldB);
    DeleteObject(dotBrush);
    DeleteObject(noPen);

    // Hostname on left
    HGDIOBJ oldFont = SelectObject(hdc, g_fontButton);
    SetTextColor(hdc, COL_TEXT_PRIMARY);
    RECT nameRc = { dotX + dotSize + S(10), rc.top, rc.right - S(170), rc.bottom };
    DrawTextW(hdc, dev.name.c_str(), -1, &nameRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    // MAC address on right in monospace
    SelectObject(hdc, g_fontMono);
    SetTextColor(hdc, COL_TEXT_MUTED);
    RECT macRc = { rc.right - S(165), rc.top, rc.right - S(8), rc.bottom };
    DrawTextW(hdc, dev.mac.c_str(), -1, &macRc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, oldFont);
}

void ApplyFont(HWND hwnd, HFONT font) {
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
        case WM_CREATE: {
            g_hwndMain = hwnd;
            HDC hdc = GetDC(hwnd);
            g_dpi = GetDeviceCaps(hdc, LOGPIXELSX);
            ReleaseDC(hwnd, hdc);

            // Blend Windows 11 title bar seamlessly with canvas color
            constexpr DWORD DWMWA_CAPTION_COLOR_VAL = 35;
            COLORREF captionCol = COL_CANVAS;
            DwmSetWindowAttribute(hwnd, DWMWA_CAPTION_COLOR_VAL, &captionCol, sizeof(captionCol));

            g_appIcon = CreateAppIcon();
            SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(g_appIcon));
            SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(g_appIcon));

            g_brushCanvas = CreateSolidBrush(COL_CANVAS);
            g_brushWhite  = CreateSolidBrush(COL_CARD);

            g_fontTitle = CreateFontW(-S(21), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontSection = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontLabel = CreateFontW(-S(11), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontInput = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontButton = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontSmall = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontMono = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                FIXED_PITCH | FF_MODERN, L"Consolas");
            g_fontLink = CreateFontW(-S(12), 0, 0, 0, FW_SEMIBOLD, FALSE, TRUE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            // Borderless inputs inside painted rounded boxes
            g_hwndSSID = CreateWindowW(L"EDIT", L"WinFi_Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
                S(52), S(103), S(252), S(20), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_SSID)), nullptr, nullptr);
            ApplyFont(g_hwndSSID, g_fontInput);

            g_hwndPass = CreateWindowW(L"EDIT", L"password123",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
                S(52), S(169), S(252), S(20), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_PASS)), nullptr, nullptr);
            ApplyFont(g_hwndPass, g_fontInput);

            g_hwndShowPass = CreateWindowW(L"BUTTON", L"Show password",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
                S(42), S(208), S(122), S(22), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CHK_SHOW_PASS)), nullptr, nullptr);
            ApplyFont(g_hwndShowPass, g_fontSmall);

            g_hwndAutoStart = CreateWindowW(L"BUTTON", L"Start with Windows",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
                S(172), S(208), S(142), S(22), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CHK_AUTOSTART)), nullptr, nullptr);
            ApplyFont(g_hwndAutoStart, g_fontSmall);
            SendMessageW(g_hwndAutoStart, BM_SETCHECK, IsAutoStartEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);

            // Owner-drawn rounded buttons
            g_hwndStart = CreateWindowW(L"BUTTON", L"Start Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_OWNERDRAW,
                S(42), S(246), S(130), S(40), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_START)), nullptr, nullptr);

            g_hwndStop = CreateWindowW(L"BUTTON", L"Stop Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_OWNERDRAW,
                S(184), S(246), S(130), S(40), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_STOP)), nullptr, nullptr);

            // Owner-drawn Connected Devices listbox inside bottom card
            g_hwndDevicesList = CreateWindowW(L"LISTBOX", nullptr,
                WS_VISIBLE | WS_CHILD | WS_VSCROLL | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | LBS_NOSEL,
                S(42), S(372), S(536), S(82), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST_DEVICES)), nullptr, nullptr);

            // Footer links
            g_hwndAbout = CreateWindowW(L"STATIC", L"About",
                WS_VISIBLE | WS_CHILD | SS_NOTIFY,
                S(24), S(478), S(44), S(22), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LINK_ABOUT)), nullptr, nullptr);
            ApplyFont(g_hwndAbout, g_fontLink);

            g_hwndSep = CreateWindowW(L"STATIC", L"•",
                WS_VISIBLE | WS_CHILD | SS_CENTER,
                S(70), S(478), S(14), S(22), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(g_hwndSep, g_fontSmall);

            g_hwndDonate = CreateWindowW(L"STATIC", L"Buy Me a Coffee",
                WS_VISIBLE | WS_CHILD | SS_NOTIFY,
                S(88), S(478), S(135), S(22), hwnd,
                reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LINK_DONATE)), nullptr, nullptr);
            ApplyFont(g_hwndDonate, g_fontLink);

            g_hwndTrayHint = CreateWindowW(L"STATIC", L"Closing minimizes to system tray",
                WS_VISIBLE | WS_CHILD | SS_RIGHT,
                S(340), S(478), S(256), S(22), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(g_hwndTrayHint, g_fontSmall);

            AddTrayIcon(hwnd);
            if (g_demoMode) {
                g_isUpdatingInputs = true;
                SetWindowTextW(g_hwndSSID, L"WinFi_Hotspot");
                SetWindowTextW(g_hwndPass, L"MySecurePass2026");
                g_isUpdatingInputs = false;
                RebuildQrCode();
                SetStatus(L"Active  •  2 devices connected", StatusKind::Active);
                UpdateButtonStates(true);
                UpdateConnectedDevicesUI({
                    { L"iPhone-15-Pro",    L"A4:83:E7:2F:91:0C" },
                    { L"Galaxy-S24-Ultra", L"D8:50:E6:4B:12:AF" }
                });
            } else {
                RebuildQrCode();
                RefreshHotspotState(true);
                SetTimer(hwnd, TIMER_STATUS, 3000, nullptr);
            }
            return 0;
        }

        case WM_MEASUREITEM: {
            auto* mis = reinterpret_cast<MEASUREITEMSTRUCT*>(lParam);
            if (mis->CtlID == ID_LIST_DEVICES) {
                mis->itemHeight = S(28);
                return TRUE;
            }
            break;
        }

        case WM_DRAWITEM: {
            const auto* dis = reinterpret_cast<const DRAWITEMSTRUCT*>(lParam);
            if (dis->CtlType == ODT_BUTTON) {
                DrawOwnerButton(dis);
                return TRUE;
            }
            if (dis->CtlType == ODT_LISTBOX && dis->CtlID == ID_LIST_DEVICES) {
                DrawDeviceListItem(dis);
                return TRUE;
            }
            break;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);

            if ((id == ID_BTN_START && code == BN_CLICKED) || id == ID_TRAY_START) {
                HandleHotspot(true);
            } else if ((id == ID_BTN_STOP && code == BN_CLICKED) || id == ID_TRAY_STOP) {
                HandleHotspot(false);
            } else if (id == ID_TRAY_SHOW) {
                RestoreFromTray(hwnd);
            } else if (id == ID_TRAY_EXIT) {
                g_allowExit = true;
                DestroyWindow(hwnd);
            } else if (id == ID_CHK_SHOW_PASS && code == BN_CLICKED) {
                bool show = (SendMessageW(g_hwndShowPass, BM_GETCHECK, 0, 0) == BST_CHECKED);
                SendMessageW(g_hwndPass, EM_SETPASSWORDCHAR, show ? 0 : L'•', 0);
                InvalidateRect(g_hwndPass, nullptr, TRUE);
            } else if (id == ID_CHK_AUTOSTART && code == BN_CLICKED) {
                bool wantAutoStart = (SendMessageW(g_hwndAutoStart, BM_GETCHECK, 0, 0) == BST_CHECKED);
                if (!SetAutoStartEnabled(wantAutoStart)) {
                    SendMessageW(g_hwndAutoStart, BM_SETCHECK, wantAutoStart ? BST_UNCHECKED : BST_CHECKED, 0);
                    SetStatus(L"Could not update startup setting", StatusKind::Error);
                }
            } else if ((id == ID_EDIT_SSID || id == ID_EDIT_PASS) && code == EN_CHANGE) {
                if (!g_isUpdatingInputs) {
                    RebuildQrCode();
                }
            } else if ((id == ID_LINK_ABOUT && code == STN_CLICKED) || id == ID_TRAY_ABOUT) {
                ShowAboutDialog(hwnd);
            } else if ((id == ID_LINK_DONATE && code == STN_CLICKED) || id == ID_TRAY_DONATE) {
                ShellExecuteW(hwnd, L"open", DONATE_URL, nullptr, nullptr, SW_SHOWNORMAL);
            }
            return 0;
        }

        case WM_TRAYICON: {
            if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
                RestoreFromTray(hwnd);
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                ShowTrayContextMenu(hwnd);
            }
            return 0;
        }

        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED && g_trayAdded) {
                ShowWindow(hwnd, SW_HIDE);
                return 0;
            }
            break;

        case WM_CLOSE:
            if (!g_allowExit && g_trayAdded) {
                ShowWindow(hwnd, SW_HIDE);
                if (!g_trayTipShown) {
                    g_trayTipShown = true;
                    ShowTrayNotification(L"Win-Fi is still running",
                        L"Click the tray icon to show the QR code, or right-click to exit.");
                }
                return 0;
            }
            DestroyWindow(hwnd);
            return 0;

        case WM_TIMER:
            if (wParam == TIMER_STATUS) {
                RefreshHotspotState(false);
            }
            return 0;

        case WM_CTLCOLOREDIT: {
            HDC hdcEdit = reinterpret_cast<HDC>(wParam);
            SetBkColor(hdcEdit, COL_CARD);
            SetTextColor(hdcEdit, COL_TEXT_PRIMARY);
            return reinterpret_cast<INT_PTR>(g_brushWhite);
        }

        case WM_CTLCOLORLISTBOX: {
            HDC hdcLb = reinterpret_cast<HDC>(wParam);
            SetBkColor(hdcLb, COL_CARD);
            return reinterpret_cast<INT_PTR>(g_brushWhite);
        }

        case WM_CTLCOLORSTATIC: {
            HDC hdcStatic = reinterpret_cast<HDC>(wParam);
            HWND hwndCtrl = reinterpret_cast<HWND>(lParam);

            // Checkboxes inside the white Left Card
            if (hwndCtrl == g_hwndShowPass || hwndCtrl == g_hwndAutoStart) {
                SetBkColor(hdcStatic, COL_CARD);
                SetTextColor(hdcStatic, COL_TEXT_PRIMARY);
                return reinterpret_cast<INT_PTR>(g_brushWhite);
            }

            // Footer controls on canvas background
            SetBkColor(hdcStatic, COL_CANVAS);
            if (hwndCtrl == g_hwndDonate) {
                SetTextColor(hdcStatic, COL_AMBER_TXT);
            } else if (hwndCtrl == g_hwndAbout) {
                SetTextColor(hdcStatic, COL_ACCENT);
            } else {
                SetTextColor(hdcStatic, COL_TEXT_MUTED);
            }
            return reinterpret_cast<INT_PTR>(g_brushCanvas);
        }

        case WM_CTLCOLORBTN: {
            HDC hdcBtn = reinterpret_cast<HDC>(wParam);
            SetBkColor(hdcBtn, COL_CARD);
            return reinterpret_cast<INT_PTR>(g_brushWhite);
        }

        case WM_SETCURSOR: {
            HWND target = reinterpret_cast<HWND>(wParam);
            if (target == g_hwndDonate || target == g_hwndAbout ||
                (target == g_hwndStart && IsWindowEnabled(g_hwndStart)) ||
                (target == g_hwndStop && IsWindowEnabled(g_hwndStop))) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        }

        case WM_ERASEBKGND:
            return 1; // Handled by double-buffered WM_PAINT

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            PaintWindow(hwnd, hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_STATUS);
            RemoveTrayIcon();
            if (g_fontTitle)   DeleteObject(g_fontTitle);
            if (g_fontSection) DeleteObject(g_fontSection);
            if (g_fontLabel)   DeleteObject(g_fontLabel);
            if (g_fontInput)   DeleteObject(g_fontInput);
            if (g_fontButton)  DeleteObject(g_fontButton);
            if (g_fontSmall)   DeleteObject(g_fontSmall);
            if (g_fontMono)    DeleteObject(g_fontMono);
            if (g_fontLink)    DeleteObject(g_fontLink);
            if (g_brushCanvas) DeleteObject(g_brushCanvas);
            if (g_brushWhite)  DeleteObject(g_brushWhite);
            if (g_appIcon)     DestroyIcon(g_appIcon);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR pCmdLine, int nCmdShow) {
    SetProcessDPIAware();
    winrt::init_apartment();

    HDC screenDc = GetDC(nullptr);
    g_dpi = GetDeviceCaps(screenDc, LOGPIXELSX);
    ReleaseDC(nullptr, screenDc);

    const wchar_t CLASS_NAME[] = L"WinFiWindowClass";
    WNDCLASSW wc = {};
    wc.lpfnWndProc   = WindowProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;

    RegisterClassW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect = { 0, 0, S(620), S(512) };
    AdjustWindowRectEx(&rect, style, FALSE, 0);

    g_demoMode = (pCmdLine && wcsstr(pCmdLine, L"--demo") != nullptr);
    bool startMinimized = (!g_demoMode && pCmdLine && wcsstr(pCmdLine, L"--minimized") != nullptr);

    HWND hwnd = CreateWindowExW(
        0, CLASS_NAME, L"Win-Fi",
        style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!hwnd) return 0;

    if (!startMinimized) {
        ShowWindow(hwnd, nCmdShow);
        UpdateWindow(hwnd);
    }

    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    return 0;
}
