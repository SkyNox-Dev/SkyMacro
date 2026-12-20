#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <commdlg.h>
#include <richedit.h>
#include <mmsystem.h>
#include <dwmapi.h>

#include "engine.hpp"
#include "macro.hpp"
#include "profiles.hpp"
#include "raw_input_capture.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <ranges>
#include <string>
#include <vector>
#include <array>

namespace {

constexpr wchar_t kWindowClass[] = L"SkyMacroStudioWindow";
constexpr int kAppIconResource = 201;
constexpr wchar_t kMutexName[] = L"Local\\SkyMacroSingleInstance";
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kReportMessage = WM_APP + 2;
constexpr UINT_PTR kRefreshTimer = 1;
constexpr UINT kTrayOpen = 50;
constexpr UINT kTrayToggle = 51;
constexpr int kEditor = 101;
constexpr int kProfiles = 102;
constexpr int kProfileName = 103;
constexpr int kToggle = 104;
constexpr int kSave = 105;
constexpr int kApply = 106;
constexpr int kCheck = 107;
constexpr int kNew = 108;
constexpr int kClone = 109;
constexpr int kDelete = 110;
constexpr int kImport = 111;
constexpr int kExport = 112;
constexpr int kLog = 113;
constexpr int kTabEditor = 114;
constexpr int kTabDiagnostics = 115;
constexpr int kTabReference = 116;
constexpr int kReference = 117;
constexpr int kLanguage = 118;

enum class Page { Editor, Diagnostics, Reference };

constexpr COLORREF kCanvas = RGB(13, 15, 19);
constexpr COLORREF kPanel = RGB(25, 27, 33);
constexpr COLORREF kEditorBg = RGB(19, 22, 28);
constexpr COLORREF kAccent = RGB(250, 133, 62);
constexpr COLORREF kAccentLight = RGB(255, 181, 119);
constexpr COLORREF kText = RGB(232, 236, 243);
constexpr COLORREF kMuted = RGB(147, 154, 169);

enum class Language { English, Turkish };
Language g_language = Language::English;
const wchar_t* ui(const wchar_t* english, const wchar_t* turkish) noexcept {
    return g_language == Language::Turkish ? turkish : english;
}
void load_language() {
    wchar_t value[16]{};
    DWORD bytes = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\SkyMacro", L"Language",
                     RRF_RT_REG_SZ, nullptr, value, &bytes) == ERROR_SUCCESS) {
        g_language = lstrcmpiW(value, L"tr") == 0 ? Language::Turkish : Language::English;
        return;
    }
    g_language = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_TURKISH
        ? Language::Turkish : Language::English;
}
bool save_language() {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\SkyMacro", 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) return false;
    const wchar_t* value = g_language == Language::Turkish ? L"tr" : L"en";
    const DWORD bytes = g_language == Language::Turkish ? sizeof(L"tr") : sizeof(L"en");
    const bool saved = RegSetValueExW(key, L"Language", 0, REG_SZ,
                                     reinterpret_cast<const BYTE*>(value), bytes) == ERROR_SUCCESS;
    RegCloseKey(key);
    return saved;
}
struct ButtonSpec { int id; const wchar_t* english; const wchar_t* turkish; bool primary; };
constexpr ButtonSpec kButtonSpecs[] = {
    {kToggle, L"Pause engine", L"Motoru duraklat", true},
    {kSave, L"Save", L"Kaydet", false},
    {kApply, L"Save + Run", L"Kaydet + Çalıştır", true},
    {kCheck, L"Validate Lua", L"Lua Doğrula", false},
    {kNew, L"New", L"Yeni", true},
    {kClone, L"Clone", L"Kopyala", false},
    {kDelete, L"Delete", L"Sil", false},
    {kImport, L"Import .lua", L".lua İçe Aktar", false},
    {kExport, L"Export", L"Dışa Aktar", false},
    {kTabEditor, L"EDITOR", L"EDİTÖR", false},
    {kTabDiagnostics, L"DIAGNOSTICS", L"TANI", false},
    {kTabReference, L"LUA API", L"LUA API", false},
    {kLanguage, L"Türkçe", L"English", false}
};

struct UiLabel { const wchar_t* en; const wchar_t* tr; };
constexpr UiLabel kUiLabels[] = {
    {L"PERSONAL AUTOMATION", L"KİŞİSEL OTOMASYON"},
    {L"PROFILE LIBRARY", L"PROFİL KÜTÜPHANESİ"},
    {L"Local Lua workspaces", L"Yerel Lua çalışma alanları"},
    {L"PROFILE NAME", L"PROFİL ADI"},
    {L"Local-only workspace", L"Yalnızca yerel çalışma alanı"},
    {L"Automation Studio", L"Otomasyon Stüdyosu"},
    {L"Build, manage and run your own Lua workflows.", L"Lua akışlarını oluştur, yönet ve çalıştır."},
    {L"WORKSPACE ACTIONS", L"ÇALIŞMA ALANI İŞLEMLERİ"},
    {L"ENGINE MONITOR", L"MOTOR İZLEME"},
    {L"SCRIPTING REFERENCE", L"BETİK BAŞVURUSU"},
    {L"UNSAVED CHANGES", L"KAYDEDİLMEMİŞ DEĞİŞİKLİKLER"},
    {L"LOCAL PROFILE", L"YEREL PROFİL"},
    {L"Live engine telemetry", L"Canlı motor verileri"},
    {L"Observed in the app; game input consumption is not measured here.",
     L"Uygulama verileri; oyunun girişi kullanması burada ölçülmez."},
    {L"ATTEMPTS", L"DENEME"}, {L"ACCEPTED", L"KABUL"},
    {L"REJECTED", L"RED"}, {L"WIN32 CODE", L"WIN32 KODU"},
    {L"SCHEDULING & INPUT", L"ZAMANLAMA VE GİRİŞ"},
    {L"ACTIVITY LOG", L"ETKİNLİK KAYDI"},
    {L"Lua scripting API", L"Lua betik API'si"},
    {L"Ready", L"Hazır"}, {L"Starting", L"Başlatılıyor"},
    {L"Idle", L"Boşta"},
    {L"Lua profile running", L"Lua profili çalışıyor"},
    {L"Starting Lua", L"Lua başlatılıyor"}
};
std::wstring localized(const std::wstring& value) {
    if (g_language != Language::Turkish) return value;
    for (const auto& item : kUiLabels) if (value == item.en) return item.tr;
    return value;
}

