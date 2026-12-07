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

// UI Handles & Resources
HWND g_hwndMain         = nullptr;
HWND g_hwndSSID         = nullptr;
HWND g_hwndPass         = nullptr;
HWND g_hwndShowPass     = nullptr;
HWND g_hwndAutoStart    = nullptr;
HWND g_hwndStart        = nullptr;
HWND g_hwndStop         = nullptr;
HWND g_hwndStatus       = nullptr;
HWND g_hwndDevicesLabel = nullptr;
HWND g_hwndDevicesList  = nullptr;
HWND g_hwndAbout        = nullptr;
HWND g_hwndDonate       = nullptr;
HWND g_hwndTrayHint     = nullptr;

HFONT  g_fontNormal     = nullptr;
HFONT  g_fontBold       = nullptr;
HFONT  g_fontSmall      = nullptr;
HFONT  g_fontLink       = nullptr;
HBRUSH g_brushBg        = nullptr;

NOTIFYICONDATAW g_nid   = {};
bool g_trayAdded        = false;
bool g_trayTipShown     = false;
bool g_allowExit        = false;
bool g_hotspotActive    = false;
bool g_demoMode         = false;

int g_dpi = 96;
bool g_isUpdatingInputs = false;
std::optional<qrcodegen::QrCode> g_qrCode;
std::vector<std::wstring> g_lastDeviceList;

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

void SetStatus(const std::wstring& text) {
    if (g_hwndStatus) {
        SetWindowTextW(g_hwndStatus, text.c_str());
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
    g_nid.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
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
    return { S(315), S(18), S(545), S(248) };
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
        InvalidateRect(g_hwndMain, &qrRect, TRUE);
    }
}

void UpdateButtonStates(bool isActive) {
    g_hotspotActive = isActive;
    EnableWindow(g_hwndStart, isActive ? FALSE : TRUE);
    EnableWindow(g_hwndStop, isActive ? TRUE : FALSE);
}

