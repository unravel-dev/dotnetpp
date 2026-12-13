#pragma once

#include "dotnet_config.h"

#if DOTNETPP_BACKEND_MONO
#include <monopp/mono_jit.h>

namespace dotnet
{

using mono::compiler_paths;
using mono::debugging_config;
using mono::interpreter_config;

using mono::init;
using mono::get_core_assembly_path;
using mono::shutdown;

using mono::compiler_params;
using mono::compile_cmd;

using mono::create_compile_command;
using mono::create_compile_command_detailed;
using mono::create_compile_rsp;
using mono::create_compile_command_detailed_rsp;
using mono::compile;

using mono::get_common_library_names;
using mono::get_common_library_paths;
using mono::get_common_library_names_for_deploy;
using mono::get_common_config_paths;

using mono::get_common_executable_names;
using mono::get_common_executable_paths;

using mono::is_debugger_attached;

} // namespace dotnet

#elif DOTNETPP_BACKEND_CORECLR
#include <clrpp/clr_jit.h>

namespace dotnet
{

using clr::compiler_paths;
using clr::debugging_config;

/// CoreCLR interpreter toggle (see clrpp/clr_jit.h).
using clr::interpreter_config;

using clr::init;
using clr::get_core_assembly_path;
using clr::shutdown;

using clr::compiler_params;
using clr::compile_cmd;

using clr::create_compile_command;
using clr::create_compile_command_detailed;
using clr::create_compile_rsp;
using clr::create_compile_command_detailed_rsp;
using clr::compile;

using clr::get_common_library_names;
using clr::get_common_library_paths;
using clr::get_common_library_names_for_deploy;
using clr::get_common_config_paths;

using clr::get_common_executable_names;
using clr::get_common_executable_paths;

using clr::is_debugger_attached;

/// Name of the managed bridge folder deployed next to the executables.
using clr::managed_runtime_dir;

/// Editor-only files of the bridge folder: the reference assemblies scripts compile against and the
/// runtimeconfig a start pins to the selected runtime.
using clr::reference_assemblies_dir_name;
using clr::pinned_runtimeconfig_name;

/// Target .NET version (major.minor) configured at init.
using clr::get_dotnet_version;

/// How the runtime is started (compiler_paths::host), and which host started it.
using clr::runtime_host;
using clr::get_runtime_host;

/// The preferred runtime version, the runtime that was started and whether it is the preferred one.
using clr::get_preferred_dotnet_version;
using clr::get_runtime_version;
using clr::get_runtime_framework_dir;
using clr::is_preferred_runtime;

/// What is installed where init looks for a runtime, and the SDK whose compiler compile() runs.
using clr::dotnet_install;
using clr::dotnet_installs;
using clr::find_dotnet_installs;
using clr::get_compiler_sdk_version;

} // namespace dotnet
#endif
