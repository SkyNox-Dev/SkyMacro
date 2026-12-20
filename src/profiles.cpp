#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>
#include <knownfolders.h>

#include "profiles.hpp"

#include <algorithm>
#include <cwctype>
#include <fstream>
#include <iterator>

namespace sky::profiles {
namespace fs = std::filesystem;

std::string to_utf8(const std::wstring& value) {
    if (value.empty()) return {};
    const int count = WideCharToMultiByte(CP_UTF8, 0, value.data(),
        static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (!count) return {};
    std::string output(static_cast<std::size_t>(count), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                        output.data(), count, nullptr, nullptr);
    return output;
}

std::wstring from_utf8(const std::string& value) {
    if (value.empty()) return {};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (!count) return {};
    std::wstring output(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                        static_cast<int>(value.size()), output.data(), count);
    return output;
}

fs::path directory() {
    PWSTR raw = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &raw)))
        return {};
    fs::path result(raw);
    CoTaskMemFree(raw);
    result /= L"SkyMacro";
    result /= L"Profiles";
    std::error_code error;
    fs::create_directories(result, error);
    return error ? fs::path{} : result;
}

bool valid_name(const std::wstring& name) {
    if (name.empty() || name.size() > 64 || name.front() == L' ' || name.back() == L' ')
        return false;
    if (name.back() == L'.') return false;
    for (const wchar_t character : name) {
        if (!std::iswalnum(character) && character != L' ' && character != L'_' && character != L'-')
            return false;
    }
    return true;
}

fs::path path_for(const std::wstring& name) {
    const fs::path base = directory();
    if (base.empty() || !valid_name(name)) return {};
    return base / (name + L".lua");
}

bool exists(const std::wstring& name) {
    const fs::path path = path_for(name);
    return !path.empty() && fs::is_regular_file(path);
}

bool load(const std::wstring& name, std::string& content) {
    const fs::path path = path_for(name);
    if (path.empty()) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::string data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (data.size() > 1048576) return false;
    content = std::move(data);
    return true;
}

bool save(const std::wstring& name, const std::string& content) {
    const fs::path path = path_for(name);
    if (path.empty() || content.size() > 1048576) return false;
    const fs::path temporary = path.wstring() + L".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file || !file.write(content.data(), static_cast<std::streamsize>(content.size())))
            return false;
        file.flush();
        if (!file) return false;
    }
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return false;
    return true;
}

bool erase(const std::wstring& name) {
    const fs::path path = path_for(name);
    return !path.empty() && DeleteFileW(path.c_str()) != 0;
}

std::vector<std::wstring> list() {
    std::vector<std::wstring> values;
    const fs::path base = directory();
    if (base.empty()) return values;
    std::error_code error;
    for (const fs::directory_entry& entry : fs::directory_iterator(base, error)) {
        if (error) break;
        if (entry.is_regular_file() && entry.path().extension() == L".lua") {
            const auto name = entry.path().stem().wstring();
            if (valid_name(name)) values.push_back(name);
        }
    }
    std::sort(values.begin(), values.end());
    return values;
}

std::string default_script() {
    return R"lua(EnablePrimaryMouseButtonEvents(true)

function OnEvent(event, arg)
    -- Sonsuz döngü ile sürekli olayları kontrol et
    while true do
        -- Caps Lock açıkken script aktif olur
        if IsKeyLockOn("capslock") then
            -- Sol mouse tuşu basılıysa recoil kontrolü başlar
            if IsMouseButtonPressed(1) then
                local sideSwitch = true -- Yana kaydırma yönünü değiştirmek için değişken
                repeat
                    -- Dikey geri tepme (recoil) kontrolü
                    MoveMouseRelative(0, 8) -- Aşağı çekme
                    Sleep(15)

                    -- Yana recoil kontrolü: sağa ve sola dönüşümlü kaydırma
                    if sideSwitch then
                        MoveMouseRelative(1, 0) -- Hafif sağa
                    else
                        MoveMouseRelative(-1, 0) -- Hafif sola
                    end
                    sideSwitch = not sideSwitch -- Her turda yön değiştir

                    Sleep(15) -- Stabil hareket için bekleme süresi
                until not IsMouseButtonPressed(1) -- Sol tık bırakılınca döngü durur
            end
        end
        Sleep(1) -- CPU'yu yormamak için ana döngüde kısa bekleme
    end
end
)lua";
}

} // namespace sky::profiles
