#pragma once

#include "clr_config.h"

#include <string>
#include <vector>

namespace clr
{
namespace path_utils
{

/// UTF-8 to hostfxr/Win32 path encoding (wstring on Windows, passthrough elsewhere), and back.
#ifdef _WIN32
auto to_native_path(const std::string& utf8) -> std::wstring;
auto from_native_path(const std::wstring& native) -> std::string;
#else
auto to_native_path(const std::string& utf8) -> std::string;
auto from_native_path(const std::string& native) -> std::string;
#endif

auto path_join(const std::string& a, const std::string& b) -> std::string;

auto path_exists(const std::string& path) -> bool;

/// The file of the running program; empty when the system does not tell.
auto current_executable_path() -> std::string;

auto current_directory() -> std::string;

auto list_subdirectories(const std::string& dir) -> std::vector<std::string>;

auto list_files(const std::string& dir, const std::string& extension) -> std::vector<std::string>;

auto parse_version(const std::string& text) -> std::vector<int>;

/// Highest versioned subdirectory of `base`. When `preferred` is non-empty
/// (e.g. {9,0} from "9.0" / "net9.0"), prefer names whose major[/minor]
/// match and only fall back to the global highest if nothing matches.
auto pick_highest_version_subdir(const std::string& base) -> std::string;
auto pick_highest_version_subdir(const std::string& base, const std::vector<int>& preferred)
	-> std::string;

auto pick_highest_version_dir(const std::string& base) -> std::string;

auto get_env(const char* name) -> std::string;

/// Set a process environment variable, overwriting any existing value. On
/// Windows both the Win32 and CRT environment copies are updated so the value
/// is visible to GetEnvironmentVariable (which coreclr's config reader uses)
/// as well as getenv.
void set_env(const char* name, const std::string& value);

} // namespace path_utils
} // namespace clr
