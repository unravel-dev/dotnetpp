#include "clr_jit.h"
#include "clr_bridge.h"
#include "clr_exception.h"
#include "clr_internal_call.h"
#include "clr_logger.h"
#include "clr_path_utils.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>

namespace clr
{

namespace
{
std::unique_ptr<compiler_paths> g_comp_paths;

/// The highest versioned subdirectory of base whose major.minor is target's; empty when none is.
auto pick_matching_version_subdir(const std::string& base, const std::vector<int>& target) -> std::string
{
	std::string best;
	std::vector<int> best_version;
	for(const auto& name : path_utils::list_subdirectories(base))
	{
		const auto version = path_utils::parse_version(name);
		const bool matches = version.size() >= 2 && target.size() >= 2 && version[0] == target[0] &&
							 version[1] == target[1] && name.find('-') == std::string::npos;
		if(matches && (best.empty() || std::lexicographical_compare(best_version.begin(),
																	best_version.end(),
																	version.begin(),
																	version.end())))
		{
			best = name;
			best_version = version;
		}
	}
	return best;
}

/// The dotnet roots the C# compiler and the framework reference assemblies are looked for in: the root of the
/// started runtime first, then the roots init searches and the usual install places.
auto get_compiler_roots() -> std::vector<std::string>
{
	std::vector<std::string> roots;
	if(!bridge_detail::dotnet_root().empty())
	{
		roots.push_back(bridge_detail::dotnet_root());
	}
	for(const auto& path : bridge_detail::candidate_dotnet_roots(g_comp_paths ? g_comp_paths->config_dir : std::string{}))
	{
		roots.push_back(path);
	}
	for(const auto& path : get_common_library_paths())
	{
		roots.push_back(path);
	}
	return roots;
}

/*
 * Directory with the framework reference assemblies of the target framework
 * (CLRPP_DOTNET_VERSION). Unlike mcs, csc has no implicit standard library, so
 * compile commands reference all of these. The bridge build copies them beside
 * the bridge (ref/net<version>), which pins the script API surface whatever SDK
 * is installed; an installed targeting pack of exactly that version is the
 * fallback. A pack of another version is never used: scripts compiled against
 * a newer surface fail to load types on an older runtime (GetTypes returns
 * empty via ReflectionTypeLoadException) and can use APIs it lacks.
 */
auto find_reference_assemblies_dir() -> std::string
{
	if(g_comp_paths && !g_comp_paths->reference_assemblies_dir.empty())
	{
		return g_comp_paths->reference_assemblies_dir;
	}

	const auto tfm = "net" + get_dotnet_version();
	const auto& bridge = bridge_detail::managed_assembly_path();
	const auto slash = bridge.find_last_of("/\\");
	if(slash != std::string::npos)
	{
		const auto reference_root = path_utils::path_join(bridge.substr(0, slash), reference_assemblies_dir_name());
		const auto pinned = path_utils::path_join(reference_root, tfm);
		if(path_utils::path_exists(pinned))
		{
			return pinned;
		}
	}

	const auto target = path_utils::parse_version(get_dotnet_version());
	for(const auto& root : get_compiler_roots())
	{
		auto packs = root + "/packs/Microsoft.NETCore.App.Ref";
		auto version = pick_matching_version_subdir(packs, target);
		if(version.empty())
		{
			continue;
		}

		auto ref_dir = packs + "/" + version + "/ref/" + tfm;
		if(path_utils::path_exists(ref_dir))
		{
			return ref_dir;
		}
	}
	return {};
}

/// The C# version a project of the target framework defaults to (net5.0 -> 9, ..., net10.0 -> 14).
/// csc gets it explicitly, so the compiler of a newer SDK accepts no syntax the target's lacks.
auto csharp_language_version() -> std::string
{
	constexpr int CSHARP_VERSION_ABOVE_DOTNET_MAJOR = 4;
	const auto version = path_utils::parse_version(get_dotnet_version());
	return version.empty() ? std::string("default") : std::to_string(version[0] + CSHARP_VERSION_ABOVE_DOTNET_MAJOR);
}

auto clr_dotnet_executable() -> std::string
{
	if(g_comp_paths && !g_comp_paths->msc_executable.empty())
	{
		return g_comp_paths->msc_executable;
	}

	const auto& root = bridge_detail::dotnet_root();
	if(!root.empty())
	{
#ifdef _WIN32
		auto candidate = root + "\\dotnet.exe";
#else
		auto candidate = root + "/dotnet";
#endif
		if(path_utils::path_exists(candidate))
		{
			return candidate;
		}
	}
	return "dotnet";
}

/// The Roslyn compiler of an SDK folder (<root>/sdk/<version>).
auto get_sdk_csc_dll(const std::string& sdk_dir) -> std::string
{
	return sdk_dir + "/Roslyn/bincore/csc.dll";
}

/// The SDK whose compiler compile() runs: its version and csc.dll, both empty when there is none.
struct compiler_sdk
{
	std::string version;
	std::string csc_dll;
};

/// The SDK of sdk_dir whose compiler builds for target (major.minor): the highest of the target's major.minor,
/// else the highest newer one. The compiler of an older SDK lacks the target's C# version. Empty when none
/// qualifies.
auto pick_compiler_sdk(const std::string& sdk_dir, const std::vector<int>& target) -> std::string
{
	std::string best;
	std::vector<int> best_version;
	bool best_matches = false;
	for(const auto& name : path_utils::list_subdirectories(sdk_dir))
	{
		const auto version = path_utils::parse_version(name);
		const bool is_too_old = version.empty() || (!target.empty() && version[0] < target[0]);
		if(is_too_old || !path_utils::path_exists(get_sdk_csc_dll(path_utils::path_join(sdk_dir, name))))
		{
			continue;
		}
		const bool matches = version.size() >= 2 && target.size() >= 2 && version[0] == target[0] &&
							 version[1] == target[1];
		const bool is_better = best.empty() || (matches != best_matches
													? matches
													: std::lexicographical_compare(best_version.begin(),
																				   best_version.end(),
																				   version.begin(),
																				   version.end()));
		if(is_better)
		{
			best = name;
			best_version = version;
			best_matches = matches;
		}
	}
	return best;
}

/// The Roslyn compiler shipped with the preferred / newest SDK of the first root that has one.
auto find_compiler_sdk() -> compiler_sdk
{
	const auto target = path_utils::parse_version(get_dotnet_version());
	for(const auto& root : get_compiler_roots())
	{
		const auto sdk_dir = root + "/sdk";
		const auto version = pick_compiler_sdk(sdk_dir, target);
		if(!version.empty())
		{
			return {version, get_sdk_csc_dll(sdk_dir + "/" + version)};
		}
	}
	return {};
}

auto find_csc_dll() -> std::string
{
	return find_compiler_sdk().csc_dll;
}

/// The subfolders of folder (a runtime's or the SDKs' folder of each root) whose names start with a version,
/// with the root they are in. keep picks which, by the subfolder's path.
template<typename Keep>
void append_installs(const std::string& root,
					 const std::string& folder,
					 const Keep& keep,
					 std::vector<dotnet_install>& installs)
{
	for(const auto& name : path_utils::list_subdirectories(folder))
	{
		if(!path_utils::parse_version(name).empty() && keep(path_utils::path_join(folder, name)))
		{
			installs.push_back({root, name});
		}
	}
}

auto quote(const std::string& word) -> std::string
{
	return "\"" + word + "\"";
}

auto quote_if_needed(std::string s) -> std::string
{
	if(s.find_first_of(" \t\"") != std::string::npos)
	{
		std::string out = "\"";
		for(char c : s)
		{
			out += (c == '"') ? "\\\"" : std::string(1, c);
		}
		out += "\"";
		return out;
	}
	return s;
}

/// The framework reference assemblies, looked up for each compile: init finds the ones beside the bridge, so
/// what a compile before it used does not stay.
auto framework_references() -> std::vector<std::string>
{
	std::vector<std::string> result;
	auto dir = find_reference_assemblies_dir();
	if(dir.empty())
	{
		log_message("clrpp: framework reference assemblies not found (packs/Microsoft.NETCore.App.Ref); "
					"install a .NET SDK or set compiler_paths::reference_assemblies_dir - "
					"compilation will fail with CS0518 errors",
					"error");
		return result;
	}
	for(const auto& name : path_utils::list_files(dir, ".dll"))
	{
		result.push_back(dir + "/" + name);
	}
	return result;
}

enum class csc_arg_style
{
	command_line, // -reference:path
	response_file // -r:path (and quoted where needed)
};

/// Shared csc option list for command-line and .rsp flavors.
auto build_csc_args(const compiler_params& params, csc_arg_style style) -> std::vector<std::string>
{
	const bool rsp = style == csc_arg_style::response_file;
	const char* reference_prefix = rsp ? "-r:" : "-reference:";

	std::vector<std::string> args;
	args.emplace_back("-nologo");
	args.emplace_back("-nostdlib+");
	args.emplace_back("-langversion:" + csharp_language_version());

	for(const auto& ref : framework_references())
	{
		args.emplace_back(std::string(reference_prefix) + (rsp ? quote_if_needed(ref) : ref));
	}

	if(!params.output_type.empty())
	{
		args.emplace_back("-target:" + params.output_type);
	}

	if(!params.output_name.empty())
	{
		args.emplace_back("-out:" + (rsp ? quote_if_needed(params.output_name) : params.output_name));
	}

	if(!params.output_doc_name.empty())
	{
		args.emplace_back("-doc:" + (rsp ? quote_if_needed(params.output_doc_name) : params.output_doc_name));
		if(params.suppress_doc_warnings)
		{
			// XML doc warnings: badly formed / param / cref / include / missing /
			// typeparam / paramref (CS1570-CS1592, CS1710-CS1712, CS1723, CS1734-CS1735).
			args.emplace_back(
				"-nowarn:1570,1571,1572,1573,1574,1580,1581,1584,1587,1589,1590,1591,1592,"
				"1710,1711,1712,1723,1734,1735");
		}
	}

	if(params.suppress_unassigned_field_warnings)
	{
		args.emplace_back("-nowarn:0649");
	}

	if(!params.debug)
	{
		args.emplace_back("-optimize");
	}
	if(params.debug || params.debug_symbols)
	{
		args.emplace_back("-debug:portable");
	}

	if(params.unsafe)
	{
		args.emplace_back("-unsafe");
	}

	for(const auto& define : params.defines)
	{
		args.emplace_back("-define:" + define);
	}

	if(!params.references_locations.empty())
	{
		std::string arg = "-lib:";
		for(size_t i = 0; i < params.references_locations.size(); ++i)
		{
			if(i)
			{
				arg += ",";
			}
			arg += rsp ? quote_if_needed(params.references_locations[i]) : params.references_locations[i];
		}
		args.emplace_back(arg);
	}

	if(!params.references.empty())
	{
		if(rsp)
		{
			for(const auto& ref : params.references)
			{
				args.emplace_back(std::string(reference_prefix) + quote_if_needed(ref));
			}
		}
		else
		{
			std::string arg = "-reference:";
			for(size_t i = 0; i < params.references.size(); ++i)
			{
				if(i)
				{
					arg += ",";
				}
				arg += params.references[i];
			}
			args.emplace_back(arg);
		}
	}

	for(const auto& path : params.files)
	{
		args.emplace_back(rsp ? quote_if_needed(path) : path);
	}

	return args;
}

/// Resolve `dotnet exec csc.dll` (or a bare `csc` fallback).
auto make_csc_command() -> compile_cmd
{
	compile_cmd cmd;
	cmd.cmd = clr_dotnet_executable();

	auto csc = find_csc_dll();
	if(!csc.empty())
	{
		cmd.args.emplace_back("exec");
		cmd.args.emplace_back(csc);
	}
	else
	{
		cmd.cmd = "csc";
	}
	return cmd;
}

auto join_command(const compile_cmd& detailed) -> std::string
{
	std::string command = quote(detailed.cmd);
	for(const auto& arg : detailed.args)
	{
		command += " ";
		command += quote_if_needed(arg);
	}
#ifdef _WIN32
	command = quote(command);
#endif
	return command;
}

/*
 * Translate interpreter_config into the runtime's environment switches.
 * Must run before hostfxr/coreclr are loaded - the runtime samples these
 * variables once during startup. Pre-existing environment values are left
 * alone so external overrides (shell, CI, debugging sessions) keep priority.
 */
void apply_interpreter_config(const interpreter_config& interp)
{
	if(interp.interp_mode != interpreter_config::mode::forced)
	{
		return;
	}

	const char* name = "DOTNET_InterpMode";
	const char* value = "1";
	if(!path_utils::get_env(name).empty())
	{
		log_message(std::string("clrpp: ") + name + " already set in environment; keeping it", "info");
		return;
	}

	path_utils::set_env(name, value);
	log_message(std::string("clrpp: ") + name + "=" + value, "info");
	log_message("clrpp: coreclr interpreter forced; runtimes without the interpreter "
				"ignore this switch and run under the JIT",
				"info");
}
} // namespace

auto get_common_library_names() -> const std::vector<std::string>&
{
#ifdef _WIN32
	static const std::vector<std::string> names{"hostfxr", "coreclr"};
#else
	static const std::vector<std::string> names{"libhostfxr", "libcoreclr"};
#endif
	return names;
}

auto get_common_library_names_for_deploy() -> const std::vector<std::string>&
{
	// The runtime is resolved from the installed dotnet root; nothing to deploy.
	static const std::vector<std::string> names{};
	return names;
}

auto get_common_library_paths() -> const std::vector<std::string>&
{
	// Snap SDK layout differs by package generation: the classic
	// `dotnet-sdk` snap uses `current/` as DOTNET_ROOT, while versioned
	// snaps (`dotnet-sdk-80` / `-90` / `-100`) keep the host under
	// `current/usr/lib/dotnet`. `/snap` is usually a symlink to
	// `/var/lib/snapd/snap`; both mounts are listed for distros that
	// only expose one of them.
	static const std::vector<std::string> paths{
		"C:/Program Files/dotnet",
		"/usr/share/dotnet",
		"/usr/lib/dotnet",
		"/usr/local/share/dotnet",
		"/opt/dotnet",
		"/snap/bin",
		"/snap/dotnet-sdk/current",
		"/snap/dotnet-sdk/current/usr/lib/dotnet",
		"/snap/dotnet-sdk-90/current",
		"/snap/dotnet-sdk-90/current/usr/lib/dotnet",
		"/snap/dotnet-sdk-100/current",
		"/snap/dotnet-sdk-100/current/usr/lib/dotnet",
		"/var/lib/snapd/snap/dotnet-sdk/current",
		"/var/lib/snapd/snap/dotnet-sdk/current/usr/lib/dotnet",
		"/var/lib/snapd/snap/dotnet-sdk-90/current",
		"/var/lib/snapd/snap/dotnet-sdk-90/current/usr/lib/dotnet",
		"/var/lib/snapd/snap/dotnet-sdk-100/current",
		"/var/lib/snapd/snap/dotnet-sdk-100/current/usr/lib/dotnet",
	};
	return paths;
}

auto get_common_config_paths() -> const std::vector<std::string>&
{
	return get_common_library_paths();
}

auto get_common_executable_names() -> const std::vector<std::string>&
{
#ifdef _WIN32
	static const std::vector<std::string> names{"dotnet.exe"};
#else
	static const std::vector<std::string> names{"dotnet"};
#endif
	return names;
}

auto get_common_executable_paths() -> const std::vector<std::string>&
{
	return get_common_library_paths();
}

auto init(const compiler_paths& paths, const debugging_config& debugging, const interpreter_config& interpreter)
	-> bool
{
	g_comp_paths = std::make_unique<compiler_paths>(paths);

	set_log_handler("default", [](const std::string& msg) { std::cout << msg << std::endl; });

	if(debugging.enable_debugging)
	{
		// CoreCLR debuggers attach through the runtime directly (vsdbg /
		// netcoredbg); nothing to configure on the embedding side.
		log_message("clrpp: managed debugging is handled by the coreclr debugger services", "info");
	}

	apply_interpreter_config(interpreter);

	if(!bridge_detail::initialize(paths.assembly_dir,
								  paths.config_dir,
								  paths.managed_dir,
								  paths.dotnet_version,
								  paths.preferred_dotnet_version,
								  paths.host))
	{
		return false;
	}

	log_message("coreclr runtime loaded from: " + bridge_detail::dotnet_root(), "trace");
	return true;
}

auto get_core_assembly_path() -> std::string
{
	// Reported as the runtime root; coreclr has no standalone mscorlib.
	return bridge_detail::dotnet_root();
}

auto get_dotnet_version() -> const std::string&
{
	return bridge_detail::dotnet_version();
}

auto get_runtime_host() -> runtime_host
{
	return bridge_detail::active_host();
}

auto get_preferred_dotnet_version() -> const std::string&
{
	return bridge_detail::preferred_dotnet_version();
}

auto get_runtime_version() -> const std::string&
{
	return bridge_detail::runtime_version();
}

auto get_runtime_framework_dir() -> const std::string&
{
	return bridge_detail::runtime_framework_dir();
}

auto is_preferred_runtime() -> bool
{
	const auto running = path_utils::parse_version(get_runtime_version());
	const auto preferred = path_utils::parse_version(get_preferred_dotnet_version());
	return !running.empty() && !preferred.empty() && running[0] == preferred[0];
}

auto find_dotnet_installs(const compiler_paths& paths) -> dotnet_installs
{
	dotnet_installs found;
	found.roots = bridge_detail::candidate_dotnet_roots(paths.config_dir);
	if(paths.config_dir.empty())
	{
		found.dotnet_root_variable = path_utils::get_env("DOTNET_ROOT");
	}
	const auto any = [](const std::string&)
	{
		return true;
	};
	const auto has_compiler = [](const std::string& sdk_dir)
	{
		return path_utils::path_exists(get_sdk_csc_dll(sdk_dir));
	};
	for(const auto& root : found.roots)
	{
		append_installs(root,
						path_utils::path_join(path_utils::path_join(root, "shared"), "Microsoft.NETCore.App"),
						any,
						found.runtimes);
		append_installs(root, path_utils::path_join(root, "sdk"), has_compiler, found.sdks);
	}
	return found;
}

auto get_compiler_sdk_version() -> std::string
{
	return find_compiler_sdk().version;
}

void shutdown()
{
	bridge_detail::terminate();
	g_comp_paths.reset();
}

auto create_compile_command(const compiler_params& params) -> std::string
{
	return join_command(create_compile_command_detailed(params));
}

auto create_compile_command_detailed(const compiler_params& params) -> compile_cmd
{
	auto cmd = make_csc_command();
	for(auto& arg : build_csc_args(params, csc_arg_style::command_line))
	{
		cmd.args.emplace_back(std::move(arg));
	}
	return cmd;
}

auto create_compile_rsp(const compiler_params& p) -> std::string
{
	std::ostringstream rsp;
	for(const auto& arg : build_csc_args(p, csc_arg_style::response_file))
	{
		rsp << arg << "\n";
	}
	return rsp.str();
}

auto create_compile_command_detailed_rsp(const compiler_params& p, const std::string& rsp_file)
	-> compile_cmd
{
	auto cmd = make_csc_command();
	{
		std::ofstream rsp_file_stream(rsp_file);
		rsp_file_stream << create_compile_rsp(p);
	}
	cmd.args.emplace_back("@" + quote_if_needed(rsp_file));
	return cmd;
}

auto compile(const compiler_params& params) -> bool
{
	// The full reference set exceeds command line limits; go through an rsp.
	auto rsp_file = params.output_name + ".rsp";
	auto detailed = create_compile_command_detailed_rsp(params, rsp_file);

	std::string command = join_command(detailed);
	std::cout << command << std::endl;
	auto result = std::system(command.c_str()) == 0;
	std::remove(rsp_file.c_str());

	if(result)
	{
		// Part of compilation on this backend: rewrite mono-style
		// [InternalCall] externs with real bodies (see clr_internal_call.h).
		result = weave_assembly(params.output_name, params.references_locations);
	}

	return result;
}

auto is_debugger_attached() -> bool
{
	// Answered managed-side via System.Diagnostics.Debugger.IsAttached.
	if(!bridge_alive())
	{
		return false;
	}
	return bridge().is_debugger_attached() != 0;
}

} // namespace clr