HWND g_window = nullptr;
HWND g_editor = nullptr;
HWND g_list = nullptr;
HWND g_name = nullptr;
HWND g_log = nullptr;
HWND g_reference = nullptr;
HBRUSH g_editor_brush = nullptr;
HBRUSH g_panel_brush = nullptr;
HFONT g_body_font = nullptr;
HFONT g_code_font = nullptr;
HFONT g_heading_font = nullptr;
HFONT g_micro_font = nullptr;
HFONT g_control_body_font = nullptr;
HFONT g_control_micro_font = nullptr;
UINT g_dpi = 96;
int scale(int n) noexcept { return MulDiv(n, static_cast<int>(g_dpi), 96); }
HMODULE g_rich_module = nullptr;
HINSTANCE g_instance = nullptr;
UINT g_taskbar_created = 0;
bool g_tray_added = false;
bool g_loading = false;
bool g_dirty = false;
Page g_page = Page::Editor;
std::wstring g_current_profile = L"Default";
std::wstring g_feedback = L"Ready";
std::unique_ptr<sky::RawInputCapture> g_input_capture;
std::unique_ptr<sky::Engine> g_engine;
std::vector<std::wstring> g_log_lines;

HFONT font(int size, int weight, const wchar_t* face) {
    return CreateFontW(-size, 0, 0, 0, weight, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

void solid(HDC dc, RECT rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void rounded(HDC dc, RECT rect, COLORREF color, int radius = 14) {
    HBRUSH brush = CreateSolidBrush(color);
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ previous_brush = SelectObject(dc, brush);
    HGDIOBJ previous_pen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, previous_pen);
    SelectObject(dc, previous_brush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void outline(HDC dc, RECT rect, COLORREF color, int radius = 14) {
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ old_pen = SelectObject(dc, pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

void gradient(HDC dc, const RECT& rect, COLORREF start, COLORREF end) {
    TRIVERTEX points[2] = {
        {rect.left, rect.top, static_cast<COLOR16>(GetRValue(start) << 8),
         static_cast<COLOR16>(GetGValue(start) << 8), static_cast<COLOR16>(GetBValue(start) << 8), 0xffff},
        {rect.right, rect.bottom, static_cast<COLOR16>(GetRValue(end) << 8),
         static_cast<COLOR16>(GetGValue(end) << 8), static_cast<COLOR16>(GetBValue(end) << 8), 0xffff}
    };
    GRADIENT_RECT area{0, 1};
    GradientFill(dc, points, 2, &area, 1, GRADIENT_FILL_RECT_H);
}

void draw_text(HDC dc, int x, int y, const std::wstring& value,
               COLORREF color, HFONT selected = nullptr) {
    const HGDIOBJ old = SelectObject(dc, selected ? selected : g_body_font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    const std::wstring shown = localized(value);
    TextOutW(dc, x, y, shown.c_str(), static_cast<int>(shown.size()));
    SelectObject(dc, old);
}

void feedback(const std::wstring& value) {
    g_feedback = value;
    if (g_window) InvalidateRect(g_window, nullptr, FALSE);
}

void log_line(const std::wstring& message) {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t prefix[24]{};
    wsprintfW(prefix, L"[%02d:%02d:%02d] ", now.wHour, now.wMinute, now.wSecond);
    g_log_lines.emplace_back(std::wstring(prefix) + message);
    if (g_log_lines.size() > 150) g_log_lines.erase(g_log_lines.begin());
    if (!g_log) return;
    std::wstring display;
    for (const auto& line : g_log_lines) display += line + L"\r\n";
    SetWindowTextW(g_log, display.c_str());
    SendMessageW(g_log, EM_SETSEL, static_cast<WPARAM>(-1), static_cast<LPARAM>(-1));
    SendMessageW(g_log, EM_SCROLLCARET, 0, 0);
}

void report_from_worker(const std::wstring& message) {
    auto item = std::make_unique<std::wstring>(message);
    if (g_window && PostMessageW(g_window, kReportMessage, 0,
        reinterpret_cast<LPARAM>(item.get()))) item.release();
}

void update_tray() {
    if (!g_window) return;
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = g_window;
    icon.uID = 1;
    icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    icon.hIcon = LoadIconW(g_instance, MAKEINTRESOURCEW(kAppIconResource));
    icon.uCallbackMessage = kTrayMessage;
    const wchar_t* tip = g_engine && g_engine->enabled() ? ui(L"SkyMacro - Active", L"SkyMacro - Etkin") : ui(L"SkyMacro - Paused", L"SkyMacro - Duraklatıldı");
    lstrcpynW(icon.szTip, tip, static_cast<int>(ARRAYSIZE(icon.szTip)));
    g_tray_added = Shell_NotifyIconW(g_tray_added ? NIM_MODIFY : NIM_ADD, &icon) != FALSE;
}

void update_toggle_text() {
    HWND toggle = GetDlgItem(g_window, kToggle);
    if (toggle) SetWindowTextW(toggle, g_engine && g_engine->enabled() ? ui(L"Pause engine", L"Motoru duraklat") : ui(L"Enable engine", L"Motoru etkinleştir"));
    update_tray();
    InvalidateRect(g_window, nullptr, FALSE);
}

void toggle_engine() {
    if (!g_engine) return;
    g_engine->enable(!g_engine->enabled());
    const wchar_t* status = g_engine->enabled() ? ui(L"Engine enabled", L"Motor etkinleştirildi") : ui(L"Engine paused; process remains open", L"Motor duraklatıldı; uygulama açık kalır");
    feedback(status);
    log_line(status);
    update_toggle_text();
}

std::string editor_text() {
    if (!g_editor) return {};
    const int count = GetWindowTextLengthW(g_editor);
    std::wstring value(static_cast<std::size_t>(std::max(0, count)) + 1, L'\0');
    const int actual = GetWindowTextW(g_editor, value.data(), count + 1);
    value.resize(static_cast<std::size_t>(std::max(0, actual)));
    return sky::profiles::to_utf8(value);
}

void set_editor(const std::string& content) {
    g_loading = true;
    const std::wstring converted = sky::profiles::from_utf8(content);
    SetWindowTextW(g_editor, converted.c_str());
    if (g_rich_module) {
        CHARFORMAT2W style{};
        style.cbSize = sizeof(style);
        style.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
        style.crTextColor = kText;
        style.yHeight = 230;
        lstrcpynW(style.szFaceName, L"Consolas", LF_FACESIZE);
        SendMessageW(g_editor, EM_SETCHARFORMAT, SCF_DEFAULT, reinterpret_cast<LPARAM>(&style));
        SendMessageW(g_editor, EM_SETCHARFORMAT, SCF_ALL, reinterpret_cast<LPARAM>(&style));
    }
    SendMessageW(g_editor, EM_SETSEL, 0, 0);
    g_loading = false;
    g_dirty = false;
}

bool save_current() {
    if (!sky::profiles::save(g_current_profile, editor_text())) {
        feedback(ui(L"Save failed - check profile path or disk permissions", L"Kaydetme başarısız - profil yolunu ve disk izinlerini kontrol edin"));
        return false;
    }
    g_dirty = false;
    feedback(std::wstring(ui(L"Saved ", L"Kaydedildi: ")) + g_current_profile + L".lua");
    return true;
}

void apply_current() {
    const std::string content = editor_text();
    std::wstring syntax;
    if (!sky::Engine::check_syntax(content, syntax)) {
        feedback(syntax);
        log_line(std::wstring(ui(L"Lua validation failed: ", L"Lua doğrulama başarısız: ")) + syntax);
        return;
    }
    if (!save_current()) return;
    g_engine->start(content);
    log_line(std::wstring(ui(L"Applied ", L"Uygulandı: ")) + g_current_profile + L".lua");
    feedback(std::wstring(ui(L"Profile applied: ", L"Profil uygulandı: ")) + g_current_profile);
}

void validate_current() {
    std::wstring result;
    sky::Engine::check_syntax(editor_text(), result);
    feedback(result);
    log_line(result);
}

void refresh_profiles(const std::wstring& select_name) {
    g_loading = true;
    SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
    const auto all = sky::profiles::list();
    int selected = -1;
    for (const auto& item : all) {
        const int index = static_cast<int>(SendMessageW(g_list, LB_ADDSTRING, 0,
                                                        reinterpret_cast<LPARAM>(item.c_str())));
        if (item == select_name) selected = index;
    }
    if (selected >= 0) SendMessageW(g_list, LB_SETCURSEL, selected, 0);
    g_loading = false;
}

void select_profile(const std::wstring& name) {
    if (!sky::profiles::exists(name)) return;
    if (name != g_current_profile && g_dirty && !save_current()) {
        refresh_profiles(g_current_profile);
        return;
    }
    std::string content;
    if (!sky::profiles::load(name, content)) {
        feedback(std::wstring(ui(L"Could not read profile ", L"Profil okunamadı: ")) + name);
        return;
    }
    g_current_profile = name;
    set_editor(content);
    SetWindowTextW(g_name, name.c_str());
    refresh_profiles(name);
    g_engine->start(content);
    feedback(std::wstring(ui(L"Profile loaded: ", L"Profil yüklendi: ")) + name);
    log_line(std::wstring(ui(L"Loaded ", L"Yüklendi: ")) + name + L".lua");
}

void create_profile(bool clone) {
    wchar_t name_buffer[128]{};
    GetWindowTextW(g_name, name_buffer, static_cast<int>(ARRAYSIZE(name_buffer)));
    const std::wstring name = name_buffer;
    if (!sky::profiles::valid_name(name)) {
        feedback(ui(L"Name: 1-64 letters, numbers, spaces, '-' or '_'; no leading/trailing spaces", L"Ad: 1-64 harf, rakam, boşluk, '-' veya '_'; başta/sonda boşluk olamaz"));
        return;
    }
    if (sky::profiles::exists(name)) {
        feedback(std::wstring(ui(L"Profile already exists: ", L"Profil zaten var: ")) + name);
        return;
    }
    const std::string script = clone ? editor_text() : sky::profiles::default_script();
    if (!sky::profiles::save(name, script)) {
        feedback(ui(L"Could not create profile", L"Profil oluşturulamadı"));
        return;
    }
    // Save any unsaved edits to the previous profile before switching.
    if (g_dirty && !save_current()) {
        feedback(ui(L"New profile created, but current edits could not be saved", L"Yeni profil oluşturuldu; mevcut değişiklikler kaydedilemedi"));
        return;
    }
    select_profile(name);
}

void delete_profile() {
    if (g_current_profile == L"Default") {
        feedback(ui(L"Default profile is protected; select another profile", L"Varsayılan profil korunur; başka profil seçin"));
        return;
    }
    const std::wstring prompt = std::wstring(ui(L"Delete profile '", L"Profil silinsin: '")) + g_current_profile +
        ui(L"'? This deletes its .lua file.", L"'? .lua dosyası kalıcı silinir.");
    if (MessageBoxW(g_window, prompt.c_str(), L"SkyMacro", MB_YESNO | MB_ICONQUESTION) != IDYES)
        return;
    const auto name = g_current_profile;
    if (!sky::profiles::erase(name)) {
        feedback(ui(L"Could not delete profile", L"Profil silinemedi"));
        return;
    }
    g_dirty = false;
    select_profile(L"Default");
    feedback(std::wstring(ui(L"Deleted ", L"Silindi: ")) + name);
}

void transfer_profile(bool import_file) {
    wchar_t file_path[MAX_PATH]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = g_window;
    dialog.lpstrFile = file_path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrFilter = L"Lua scripts (*.lua)\0*.lua\0All files (*.*)\0*.*\0\0";
    dialog.lpstrDefExt = L"lua";
    dialog.Flags = OFN_PATHMUSTEXIST | (import_file ? OFN_FILEMUSTEXIST : OFN_OVERWRITEPROMPT);
    if (!(import_file ? GetOpenFileNameW(&dialog) : GetSaveFileNameW(&dialog))) return;
    if (import_file) {
        const std::wstring name = std::filesystem::path(file_path).stem().wstring();
        if (!sky::profiles::valid_name(name)) {
            feedback(ui(L"Imported filename is not a valid profile name", L"İçe aktarılan dosya adı geçerli profil adı değil"));
            return;
        }
        if (sky::profiles::exists(name)) {
            feedback(ui(L"A profile with that name already exists", L"Bu adla profil zaten var"));
            return;
        }
        std::ifstream file(std::filesystem::path(file_path), std::ios::binary);
        if (!file) { feedback(ui(L"Import file could not be read", L"İçe aktarılacak dosya okunamadı")); return; }
        std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (content.size() > 1048576 || !sky::profiles::save(name, content)) {
            feedback(ui(L"Import failed (maximum 1 MiB)", L"İçe aktarma başarısız (en fazla 1 MiB)"));
            return;
        }
        select_profile(name);
    } else {
        const std::string content = editor_text();
        std::ofstream file(std::filesystem::path(file_path), std::ios::binary | std::ios::trunc);
        if (!file || !file.write(content.data(), static_cast<std::streamsize>(content.size()))) {
            feedback(ui(L"Export failed", L"Dışa aktarma başarısız"));
            return;
        }
        feedback(ui(L"Profile exported", L"Profil dışa aktarıldı"));
    }
}

HWND make_button(HWND parent, const ButtonSpec& spec) {
    return CreateWindowExW(0, L"BUTTON", ui(spec.english, spec.turkish), WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
        0, 0, 1, 1, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(spec.id)), g_instance, nullptr);
}

void move(int id, int x, int y, int width, int height) {
    HWND child = GetDlgItem(g_window, id);
    if (child) MoveWindow(child, scale(x), scale(y), std::max(1, scale(width)), std::max(1, scale(height)), TRUE);
}

void show_page(Page page) {
    g_page = page;
    if (g_editor) ShowWindow(g_editor, page == Page::Editor ? SW_SHOW : SW_HIDE);
    if (g_log) ShowWindow(g_log, page == Page::Diagnostics ? SW_SHOW : SW_HIDE);
    if (g_reference) ShowWindow(g_reference, page == Page::Reference ? SW_SHOW : SW_HIDE);
    for (const int id : {kSave, kApply, kCheck, kImport, kExport}) {
        HWND control = GetDlgItem(g_window, id);
        if (control) ShowWindow(control, page == Page::Editor ? SW_SHOW : SW_HIDE);
    }
    if (g_window) InvalidateRect(g_window, nullptr, FALSE);
}

void layout() {
    RECT client{};
    GetClientRect(g_window, &client);
    const int width = MulDiv(client.right, 96, static_cast<int>(g_dpi));
    const int height = MulDiv(client.bottom, 96, static_cast<int>(g_dpi));
    const int left = 262;
    const int work = width - left - 25;
    move(kToggle, width - 202, 28, 177, 43);
    move(kProfiles, 25, 205, 200, height - 464);
    move(kProfileName, 33, height - 202, 185, 32);
    move(kNew, 25, height - 151, 65, 36);
    move(kClone, 96, height - 151, 60, 36);
    move(kDelete, 162, height - 151, 63, 36);

    move(kTabEditor, left, 115, 116, 39);
    move(kTabDiagnostics, left + 121, 115, 139, 39);
    move(kTabReference, left + 265, 115, 105, 39);
    move(kLanguage, left + 384, 115, 106, 39);

    move(kSave, left + 3, 201, 89, 36);
    move(kApply, left + 99, 201, 128, 36);
    move(kCheck, left + 234, 201, 126, 36);
    move(kImport, width - 231, 201, 96, 36);
    move(kExport, width - 127, 201, 101, 36);
    move(kEditor, left + 17, 290, work - 33, height - 359);

    move(kLog, left + 19, 563, work - 36, height - 630);
    move(kReference, left + 19, 268, work - 36, height - 336);
}

const wchar_t* reference_text() {
    return ui(
        L"SKYMACRO  /  LUA 5.5\r\n\r\n"
        L"function OnEvent(event, arg)\r\n"
        L"    -- PROFILE_ACTIVATED (0)\r\n"
        L"    -- MOUSE_BUTTON_PRESSED (1)\r\n"
        L"    -- MOUSE_BUTTON_RELEASED (1)\r\n"
        L"    -- CAPSLOCK_CHANGED (0 or 1)\r\n"
        L"end\r\n\r\n"
        L"INPUT\r\n"
        L"  IsKeyLockOn(\"capslock\")   -> boolean\r\n"
        L"  IsMouseButtonPressed(1..5) -> boolean\r\n"
        L"  IsKeyPressed(vk)           -> boolean\r\n\r\n"
        L"OUTPUT\r\n"
        L"  MoveMouseRelative(x, y)   -> success\r\n"
        L"  Sleep(milliseconds)       -> wait\r\n\r\n"
        L"UTILITIES\r\n"
        L"  EnablePrimaryMouseButtonEvents(true)\r\n"
        L"  SkyLog(\"message\")\r\n"
        L"  GetRunningTime()\r\n\r\n"
        L"All profiles are saved locally as UTF-8 .lua files.\r\n"
        L"There is no remote server or account.\r\n",
        L"SKYMACRO  /  LUA 5.5\r\n\r\n"
        L"function OnEvent(event, arg)\r\n"
        L"    -- PROFİL_ETKİNLEŞTİRİLDİ (0)\r\n"
        L"    -- FARE_TUŞU_BASILDI (1)\r\n"
        L"    -- FARE_TUŞU_BIRAKILDI (1)\r\n"
        L"    -- CAPSLOCK_DEĞİŞTİ (0 veya 1)\r\n"
        L"end\r\n\r\n"
        L"GİRİŞ\r\n"
        L"  IsKeyLockOn(\"capslock\")   -> mantıksal değer\r\n"
        L"  IsMouseButtonPressed(1..5) -> mantıksal değer\r\n"
        L"  IsKeyPressed(vk)           -> mantıksal değer\r\n\r\n"
        L"ÇIKIŞ\r\n"
        L"  MoveMouseRelative(x, y)   -> başarı durumu\r\n"
        L"  Sleep(milliseconds)       -> bekle\r\n\r\n"
        L"YARDIMCI İŞLEVLER\r\n"
        L"  EnablePrimaryMouseButtonEvents(true)\r\n"
        L"  SkyLog(\"mesaj\")\r\n"
        L"  GetRunningTime()\r\n\r\n"
        L"Bütün profiller yerel UTF-8 .lua dosyalarında saklanır.\r\n"
        L"Uzak sunucu veya hesap kullanılmaz.\r\n");
}

void create_controls() {
    g_body_font = font(16, FW_NORMAL, L"Segoe UI");
    g_heading_font = font(25, FW_SEMIBOLD, L"Segoe UI");
    g_micro_font = font(14, FW_MEDIUM, L"Segoe UI");
    g_code_font = font(scale(17), FW_NORMAL, L"Consolas");
    g_control_body_font = font(scale(16), FW_NORMAL, L"Segoe UI");
    g_control_micro_font = font(scale(14), FW_MEDIUM, L"Segoe UI");
    g_editor_brush = CreateSolidBrush(kEditorBg);
    g_panel_brush = CreateSolidBrush(kPanel);
    g_rich_module = LoadLibraryW(L"Msftedit.dll");
    const wchar_t* editor_class = g_rich_module ? MSFTEDIT_CLASS : L"EDIT";

    g_list = CreateWindowExW(0, L"LISTBOX", L"",
        WS_CHILD | WS_VISIBLE | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT |
        LBS_OWNERDRAWFIXED | LBS_HASSTRINGS,
        0, 0, 1, 1, g_window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kProfiles)), g_instance, nullptr);
    SendMessageW(g_list, LB_SETITEMHEIGHT, 0, scale(38));

    g_name = CreateWindowExW(0, L"EDIT", L"Default",
        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
        0, 0, 1, 1, g_window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kProfileName)), g_instance, nullptr);

    g_editor = CreateWindowExW(0, editor_class, L"",
        WS_CHILD | WS_VISIBLE | ES_MULTILINE |
        ES_AUTOVSCROLL | ES_AUTOHSCROLL | ES_WANTRETURN | ES_NOHIDESEL,
        0, 0, 1, 1, g_window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kEditor)), g_instance, nullptr);
    if (g_rich_module) {
        SendMessageW(g_editor, EM_SETBKGNDCOLOR, 0, static_cast<LPARAM>(kEditorBg));
        SendMessageW(g_editor, EM_EXLIMITTEXT, 0, 1048576);
        CHARFORMAT2W format{};
        format.cbSize = sizeof(format);
        format.dwMask = CFM_COLOR | CFM_FACE | CFM_SIZE;
        format.crTextColor = kText;
        format.yHeight = 230;
        lstrcpynW(format.szFaceName, L"Consolas", LF_FACESIZE);
        SendMessageW(g_editor, EM_SETCHARFORMAT, SCF_DEFAULT, reinterpret_cast<LPARAM>(&format));
    } else SendMessageW(g_editor, EM_LIMITTEXT, 1048576, 0);
    SendMessageW(g_editor, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(scale(12), scale(12)));

    g_log = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 1, 1, g_window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kLog)), g_instance, nullptr);
    g_reference = CreateWindowExW(0, L"EDIT", reference_text(),
        WS_CHILD | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
        0, 0, 1, 1, g_window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kReference)), g_instance, nullptr);

    for (const auto& button : kButtonSpecs) make_button(g_window, button);
    for (HWND child : {g_list, g_name, g_editor, g_log, g_reference}) {
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(child == g_editor || child == g_log || child == g_reference ? g_code_font : g_control_body_font), TRUE);
    }
    layout();
    show_page(Page::Editor);
}