void UpdateConnectedDevicesUI(const std::vector<std::wstring>& devices) {
    std::wstring header = L"Connected Devices (" + std::to_wstring(devices.size()) + L")";
    if (g_hwndDevicesLabel) {
        SetWindowTextW(g_hwndDevicesLabel, header.c_str());
    }

    std::vector<std::wstring> displayList = devices;
    if (displayList.empty()) {
        displayList.push_back(L"(No devices connected)");
    }

    if (displayList == g_lastDeviceList) {
        return; // Avoid flicker when nothing changed
    }
    g_lastDeviceList = displayList;

    if (g_hwndDevicesList) {
        SendMessageW(g_hwndDevicesList, LB_RESETCONTENT, 0, 0);
        for (const auto& item : displayList) {
            SendMessageW(g_hwndDevicesList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
        }
    }
}

// Refresh live status, connected devices, and optionally load existing SSID/password on startup
void RefreshHotspotState(bool loadCredentials) {
    try {
        ConnectionProfile profile = NetworkInformation::GetInternetConnectionProfile();
        if (!profile) {
            SetStatus(L"Status: No internet connection found.");
            UpdateButtonStates(false);
            UpdateConnectedDevicesUI({});
            UpdateTrayTooltip(L"Win-Fi  —  No internet");
            return;
        }

        TetheringCapability capability =
            NetworkOperatorTetheringManager::GetTetheringCapabilityFromConnectionProfile(profile);
        if (capability != TetheringCapability::Enabled) {
            SetStatus(L"Status: Mobile Hotspot not supported or disabled.");
            g_hotspotActive = false;
            EnableWindow(g_hwndStart, FALSE);
            EnableWindow(g_hwndStop, FALSE);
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
            std::vector<std::wstring> deviceEntries;
            auto clients = manager.GetTetheringClients();
            for (auto const& client : clients) {
                std::wstring mac(client.MacAddress().c_str());
                std::wstring name;
                auto hosts = client.HostNames();
                if (hosts && hosts.Size() > 0) {
                    name = hosts.GetAt(0).DisplayName().c_str();
                }
                if (!name.empty() && !mac.empty()) {
                    deviceEntries.push_back(name + L"   —   " + mac);
                } else if (!name.empty()) {
                    deviceEntries.push_back(name);
                } else if (!mac.empty()) {
                    deviceEntries.push_back(mac);
                }
            }

            uint32_t count = manager.ClientCount();
            std::wstring deviceLabel = (count == 1) ? L"1 device connected" : (std::to_wstring(count) + L" devices connected");
            SetStatus(L"Status: Active  •  " + deviceLabel);
            UpdateButtonStates(true);
            UpdateConnectedDevicesUI(deviceEntries);
            UpdateTrayTooltip(L"Win-Fi  —  Active (" + deviceLabel + L")");
        } else if (state == TetheringOperationalState::InTransition) {
            SetStatus(L"Status: Updating hotspot state...");
        } else {
            SetStatus(L"Status: Ready (Hotspot is off)");
            UpdateButtonStates(false);
            UpdateConnectedDevicesUI({});
            UpdateTrayTooltip(L"Win-Fi  —  Stopped");
        }
    } catch (winrt::hresult_error const& ex) {
        SetStatus(L"Status: " + std::wstring(ex.message().c_str()));
    }
}

// Start or stop Windows Mobile Hotspot
void HandleHotspot(bool start) {
    try {
        ConnectionProfile profile = NetworkInformation::GetInternetConnectionProfile();
        if (!profile) {
            SetStatus(L"Error: No internet connection found.");
            return;
        }

        TetheringCapability capability =
            NetworkOperatorTetheringManager::GetTetheringCapabilityFromConnectionProfile(profile);
        if (capability != TetheringCapability::Enabled) {
            SetStatus(L"Error: Hotspot not supported or blocked.");
            return;
        }

        NetworkOperatorTetheringManager manager =
            NetworkOperatorTetheringManager::CreateFromConnectionProfile(profile);

        if (start) {
            std::wstring ssid = GetControlText(g_hwndSSID);
            std::wstring pass = GetControlText(g_hwndPass);

            if (ssid.empty()) {
                SetStatus(L"Error: Network name (SSID) cannot be empty.");
                return;
            }
            if (pass.size() < 8) {
                SetStatus(L"Error: Password must be at least 8 characters.");
                return;
            }

            EnableWindow(g_hwndStart, FALSE);
            EnableWindow(g_hwndStop, FALSE);

            SetStatus(L"Configuring hotspot...");
            NetworkOperatorTetheringAccessPointConfiguration config = manager.GetCurrentAccessPointConfiguration();
            config.Ssid(ssid);
            config.Passphrase(pass);
            manager.ConfigureAccessPointAsync(config).get();

            SetStatus(L"Starting hotspot...");
            auto result = manager.StartTetheringAsync().get();
            if (result.Status() == TetheringOperationStatus::Success) {
                RebuildQrCode();
                RefreshHotspotState(false);
                ShowTrayNotification(L"Hotspot Active", L"Network \"" + ssid + L"\" is now sharing internet.");
            } else {
                SetStatus(L"Error: Failed to start hotspot.");
                UpdateButtonStates(false);
            }
        } else {
            EnableWindow(g_hwndStart, FALSE);
            EnableWindow(g_hwndStop, FALSE);

            SetStatus(L"Stopping hotspot...");
            auto result = manager.StopTetheringAsync().get();
            if (result.Status() == TetheringOperationStatus::Success) {
                RefreshHotspotState(false);
                ShowTrayNotification(L"Hotspot Stopped", L"Mobile Hotspot has been turned off.");
            } else {
                SetStatus(L"Error: Failed to stop hotspot.");
                UpdateButtonStates(true);
            }
        }
    } catch (winrt::hresult_error const& ex) {
        SetStatus(L"Error: " + std::wstring(ex.message().c_str()));
        RefreshHotspotState(false);
    }
}

void DrawQrPanel(HDC hdc) {
    RECT card = GetQrCardRect();

    // White card background + subtle border
    HBRUSH whiteBrush = CreateSolidBrush(RGB(255, 255, 255));
    HPEN borderPen = CreatePen(PS_SOLID, 1, RGB(210, 214, 220));
    HGDIOBJ oldBrush = SelectObject(hdc, whiteBrush);
    HGDIOBJ oldPen = SelectObject(hdc, borderPen);
    Rectangle(hdc, card.left, card.top, card.right, card.bottom);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(borderPen);
    DeleteObject(whiteBrush);

    if (g_qrCode.has_value()) {
        const auto& qr = *g_qrCode;
        int qrSize = qr.getSize();
        int quietModules = 2;
        int totalModules = qrSize + quietModules * 2;

        int innerPadding = S(10);
        int availSize = (card.right - card.left) - innerPadding * 2;
        int modulePx = std::max(1, availSize / totalModules);
        int drawnSize = modulePx * totalModules;

        int originX = card.left + ((card.right - card.left) - drawnSize) / 2;
        int originY = card.top + ((card.bottom - card.top) - drawnSize) / 2;

        HBRUSH blackBrush = CreateSolidBrush(RGB(20, 20, 20));
        for (int y = 0; y < qrSize; ++y) {
            for (int x = 0; x < qrSize; ++x) {
                if (qr.getModule(x, y)) {
                    RECT cell = {
                        originX + (x + quietModules) * modulePx,
                        originY + (y + quietModules) * modulePx,
                        originX + (x + quietModules + 1) * modulePx,
                        originY + (y + quietModules + 1) * modulePx
                    };
                    FillRect(hdc, &cell, blackBrush);
                }
            }
        }
        DeleteObject(blackBrush);
    } else {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(120, 126, 134));
        HGDIOBJ oldFont = SelectObject(hdc, g_fontSmall);
        RECT textRect = card;
        InflateRect(&textRect, -S(14), -S(14));
        DrawTextW(hdc, L"Enter a network name and\nan 8+ character password\nto generate a Wi-Fi QR code.",
                  -1, &textRect, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
        SelectObject(hdc, oldFont);
    }

    // Caption under the QR card
    RECT captionRect = { card.left, card.bottom + S(6), card.right, card.bottom + S(26) };
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(90, 96, 105));
    HGDIOBJ oldFont = SelectObject(hdc, g_fontSmall);
    DrawTextW(hdc, L"Scan with your phone camera to connect", -1, &captionRect, DT_CENTER | DT_SINGLELINE);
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

            g_brushBg = CreateSolidBrush(RGB(245, 247, 250));

            g_fontNormal = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontBold = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontSmall = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
            g_fontLink = CreateFontW(-S(12), 0, 0, 0, FW_SEMIBOLD, FALSE, TRUE, FALSE,
                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

            HWND lblSsid = CreateWindowW(L"STATIC", L"Network Name (SSID)",
                WS_VISIBLE | WS_CHILD, S(24), S(18), S(265), S(20), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(lblSsid, g_fontBold);

            g_hwndSSID = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"WinFi_Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
                S(24), S(42), S(265), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_SSID)), nullptr, nullptr);
            ApplyFont(g_hwndSSID, g_fontNormal);

            HWND lblPass = CreateWindowW(L"STATIC", L"Password (min 8 characters)",
                WS_VISIBLE | WS_CHILD, S(24), S(82), S(265), S(20), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(lblPass, g_fontBold);

            g_hwndPass = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"password123",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
                S(24), S(106), S(265), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_PASS)), nullptr, nullptr);
            ApplyFont(g_hwndPass, g_fontNormal);

            g_hwndShowPass = CreateWindowW(L"BUTTON", L"Show password",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
                S(24), S(142), S(122), S(22), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CHK_SHOW_PASS)), nullptr, nullptr);
            ApplyFont(g_hwndShowPass, g_fontSmall);

            g_hwndAutoStart = CreateWindowW(L"BUTTON", L"Start with Windows",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
                S(152), S(142), S(142), S(22), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CHK_AUTOSTART)), nullptr, nullptr);
            ApplyFont(g_hwndAutoStart, g_fontSmall);
            SendMessageW(g_hwndAutoStart, BM_SETCHECK, IsAutoStartEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);

            g_hwndStart = CreateWindowW(L"BUTTON", L"Start Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_DEFPUSHBUTTON,
                S(24), S(176), S(128), S(36), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_START)), nullptr, nullptr);
            ApplyFont(g_hwndStart, g_fontBold);

            g_hwndStop = CreateWindowW(L"BUTTON", L"Stop Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
                S(161), S(176), S(128), S(36), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_STOP)), nullptr, nullptr);
            ApplyFont(g_hwndStop, g_fontNormal);

            g_hwndStatus = CreateWindowW(L"STATIC", L"Status: Checking...",
                WS_VISIBLE | WS_CHILD, S(24), S(224), S(265), S(38), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(g_hwndStatus, g_fontSmall);

            g_hwndDevicesLabel = CreateWindowW(L"STATIC", L"Connected Devices (0)",
                WS_VISIBLE | WS_CHILD, S(24), S(282), S(521), S(20), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(g_hwndDevicesLabel, g_fontBold);

            g_hwndDevicesList = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
                WS_VISIBLE | WS_CHILD | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOSEL,
                S(24), S(306), S(521), S(108), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LIST_DEVICES)), nullptr, nullptr);
            ApplyFont(g_hwndDevicesList, g_fontSmall);

            g_hwndAbout = CreateWindowW(L"STATIC", L"About",
                WS_VISIBLE | WS_CHILD | SS_NOTIFY,
                S(24), S(428), S(44), S(22), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LINK_ABOUT)), nullptr, nullptr);
            ApplyFont(g_hwndAbout, g_fontLink);

            HWND lblSep = CreateWindowW(L"STATIC", L"•",
                WS_VISIBLE | WS_CHILD | SS_CENTER,
                S(70), S(428), S(14), S(22), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(lblSep, g_fontSmall);

            g_hwndDonate = CreateWindowW(L"STATIC", L"Buy Me a Coffee",
                WS_VISIBLE | WS_CHILD | SS_NOTIFY,
                S(88), S(428), S(140), S(22), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LINK_DONATE)), nullptr, nullptr);
            ApplyFont(g_hwndDonate, g_fontLink);

            g_hwndTrayHint = CreateWindowW(L"STATIC", L"Closing minimizes to system tray",
                WS_VISIBLE | WS_CHILD | SS_RIGHT,
                S(300), S(428), S(245), S(22), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(g_hwndTrayHint, g_fontSmall);

            AddTrayIcon(hwnd);
            if (g_demoMode) {
                g_isUpdatingInputs = true;
                SetWindowTextW(g_hwndSSID, L"WinFi_Hotspot");
                SetWindowTextW(g_hwndPass, L"MySecurePass2026");
                g_isUpdatingInputs = false;
                RebuildQrCode();
                SetStatus(L"Status: Active  •  2 devices connected");
                UpdateButtonStates(true);
                UpdateConnectedDevicesUI({
                    L"iPhone-15-Pro   —   A4:83:E7:2F:91:0C",
                    L"Galaxy-S24-Ultra   —   D8:50:E6:4B:12:AF"
                });
            } else {
                RebuildQrCode();
                RefreshHotspotState(true);
                SetTimer(hwnd, TIMER_STATUS, 3000, nullptr);
            }
            return 0;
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
                    SetStatus(L"Error: Could not update Windows startup setting.");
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

        case WM_CTLCOLORSTATIC: {
            HDC hdcStatic = reinterpret_cast<HDC>(wParam);
            HWND hwndCtrl = reinterpret_cast<HWND>(lParam);
            SetBkColor(hdcStatic, RGB(245, 247, 250));
            if (hwndCtrl == g_hwndDonate) {
                SetTextColor(hdcStatic, RGB(180, 95, 6));
            } else if (hwndCtrl == g_hwndAbout) {
                SetTextColor(hdcStatic, RGB(18, 102, 185));
            } else if (hwndCtrl == g_hwndStatus || hwndCtrl == g_hwndTrayHint) {
                SetTextColor(hdcStatic, RGB(95, 102, 112));
            } else {
                SetTextColor(hdcStatic, RGB(28, 32, 38));
            }
            return reinterpret_cast<INT_PTR>(g_brushBg);
        }

        case WM_CTLCOLORBTN: {
            HDC hdcBtn = reinterpret_cast<HDC>(wParam);
            SetBkColor(hdcBtn, RGB(245, 247, 250));
            return reinterpret_cast<INT_PTR>(g_brushBg);
        }

        case WM_SETCURSOR: {
            HWND target = reinterpret_cast<HWND>(wParam);
            if (target == g_hwndDonate || target == g_hwndAbout) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            DrawQrPanel(hdc);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_STATUS);
            RemoveTrayIcon();
            if (g_fontNormal) DeleteObject(g_fontNormal);
            if (g_fontBold)   DeleteObject(g_fontBold);
            if (g_fontSmall)  DeleteObject(g_fontSmall);
            if (g_fontLink)   DeleteObject(g_fontLink);
            if (g_brushBg)    DeleteObject(g_brushBg);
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
    wc.hbrBackground = CreateSolidBrush(RGB(245, 247, 250));

    RegisterClassW(&wc);

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect = { 0, 0, S(570), S(462) };
    AdjustWindowRectEx(&rect, style, FALSE, 0);

    g_demoMode = (pCmdLine && wcsstr(pCmdLine, L"--demo") != nullptr);
    bool startMinimized = (!g_demoMode && pCmdLine && wcsstr(pCmdLine, L"--minimized") != nullptr);

    HWND hwnd = CreateWindowExW(
        0, CLASS_NAME, L"Win-Fi  —  Hotspot & QR Share",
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

    DeleteObject(wc.hbrBackground);
    return 0;
}
