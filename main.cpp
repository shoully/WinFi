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
#include <winrt/Windows.Networking.Connectivity.h>
#include <winrt/Windows.Networking.NetworkOperators.h>

#include <algorithm>
#include <optional>
#include <string>

#include "qrcodegen.hpp"

using namespace winrt;
using namespace Windows::Foundation;
using namespace Windows::Networking::Connectivity;
using namespace Windows::Networking::NetworkOperators;

namespace {

// Control IDs
constexpr int ID_EDIT_SSID      = 101;
constexpr int ID_EDIT_PASS      = 102;
constexpr int ID_CHK_SHOW_PASS  = 103;
constexpr int ID_BTN_START      = 104;
constexpr int ID_BTN_STOP       = 105;
constexpr int ID_LINK_DONATE    = 106;
constexpr UINT_PTR TIMER_STATUS = 1;

constexpr wchar_t DONATE_URL[] = L"https://buymeacoffee.com/ihabahmed";

// UI Handles & Resources
HWND g_hwndMain     = nullptr;
HWND g_hwndSSID     = nullptr;
HWND g_hwndPass     = nullptr;
HWND g_hwndShowPass = nullptr;
HWND g_hwndStart    = nullptr;
HWND g_hwndStop     = nullptr;
HWND g_hwndStatus   = nullptr;
HWND g_hwndDonate   = nullptr;

HFONT g_fontNormal    = nullptr;
HFONT g_fontBold      = nullptr;
HFONT g_fontSmall     = nullptr;
HFONT g_fontLink      = nullptr;
HBRUSH g_brushBg      = nullptr;

int g_dpi = 96;
bool g_isUpdatingInputs = false;
std::optional<qrcodegen::QrCode> g_qrCode;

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

RECT GetQrCardRect() {
    return { S(315), S(20), S(545), S(250) };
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
    EnableWindow(g_hwndStart, isActive ? FALSE : TRUE);
    EnableWindow(g_hwndStop, isActive ? TRUE : FALSE);
}

// Refresh live status and optionally load existing SSID/password on startup
void RefreshHotspotState(bool loadCredentials) {
    try {
        ConnectionProfile profile = NetworkInformation::GetInternetConnectionProfile();
        if (!profile) {
            SetStatus(L"Status: No internet connection found.");
            UpdateButtonStates(false);
            return;
        }

        TetheringCapability capability =
            NetworkOperatorTetheringManager::GetTetheringCapabilityFromConnectionProfile(profile);
        if (capability != TetheringCapability::Enabled) {
            SetStatus(L"Status: Mobile Hotspot not supported or disabled.");
            EnableWindow(g_hwndStart, FALSE);
            EnableWindow(g_hwndStop, FALSE);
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
            uint32_t clients = manager.ClientCount();
            std::wstring deviceLabel = (clients == 1) ? L"1 device connected" : (std::to_wstring(clients) + L" devices connected");
            SetStatus(L"Status: Active  •  " + deviceLabel);
            UpdateButtonStates(true);
        } else if (state == TetheringOperationalState::InTransition) {
            SetStatus(L"Status: Updating hotspot state...");
        } else {
            SetStatus(L"Status: Ready (Hotspot is off)");
            UpdateButtonStates(false);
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
    RECT captionRect = { card.left, card.bottom + S(8), card.right, card.bottom + S(32) };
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
                WS_VISIBLE | WS_CHILD, S(24), S(20), S(265), S(20), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(lblSsid, g_fontBold);

            g_hwndSSID = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"WinFi_Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL,
                S(24), S(44), S(265), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_SSID)), nullptr, nullptr);
            ApplyFont(g_hwndSSID, g_fontNormal);

            HWND lblPass = CreateWindowW(L"STATIC", L"Password (min 8 characters)",
                WS_VISIBLE | WS_CHILD, S(24), S(86), S(265), S(20), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(lblPass, g_fontBold);

            g_hwndPass = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"password123",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
                S(24), S(110), S(265), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_EDIT_PASS)), nullptr, nullptr);
            ApplyFont(g_hwndPass, g_fontNormal);

            g_hwndShowPass = CreateWindowW(L"BUTTON", L"Show password",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_AUTOCHECKBOX,
                S(24), S(146), S(150), S(22), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_CHK_SHOW_PASS)), nullptr, nullptr);
            ApplyFont(g_hwndShowPass, g_fontSmall);

            g_hwndStart = CreateWindowW(L"BUTTON", L"Start Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_DEFPUSHBUTTON,
                S(24), S(182), S(128), S(36), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_START)), nullptr, nullptr);
            ApplyFont(g_hwndStart, g_fontBold);

            g_hwndStop = CreateWindowW(L"BUTTON", L"Stop Hotspot",
                WS_VISIBLE | WS_CHILD | WS_TABSTOP | BS_PUSHBUTTON,
                S(161), S(182), S(128), S(36), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_BTN_STOP)), nullptr, nullptr);
            ApplyFont(g_hwndStop, g_fontNormal);

            g_hwndStatus = CreateWindowW(L"STATIC", L"Status: Checking...",
                WS_VISIBLE | WS_CHILD, S(24), S(232), S(265), S(40), hwnd, nullptr, nullptr, nullptr);
            ApplyFont(g_hwndStatus, g_fontSmall);

            g_hwndDonate = CreateWindowW(L"STATIC", L"Support Win-Fi  •  Buy Me a Coffee",
                WS_VISIBLE | WS_CHILD | SS_NOTIFY,
                S(24), S(286), S(265), S(22), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(ID_LINK_DONATE)), nullptr, nullptr);
            ApplyFont(g_hwndDonate, g_fontLink);

            RebuildQrCode();
            RefreshHotspotState(true);
            SetTimer(hwnd, TIMER_STATUS, 3000, nullptr);
            return 0;
        }

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            int code = HIWORD(wParam);

            if (id == ID_BTN_START && code == BN_CLICKED) {
                HandleHotspot(true);
            } else if (id == ID_BTN_STOP && code == BN_CLICKED) {
                HandleHotspot(false);
            } else if (id == ID_CHK_SHOW_PASS && code == BN_CLICKED) {
                bool show = (SendMessageW(g_hwndShowPass, BM_GETCHECK, 0, 0) == BST_CHECKED);
                SendMessageW(g_hwndPass, EM_SETPASSWORDCHAR, show ? 0 : L'•', 0);
                InvalidateRect(g_hwndPass, nullptr, TRUE);
            } else if ((id == ID_EDIT_SSID || id == ID_EDIT_PASS) && code == EN_CHANGE) {
                if (!g_isUpdatingInputs) {
                    RebuildQrCode();
                }
            } else if (id == ID_LINK_DONATE && code == STN_CLICKED) {
                ShellExecuteW(hwnd, L"open", DONATE_URL, nullptr, nullptr, SW_SHOWNORMAL);
            }
            return 0;
        }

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
            } else if (hwndCtrl == g_hwndStatus) {
                SetTextColor(hdcStatic, RGB(65, 72, 82));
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
            if (reinterpret_cast<HWND>(wParam) == g_hwndDonate) {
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

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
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
    RECT rect = { 0, 0, S(570), S(325) };
    AdjustWindowRectEx(&rect, style, FALSE, 0);

    HWND hwnd = CreateWindowExW(
        0, CLASS_NAME, L"Win-Fi  —  Hotspot & QR Share",
        style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!hwnd) return 0;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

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