void refresh_control_fonts() {
    HFONT old_body = g_control_body_font;
    HFONT old_micro = g_control_micro_font;
    HFONT old_code = g_code_font;
    g_control_body_font = font(scale(16), FW_NORMAL, L"Segoe UI");
    g_control_micro_font = font(scale(14), FW_MEDIUM, L"Segoe UI");
    g_code_font = font(scale(17), FW_NORMAL, L"Consolas");
    for (HWND child : {g_list, g_name, g_editor, g_log, g_reference}) {
        SendMessageW(child, WM_SETFONT,
            reinterpret_cast<WPARAM>(child == g_editor || child == g_log || child == g_reference
                ? g_code_font : g_control_body_font), TRUE);
    }
    SendMessageW(g_list, LB_SETITEMHEIGHT, 0, scale(38));
    SendMessageW(g_editor, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                 MAKELPARAM(scale(12), scale(12)));
    DeleteObject(old_body);
    DeleteObject(old_micro);
    DeleteObject(old_code);
}

void refresh_language() {
    SetWindowTextW(g_window, ui(L"SkyMacro - Automation Studio",
                                 L"SkyMacro - Otomasyon Stüdyosu"));
    for (const auto& spec : kButtonSpecs) {
        HWND button = GetDlgItem(g_window, spec.id);
        if (button) SetWindowTextW(button, ui(spec.english, spec.turkish));
    }
    if (g_reference) SetWindowTextW(g_reference, reference_text());
    update_toggle_text();
    InvalidateRect(g_window, nullptr, FALSE);
}

