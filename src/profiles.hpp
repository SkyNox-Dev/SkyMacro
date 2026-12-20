#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace sky::profiles {

[[nodiscard]] std::filesystem::path directory();
[[nodiscard]] std::vector<std::wstring> list();
[[nodiscard]] bool valid_name(const std::wstring& name);
[[nodiscard]] bool exists(const std::wstring& name);
[[nodiscard]] bool load(const std::wstring& name, std::string& content);
[[nodiscard]] bool save(const std::wstring& name, const std::string& content);
[[nodiscard]] bool erase(const std::wstring& name);
[[nodiscard]] std::string default_script();

[[nodiscard]] std::string to_utf8(const std::wstring& value);
[[nodiscard]] std::wstring from_utf8(const std::string& value);

} // namespace sky::profiles
