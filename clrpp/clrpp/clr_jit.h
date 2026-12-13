#pragma once

#include "clr_config.h"

namespace clr
{

struct compiler_paths
{
	/// Directory containing Clrpp.Managed.dll (+ runtimeconfig). Defaults to
	/// the current working directory.
	std::string assembly_dir;

	/// Optional explicit dotnet root (directory containing host/fxr).
	std::string config_dir;

	/// Optional explicit compiler executable (defaults to "dotnet").
	std::string msc_executable;

	/// Optional explicit directory with framework reference assemblies
	/// (the netX.Y folder under packs/Microsoft.NETCore.App.Ref/<ver>/ref).
	/// When empty it is auto-detected from the dotnet root.
	std::string reference_assemblies_dir;

	/// Subfolder name probed for the managed bridge (Clrpp.Managed.dll)
	/// under assembly_dir, the executable directory and the working
	/// directory. Defaults to the compile-time CLRPP_MANAGED_DIR ("clrpp").
	/// Use assembly_dir to point at an explicit bridge location instead.
	std::string managed_dir = managed_runtime_dir();

	/// Target .NET version as major.minor (e.g. "10.0"): the framework scripts
	/// compile against and the oldest runtime major that may start. Written
	/// into the fallback runtimeconfig and retrievable via get_dotnet_version()
	/// so tooling (csproj generation) stays consistent.
	std::string dotnet_version = default_dotnet_version();

	/// Preferred runtime version as major.minor (e.g. "10.0"): the newest installed release of
	/// its major is started. Without one, the newest runtime at or above dotnet_version is the
	/// fallback (is_preferred_runtime() is then false).
	std::string preferred_dotnet_version = clr::preferred_dotnet_version();

	/// How the runtime is started. config_dir, when set, is the dotnet root for either host.
	runtime_host host = runtime_host::automatic;
};

struct debugging_config
{
	bool enable_debugging = false;
	std::string address = "127.0.0.1";
	uint32_t port = 55555;
	uint32_t loglevel = 0;
};

/*
 * CoreCLR interpreter toggle. Env vars are applied in clr::init before
 * hostfxr loads. Pre-existing DOTNET_InterpMode in the process environment
 * is never overridden.
 *
 * On no-JIT runtimes (e.g. iOS packs) the interpreter is enabled by the
 * runtime itself - leave mode::automatic. Use mode::forced only to exercise
 * InterpMode=1 on a JIT-capable runtime that ships the interpreter.
 */
struct interpreter_config
{
	enum class mode
	{
		/// Leave the environment alone (default).
		automatic,
		/// Force DOTNET_InterpMode=1 (R2R where available, interpret the rest).
		forced
	};

	mode interp_mode = mode::automatic;
};

auto init(const compiler_paths& paths = {}, const debugging_config& debugging = {},
		  const interpreter_config& interpreter = {}) -> bool;
auto get_core_assembly_path() -> std::string;
void shutdown();

/// Target .NET version (major.minor, e.g. "10.0") configured at init.
auto get_dotnet_version() -> const std::string&;

/// The host that started the runtime (hostfxr or coreclr, never automatic) once init succeeded.
auto get_runtime_host() -> runtime_host;

/// Preferred runtime version (major.minor) configured at init.
auto get_preferred_dotnet_version() -> const std::string&;

/// The version of the runtime that was started (e.g. "10.0.13") and the shared framework folder
/// it runs from; empty before init.
auto get_runtime_version() -> const std::string&;
auto get_runtime_framework_dir() -> const std::string&;

/// Whether the runtime that was started is of the preferred major.
auto is_preferred_runtime() -> bool;

/// A runtime (Microsoft.NETCore.App) or an SDK found in a dotnet root.
struct dotnet_install
{
	std::string dotnet_root;
	/// The folder name: "10.0.1", or "10.0.0-rc.2.25502.107" for a preview.
	std::string version;
};

/// What is installed where init looks for a runtime, for telling the user why none will do.
struct dotnet_installs
{
	/// The dotnet roots init searches, in order.
	std::vector<std::string> roots;
	/// The value of DOTNET_ROOT when it is the only root searched; empty when the usual places are.
	std::string dotnet_root_variable;
	/// Every runtime in the roots, previews included, which init never starts.
	std::vector<dotnet_install> runtimes;
	/// The SDKs in the roots that carry a C# compiler, previews included.
	std::vector<dotnet_install> sdks;
};

/// Lists the runtimes and SDKs in the dotnet roots init would search with these paths
/// (compiler_paths::config_dir, or DOTNET_ROOT, or the platform's usual places). Needs no init.
auto find_dotnet_installs(const compiler_paths& paths = {}) -> dotnet_installs;

/// The version of the SDK whose C# compiler compile() runs (e.g. "10.0.100"); empty when no SDK
/// with a compiler is installed. Valid after init: the root of the started runtime is searched first.
auto get_compiler_sdk_version() -> std::string;

struct compiler_params
{
	// Specifies output assembly name
	std::string output_name;

	std::string output_doc_name;

	// Specifies the input files to compile
	std::vector<std::string> files;

	// Specifies the format of the output assembly
	// Can be one of: exe, winexe, library, module
	std::string output_type = "library";

	// Everything below is optional

	// Imports metadata from the specified assemblies
	std::vector<std::string> references;

	// Specifies the location of referenced assemblies
	std::vector<std::string> references_locations;

	// Defines one or more conditional symbols
	std::vector<std::string> defines;

	// Debug or Optimized?
	bool debug{true};

	// Write debug symbols (a portable pdb beside the output) also when optimized; a debug
	// build always writes them
	bool debug_symbols{false};

	// Unsafe mode
	bool unsafe{true};

	// When generating XML docs (-doc), suppress XML documentation diagnostics
	// (malformed/missing/mismatched param/cref/typeparam tags, etc.).
	bool suppress_doc_warnings{false};

	// Suppress CS0649 for fields filled by the engine/inspector rather than C# code.
	bool suppress_unassigned_field_warnings{false};
};

struct compile_cmd
{
	std::string cmd;
	std::vector<std::string> args;
};

auto create_compile_command(const compiler_params& params) -> std::string;
auto create_compile_command_detailed(const compiler_params& params) -> compile_cmd;
auto create_compile_rsp(const compiler_params& p) -> std::string;
auto create_compile_command_detailed_rsp(const compiler_params& p, const std::string& rsp_file) -> compile_cmd;
auto compile(const compiler_params& params) -> bool;

auto get_common_library_names() -> const std::vector<std::string>&;
auto get_common_library_paths() -> const std::vector<std::string>&;
auto get_common_library_names_for_deploy() -> const std::vector<std::string>&;
// same count as library paths
auto get_common_config_paths() -> const std::vector<std::string>&;

auto get_common_executable_names() -> const std::vector<std::string>&;
auto get_common_executable_paths() -> const std::vector<std::string>&;

auto is_debugger_attached() -> bool;

} // namespace clr