void paint_button(const DRAWITEMSTRUCT& draw) {
    const int id = static_cast<int>(draw.CtlID);
    const bool is_tab = id == kTabEditor || id == kTabDiagnostics || id == kTabReference;
    const bool selected_tab = (id == kTabEditor && g_page == Page::Editor) ||
        (id == kTabDiagnostics && g_page == Page::Diagnostics) ||
        (id == kTabReference && g_page == Page::Reference);
    const bool primary = std::ranges::any_of(kButtonSpecs, [&](const ButtonSpec& spec) {
        return spec.id == id && spec.primary;
    });
    const bool pressed = (draw.itemState & ODS_SELECTED) != 0;
    RECT rect = draw.rcItem;
    solid(draw.hDC, rect, kCanvas); // Completely cover native button background/corners.
    if (is_tab) {
        if (selected_tab) {
            rounded(draw.hDC, rect, RGB(54, 43, 39), 12);
            RECT strip{rect.left + 12, rect.bottom - 3, rect.right - 12, rect.bottom};
            solid(draw.hDC, strip, kAccent);
        } else if (pressed) rounded(draw.hDC, rect, RGB(42, 44, 51), 12);
    } else {
        const COLORREF fill = primary ? (pressed ? RGB(193, 90, 41) : RGB(241, 125, 56))
            : (pressed ? RGB(50, 53, 62) : RGB(34, 37, 45));
        rounded(draw.hDC, rect, fill, 13);
        if (!primary) outline(draw.hDC, rect, RGB(65, 70, 82), 13);
    }
    wchar_t caption[128]{};
    GetWindowTextW(draw.hwndItem, caption, static_cast<int>(ARRAYSIZE(caption)));
    SetBkMode(draw.hDC, TRANSPARENT);
    SetTextColor(draw.hDC, selected_tab ? kAccentLight : kText);
    HGDIOBJ old = SelectObject(draw.hDC, is_tab ? g_control_micro_font : g_control_body_font);
    DrawTextW(draw.hDC, caption, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(draw.hDC, old);
    if (draw.itemState & ODS_FOCUS) {
        RECT focus = rect;
        InflateRect(&focus, -3, -3);
        outline(draw.hDC, focus, kAccentLight, 11);
    }
}

void paint_profile(const DRAWITEMSTRUCT& draw) {
    if (draw.itemID == static_cast<UINT>(-1)) return;
    const bool selected = (draw.itemState & ODS_SELECTED) != 0;
    solid(draw.hDC, draw.rcItem, selected ? RGB(63, 46, 38) : kPanel);
    if (selected) {
        RECT bar{draw.rcItem.left, draw.rcItem.top + 3, draw.rcItem.left + 3, draw.rcItem.bottom - 3};
        solid(draw.hDC, bar, kAccent);
    }
    wchar_t value[128]{};
    SendMessageW(draw.hwndItem, LB_GETTEXT, draw.itemID, reinterpret_cast<LPARAM>(value));
    RECT label = draw.rcItem;
    label.left += 12;
    HGDIOBJ old = SelectObject(draw.hDC, g_control_body_font);
    SetBkMode(draw.hDC, TRANSPARENT);
    SetTextColor(draw.hDC, selected ? kAccentLight : kText);
    DrawTextW(draw.hDC, value, -1, &label, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    SelectObject(draw.hDC, old);
}

void paint(HWND window) {
    PAINTSTRUCT ps{};
    HDC output = BeginPaint(window, &ps);
    RECT physical{};
    GetClientRect(window, &physical);
    if (physical.right <= 0 || physical.bottom <= 0) {
        EndPaint(window, &ps);
        return;
    }
    HDC dc = CreateCompatibleDC(output);
    if (!dc) { EndPaint(window, &ps); return; }
    HBITMAP bitmap = CreateCompatibleBitmap(output, physical.right, physical.bottom);
    if (!bitmap) { DeleteDC(dc); EndPaint(window, &ps); return; }
    HGDIOBJ previous_bitmap = SelectObject(dc, bitmap);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 96, 96, nullptr);
    SetViewportExtEx(dc, static_cast<int>(g_dpi), static_cast<int>(g_dpi), nullptr);
    RECT client{0, 0, MulDiv(physical.right, 96, static_cast<int>(g_dpi)),
                  MulDiv(physical.bottom, 96, static_cast<int>(g_dpi))};
    solid(dc, client, kCanvas);

    // Three surfaces with restrained orange accents and no system-control chrome.
    RECT sidebar{0, 0, 246, client.bottom};
    gradient(dc, sidebar, RGB(28, 27, 31), RGB(17, 19, 24));
    RECT separator{245, 0, 246, client.bottom};
    solid(dc, separator, RGB(50, 53, 61));
    RECT header{246, 0, client.right, 102};
    gradient(dc, header, RGB(27, 29, 35), RGB(45, 31, 29));
    RECT header_accent{246, 99, client.right, 101};
    gradient(dc, header_accent, RGB(240, 127, 63), RGB(57, 40, 37));

    // Load an icon frame appropriate for the display DPI.
    HICON brand_icon = static_cast<HICON>(LoadImageW(
        g_instance, MAKEINTRESOURCEW(kAppIconResource), IMAGE_ICON,
        scale(48), scale(48), LR_DEFAULTCOLOR));
    if (brand_icon) {
        DrawIconEx(dc, 22, 27, brand_icon, 44, 44, 0, nullptr, DI_NORMAL);
        DestroyIcon(brand_icon);
    }
    draw_text(dc, 77, 28, L"SkyMacro", kText, g_heading_font);
    draw_text(dc, 78, 62, L"PERSONAL AUTOMATION", kMuted, g_micro_font);

    draw_text(dc, 25, 145, L"PROFILE LIBRARY", kAccentLight, g_micro_font);
    draw_text(dc, 25, 167, L"Local Lua workspaces", kMuted, g_micro_font);
    RECT library{16, 195, 234, client.bottom - 255};
    rounded(dc, library, kPanel, 14);
    outline(dc, library, RGB(47, 52, 61), 14);
    draw_text(dc, 25, client.bottom - 233, L"PROFILE NAME", kMuted, g_micro_font);
    RECT name_background{22, client.bottom - 211, 230, client.bottom - 162};
    rounded(dc, name_background, kPanel, 11);
    outline(dc, name_background, RGB(58, 64, 74), 11);
    draw_text(dc, 25, client.bottom - 81, L"LUA 5.5.1    |    WINDOWS", kMuted, g_micro_font);
    draw_text(dc, 25, client.bottom - 56, L"Local-only workspace", kMuted, g_micro_font);

    draw_text(dc, 265, 25, L"Automation Studio", kText, g_heading_font);
    draw_text(dc, 266, 60, L"Build, manage and run your own Lua workflows.", kMuted);
    const bool active = g_engine && g_engine->enabled();
    RECT live_dot{client.right - 222, 44, client.right - 210, 56};
    rounded(dc, live_dot, active ? RGB(88, 216, 158) : kAccent, 10);
    draw_text(dc, 265, 172, g_page == Page::Editor ? L"WORKSPACE ACTIONS" :
              g_page == Page::Diagnostics ? L"ENGINE MONITOR" : L"SCRIPTING REFERENCE",
              kMuted, g_micro_font);

    const auto metrics = g_engine ? g_engine->metrics() : sky::Metrics{};
    const std::wstring status = g_engine ? g_engine->last_status() : L"Starting";
    if (g_page == Page::Editor) {
        draw_text(dc, 278, 255, g_current_profile + L".lua", kText, g_body_font);
        draw_text(dc, client.right - 182, 256, g_dirty ? L"UNSAVED CHANGES" : L"LOCAL PROFILE",
                  g_dirty ? kAccentLight : kMuted, g_micro_font);
        RECT card{260, 280, client.right - 22, client.bottom - 56};
        rounded(dc, card, kEditorBg, 17);
        outline(dc, card, RGB(49, 55, 64), 17);
    } else if (g_page == Page::Diagnostics) {
        draw_text(dc, 277, 223, L"Live engine telemetry", kText, g_heading_font);
        draw_text(dc, 279, 258, L"Observed in the app; game input consumption is not measured here.", kMuted, g_micro_font);

        const int start = 268;
        const int usable = client.right - start - 27;
        const int gap = 12;
        const int item_width = (usable - gap * 3) / 4;
        const struct Datum { const wchar_t* label; std::wstring value; } values[] = {
            {L"ATTEMPTS", std::to_wstring(metrics.attempts)},
            {L"ACCEPTED", std::to_wstring(metrics.accepted)},
            {L"REJECTED", std::to_wstring(metrics.rejected)},
            {L"WIN32 CODE", std::to_wstring(metrics.last_win32_error)}
        };
        for (int i = 0; i < 4; ++i) {
            const int x = start + i * (item_width + gap);
            RECT card{x, 293, x + item_width, 373};
            rounded(dc, card, kPanel, 15);
            outline(dc, card, RGB(52, 56, 66), 15);
            draw_text(dc, x + 15, 306, values[i].label, kMuted, g_micro_font);
            draw_text(dc, x + 15, 331, values[i].value, i == 2 && metrics.rejected ? kAccentLight : kText, g_heading_font);
        }
        draw_text(dc, 278, 400, L"SCHEDULING & INPUT", kAccentLight, g_micro_font);
        const std::wstring timing = std::wstring(ui(L"Last Sleep: ", L"Son Sleep: ")) + std::to_wstring(metrics.last_sleep_elapsed_ms) +
            ui(L" ms     Worst overrun: ", L" ms     En büyük gecikme: ") + std::to_wstring(metrics.worst_sleep_overrun_ms) +
            L" ms     Max SendInput: " + std::to_wstring(metrics.max_sendinput_us) + L" us";
        draw_text(dc, 279, 429, timing, kText);
        const std::wstring input_stats = std::wstring(ui(L"Raw events: ", L"Ham olaylar: ")) + std::to_wstring(metrics.raw_mouse_events) +
            L"   LMB: " + std::to_wstring(metrics.raw_left_presses) +
            ui(L"   Last capture -> Send: ", L"   Son yakalama -> Gönderim: ") +
            std::to_wstring(metrics.last_press_to_send_us) + L" us" +
            ui(L"   Timer: ", L"   Zamanlayıcı: ") +
            (metrics.high_resolution_timer ? ui(L"High-res", L"Yüksek çöz.") : ui(L"Standard", L"Standart"));
        draw_text(dc, 279, 455, input_stats, kMuted, g_micro_font);
        const std::wstring raw_batches =
            std::wstring(ui(L"Buffered records: ", L"Tampondaki kayıtlar: ")) + std::to_wstring(metrics.raw_buffered_records) +
            ui(L"   Batches: ", L"   Gruplar: ") + std::to_wstring(metrics.raw_buffer_batches) +
            ui(L"   Raw read errors: ", L"   Ham okuma hataları: ") + std::to_wstring(metrics.raw_read_errors);
        draw_text(dc, 279, 481, raw_batches,
                  metrics.raw_read_errors ? kAccentLight : kMuted, g_micro_font);
        const std::wstring percentile =
            std::wstring(ui(L"Capture -> SendInput p95: ", L"Yakalama -> SendInput p95: ")) + std::to_wstring(metrics.press_to_send_p95_us) +
            L" us (" + std::to_wstring(metrics.press_to_send_samples) +
            ui(L" presses)   Sleep overrun p95: ", L" basma)   Sleep gecikme p95: ") +
            std::to_wstring(metrics.sleep_overrun_p95_us) + L" us";
        draw_text(dc, 279, 507, percentile, kText, g_micro_font);
        const std::wstring input_divergence =
            std::wstring(ui(L"Raw/Win32 button-state mismatch samples: ", L"Ham/Win32 tuş durumu uyuşmazlıkları: ")) +
            std::to_wstring(metrics.raw_os_disagreement_samples) +
            ui(L"   Longest observed mismatch: ", L"   En uzun uyuşmazlık: ") +
            std::to_wstring(metrics.longest_raw_os_disagreement_us) + L" us";
        draw_text(dc, 279, 530, input_divergence,
                  metrics.raw_os_disagreement_samples ? kAccentLight : kMuted, g_micro_font);
        draw_text(dc, 278, 558, L"ACTIVITY LOG", kAccentLight, g_micro_font);
        RECT activity{260, 578, client.right - 22, client.bottom - 56};
        rounded(dc, activity, kEditorBg, 14);
        outline(dc, activity, RGB(50, 55, 64), 14);
    } else {
        draw_text(dc, 277, 223, L"Lua scripting API", kText, g_heading_font);
        RECT reference_card{260, 256, client.right - 22, client.bottom - 56};
        rounded(dc, reference_card, kEditorBg, 17);
        outline(dc, reference_card, RGB(49, 55, 64), 17);
    }

    RECT footer{260, client.bottom - 44, client.right - 24, client.bottom - 43};
    solid(dc, footer, RGB(52, 56, 66));
    RECT status_rect{267, client.bottom - 33, client.right - 281, client.bottom - 9};
    HGDIOBJ previous_font = SelectObject(dc, g_micro_font);
    SetTextColor(dc, kMuted);
    SetBkMode(dc, TRANSPARENT);
    const std::wstring footer_message = localized(g_feedback) + (g_dirty ? ui(L"    |    Unsaved changes", L"    |    Kaydedilmemiş değişiklikler") : L"");
    DrawTextW(dc, footer_message.c_str(), -1, &status_rect, DT_SINGLELINE | DT_END_ELLIPSIS | DT_VCENTER);
    SelectObject(dc, previous_font);
    if (g_page == Page::Diagnostics)
        draw_text(dc, client.right - 265, client.bottom - 31, std::wstring(ui(L"RUNTIME: ", L"ÇALIŞMA: ")) + localized(status), kAccentLight, g_micro_font);

    SetMapMode(dc, MM_TEXT);
    BitBlt(output, 0, 0, physical.right, physical.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, previous_bitmap);
    DeleteObject(bitmap);
    DeleteDC(dc);
    EndPaint(window, &ps);
}

void open_window() {
    ShowWindow(g_window, SW_SHOW);
    ShowWindow(g_window, SW_RESTORE);
    SetForegroundWindow(g_window);
}

void tray_menu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, kTrayOpen, ui(L"Open SkyMacro", L"SkyMacro'ı aç"));
    AppendMenuW(menu, MF_STRING, kTrayToggle,
        g_engine && g_engine->enabled() ? L"Pause engine" : L"Enable engine");
    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(g_window);
    TrackPopupMenu(menu, TPM_LEFTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON,
                   cursor.x, cursor.y, 0, g_window, nullptr);
    PostMessageW(g_window, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == g_taskbar_created && g_taskbar_created != 0) {
        g_tray_added = false;
        update_tray();
        return 0;
    }
    switch (message) {
    case WM_CREATE: {
        g_window = window;
        g_dpi = GetDpiForWindow(window);
        create_controls();
        g_engine = std::make_unique<sky::Engine>(report_from_worker);
        g_input_capture = std::make_unique<sky::RawInputCapture>(*g_engine);
        if (g_input_capture->start())
            log_line(ui(L"Dedicated Raw Input thread and buffered mouse/keyboard capture active", L"Özel Raw Input iş parçacığı ve tamponlu fare/klavye yakalama etkin"));
        else
            log_line(ui(L"Raw Input unavailable; legacy mouse polling enabled", L"Raw Input kullanılamıyor; eski fare sorgulaması etkin"));
        if (!sky::profiles::exists(L"Default")) {
            if (!sky::profiles::save(L"Default", sky::profiles::default_script()))
                feedback(ui(L"Could not create default profile", L"Varsayılan profil oluşturulamadı"));
        }
        select_profile(L"Default");
        update_toggle_text();
        update_tray();
        SetTimer(window, kRefreshTimer, 500, nullptr);
        return 0;
    }
    case WM_SIZE:
        if (g_editor) layout();
        InvalidateRect(window, nullptr, TRUE);
        return 0;
    case WM_DPICHANGED: {
        g_dpi = HIWORD(wp);
        const RECT* recommended = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(window, nullptr, recommended->left, recommended->top,
                     recommended->right - recommended->left,
                     recommended->bottom - recommended->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        refresh_control_fonts();
        layout();
        InvalidateRect(window, nullptr, TRUE);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* info = reinterpret_cast<MINMAXINFO*>(lp);
        info->ptMinTrackSize = POINT{scale(990), scale(715)};
        return 0;
    }
    case WM_PAINT:
        paint(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        HDC dc = reinterpret_cast<HDC>(wp);
        const HWND child = reinterpret_cast<HWND>(lp);
        const bool code_surface = child == g_editor || child == g_log || child == g_reference;
        SetTextColor(dc, kText);
        SetBkColor(dc, code_surface ? kEditorBg : kPanel);
        return reinterpret_cast<LRESULT>(code_surface ? g_editor_brush : g_panel_brush);
    }
    case WM_DRAWITEM: {
        const auto& draw = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        if (draw.CtlType == ODT_BUTTON) paint_button(draw);
        else if (draw.CtlType == ODT_LISTBOX) paint_profile(draw);
        return TRUE;
    }
    case WM_MEASUREITEM: {
        auto* item = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
        if (item->CtlID == kProfiles) { item->itemHeight = scale(38); return TRUE; }
        break;
    }
    case WM_TIMER:
        if (wp == kRefreshTimer) {
            if (!g_tray_added) update_tray();
            InvalidateRect(window, nullptr, FALSE);
        }
        return 0;
    case kReportMessage: {
        std::unique_ptr<std::wstring> report(reinterpret_cast<std::wstring*>(lp));
        if (report) log_line(*report);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case kTrayMessage:
        if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) open_window();
        else if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) tray_menu();
        return 0;
    case WM_COMMAND: {
        const int id = LOWORD(wp);
        const int notification = HIWORD(wp);
        if (id == kEditor && notification == EN_CHANGE && !g_loading) {
            g_dirty = true;
            InvalidateRect(window, nullptr, FALSE);
        }
        if (id == kProfiles && notification == LBN_SELCHANGE && !g_loading) {
            const auto selected = SendMessageW(g_list, LB_GETCURSEL, 0, 0);
            if (selected != LB_ERR) {
                wchar_t item[128]{};
                SendMessageW(g_list, LB_GETTEXT, selected, reinterpret_cast<LPARAM>(item));
                select_profile(item);
            }
        }
        if (id == kToggle || id == kTrayToggle) toggle_engine();
        else if (id == kTrayOpen) open_window();
        else if (id == kSave) save_current();
        else if (id == kApply) apply_current();
        else if (id == kCheck) validate_current();
        else if (id == kNew) create_profile(false);
        else if (id == kClone) create_profile(true);
        else if (id == kDelete) delete_profile();
        else if (id == kImport) transfer_profile(true);
        else if (id == kExport) transfer_profile(false);
        else if (id == kTabEditor) show_page(Page::Editor);
        else if (id == kTabDiagnostics) show_page(Page::Diagnostics);
        else if (id == kTabReference) show_page(Page::Reference);
        else if (id == kLanguage) {
            g_language = g_language == Language::English ? Language::Turkish : Language::English;
            if (!save_language()) feedback(ui(L"Could not persist language selection", L"Dil tercihi kaydedilemedi"));
            refresh_language();
        }
        return 0;
    }
    case WM_CLOSE:
        ShowWindow(window, SW_HIDE);
        log_line(ui(L"Window hidden; engine stays active in the tray", L"Pencere gizlendi; motor bildirim alanında etkin kalır"));
        return 0;
    case WM_DESTROY:
        KillTimer(window, kRefreshTimer);
        // The capture thread owns Raw Input registration and must stop before Engine.
        if (g_input_capture) { g_input_capture->stop(); g_input_capture.reset(); }
        if (g_engine) { g_engine->stop(); g_engine.reset(); }
        if (g_tray_added) {
            NOTIFYICONDATAW icon{};
            icon.cbSize = sizeof(icon);
            icon.hWnd = window;
            icon.uID = 1;
            Shell_NotifyIconW(NIM_DELETE, &icon);
        }
        DeleteObject(g_body_font);
        DeleteObject(g_heading_font);
        DeleteObject(g_micro_font);
        DeleteObject(g_code_font);
        DeleteObject(g_control_body_font);
        DeleteObject(g_control_micro_font);
        DeleteObject(g_editor_brush);
        DeleteObject(g_panel_brush);
        if (g_rich_module) FreeLibrary(g_rich_module);
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wp, lp);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    HANDLE mutex = CreateMutexW(nullptr, TRUE, kMutexName);
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(kWindowClass, nullptr);
        if (existing) { ShowWindow(existing, SW_RESTORE); SetForegroundWindow(existing); }
        CloseHandle(mutex);
        return 0;
    }
    if (!SetPriorityClass(GetCurrentProcess(), REALTIME_PRIORITY_CLASS) ||
        !SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL)) {
        MessageBoxW(nullptr, ui(L"Realtime process and time-critical thread priority could not be enabled.", L"Gerçek zamanlı işlem ve zaman açısından kritik iş parçacığı önceliği etkinleştirilemedi"),
                    L"SkyMacro", MB_OK | MB_ICONERROR);
        CloseHandle(mutex);
        return 4;
    }
    g_instance = instance;
    g_dpi = GetDpiForSystem();
    load_language();
    timeBeginPeriod(1);
    g_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSEXW cls{};
    cls.cbSize = sizeof(cls);
    cls.lpfnWndProc = window_proc;
    cls.hInstance = instance;
    cls.lpszClassName = kWindowClass;
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cls.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(kAppIconResource));
    cls.hIconSm = LoadIconW(instance, MAKEINTRESOURCEW(kAppIconResource));
    cls.hbrBackground = nullptr;
    if (!RegisterClassExW(&cls)) {
        timeEndPeriod(1);
        CloseHandle(mutex);
        return 2;
    }
    const int width = scale(1110);
    const int height = scale(760);
    const int x = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - height) / 2;
    HWND window = CreateWindowExW(WS_EX_APPWINDOW, kWindowClass, ui(L"SkyMacro - Automation Studio", L"SkyMacro - Otomasyon Stüdyosu"),
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, width, height,
        nullptr, nullptr, instance, nullptr);
    if (!window) {
        timeEndPeriod(1);
        CloseHandle(mutex);
        return 3;
    }
    const BOOL dark_titlebar = TRUE;
    // Supported on current Windows 10/11 builds; ignored if DWM does not support it.
    DwmSetWindowAttribute(window, 20, &dark_titlebar, sizeof(dark_titlebar));
    ShowWindow(window, show == SW_HIDE ? SW_SHOW : show);
    UpdateWindow(window);
    ACCEL shortcuts[] = {
        {static_cast<BYTE>(FVIRTKEY | FCONTROL), static_cast<WORD>('S'), kSave},
        {static_cast<BYTE>(FVIRTKEY | FCONTROL), VK_RETURN, kApply},
        {FVIRTKEY, VK_F5, kApply}
    };
    HACCEL accelerators = CreateAcceleratorTableW(shortcuts, static_cast<int>(ARRAYSIZE(shortcuts)));
    MSG message{};
    for (;;) {
        const BOOL received = GetMessageW(&message, nullptr, 0, 0);
        if (received == 0) break;
        if (received == -1) continue;
        if (!accelerators || !TranslateAcceleratorW(window, accelerators, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    if (accelerators) DestroyAcceleratorTable(accelerators);
    timeEndPeriod(1);
    CloseHandle(mutex);
    return static_cast<int>(message.wParam);
}
