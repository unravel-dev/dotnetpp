#include "dotnetpp_suite.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <dotnetpp/dotnetpp.h>
#include <dotnetpp/dotnet_managed.h>
#include <suitepp/suite.hpp>

#if DOTNETPP_BACKEND_CORECLR
#include <clrpp/clr_bridge.h>
#include <clrpp/clr_path_utils.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#endif

/*
 * A single managed fixture serves both backends: mono resolves
 * [MethodImpl(InternalCall)] natively, coreclr weaves the same externs as
 * part of dotnet::compile (no Clrpp.* references needed in the fixture).
 */
#define DOTNETPP_TESTS_FIXTURE "managed/tests.cs"

namespace
{
#if DOTNETPP_BACKEND_CORECLR
/// Makes every missing folder of a path with '/' separators.
void make_folders(const std::string& path)
{
	for(auto slash = path.find('/', 1);; slash = path.find('/', slash + 1))
	{
		const auto folder = path.substr(0, slash);
#ifdef _WIN32
		_mkdir(folder.c_str());
#else
		mkdir(folder.c_str(), 0755);
#endif
		if(slash == std::string::npos)
		{
			return;
		}
	}
}

/// Sets or, with an empty value, removes a variable of the environment.
void put_env(const char* name, const std::string& value)
{
#ifndef _WIN32
	if(value.empty())
	{
		::unsetenv(name);
		return;
	}
#endif
	clr::path_utils::set_env(name, value);
}

/// The dotnet root of folders alone that DOTNET_ROOT names before init.
const char* const LOOKUP_ROOT = DATA_DIR "dotnetpp_tests_lookup_root";

/// The versions of installs, sorted: a folder listing has no order.
auto sorted_versions(const std::vector<dotnet::dotnet_install>& installs) -> std::vector<std::string>
{
	std::vector<std::string> versions;
	for(const auto& install : installs)
	{
		versions.push_back(install.version);
	}
	std::sort(versions.begin(), versions.end());
	return versions;
}
#endif

struct dn_vec2
{
	float x;
	float y;
};

// Mirrors Tests.BoolPack: bool is 1 byte and char16_t 2 bytes on both
// sides, so the layouts agree byte for byte (bool@0, float@4, bool@8,
// char@10, size 12). Guards against interop-style marshalling creeping
// back in (4-byte BOOL would shift/corrupt every field after `before`).
struct dn_bool_pack
{
	bool before;
	float value;
	bool after;
	char16_t letter;
};

// Mirrors Tests.TwoBools (2 bytes - interop marshalling would claim 8).
struct dn_two_bools
{
	bool a;
	bool b;
};

/*
 * Converted custom type (engine color pattern): packed bytes native-side,
 * four floats managed-side (Tests.ColorF). Exercises
 * dotnet_register_converter_for_pod in the functional suite.
 */
struct dn_color
{
	std::uint8_t r;
	std::uint8_t g;
	std::uint8_t b;
	std::uint8_t a;
};

struct dn_color_managed
{
	float r;
	float g;
	float b;
	float a;
};
} // namespace

namespace dotnetpp_backend
{
namespace managed_interface
{

namespace
{
auto to_byte(float value) -> std::uint8_t
{
	const float scaled = value * 255.0f;
	const float clamped = scaled < 0.0f ? 0.0f : (scaled > 255.0f ? 255.0f : scaled);
	return static_cast<std::uint8_t>(clamped);
}
} // namespace

template <>
auto converter::convert(const dn_color& c) -> dn_color_managed
{
	return {static_cast<float>(c.r) / 255.0f, static_cast<float>(c.g) / 255.0f,
			static_cast<float>(c.b) / 255.0f, static_cast<float>(c.a) / 255.0f};
}

template <>
auto converter::convert(const dn_color_managed& c) -> dn_color
{
	return {to_byte(c.r), to_byte(c.g), to_byte(c.b), to_byte(c.a)};
}

} // namespace managed_interface
} // namespace dotnetpp_backend

dotnet_register_converter_for_pod(dn_color, dn_color_managed);

namespace dotnetpp
{

void MyObject_CreateInternal(const dotnet::object& this_ptr, float x, const std::string& v)
{
	dotnet::ignore(this_ptr, x, v);
}

void MyObject_DestroyInternal(const dotnet::object& this_ptr)
{
	dotnet::ignore(this_ptr);
}

void MyObject_DoStuff(const dotnet::object& this_ptr, const std::string& value)
{
	dotnet::ignore(this_ptr, value);
}

auto MyObject_ReturnAString(const dotnet::object& this_ptr, const std::string& value) -> std::string
{
	dotnet::ignore(this_ptr, value);
	return "The value: " + value;
}

void MyVec_TestInternalPODCall(const dotnet::object& this_ptr, const dn_vec2& value)
{
	dotnet::ignore(this_ptr, value);
}

void MonoppTest_ThrowNative()
{
	dotnet::raise_exception("System", "InvalidOperationException", "native says no");
}

// A guard that raises and then a fallback that raises again: the guard's exception reaches managed code.
void MonoppTest_ThrowNativeTwice()
{
	dotnet::raise_exception("System", "InvalidOperationException", "first raise");
	dotnet::raise_exception("System", "Exception", "second raise");
}

auto MonoppTest_NativeAdd(int a, int b) -> int
{
	return a + b;
}

auto MonoppTest_NativeTypeName(const dotnet::type& type) -> std::string
{
	return type.valid() ? type.get_fullname() : std::string{};
}

auto MonoppTest_NativeJoinStrings(const std::vector<std::string>& values) -> std::string
{
	std::string text;
	for(size_t i = 0; i < values.size(); ++i)
	{
		text += (i == 0 ? "" : "|") + values[i];
	}
	return text;
}

auto MonoppTest_NativeSplitStrings(const std::string& text) -> std::vector<std::string>
{
	std::vector<std::string> values(1);
	for(const char c : text)
	{
		if(c == '|')
		{
			values.emplace_back();
		}
		else
		{
			values.back() += c;
		}
	}
	return values;
}

// Bool-bearing struct by value in both directions.
auto PackTest_NativeInvertPack(const dn_bool_pack& pack) -> dn_bool_pack
{
	return {!pack.before, -pack.value, !pack.after, static_cast<char16_t>(pack.letter + 1)};
}

// Bool-bearing struct written through a by-ref (out) parameter.
void PackTest_NativeFillPack(dn_bool_pack* pack)
{
	pack->before = true;
	pack->value = 7.0f;
	pack->after = false;
	pack->letter = u'q';
}

// The engine's Entity pattern: managed passes a struct wrapping a single
// scalar (Tests.WrappedId), native receives the scalar itself - exactly
// like glue functions taking entt::entity. Only works with the by-value
// struct ABI (a one-field struct and its scalar are ABI-identical).
auto PackTest_NativeBumpId(uint32_t id) -> uint32_t
{
	return id + 1;
}

// Standalone utf16 char round-trip (widened to int32 on the clr wire).
auto PackTest_NativeNextChar(char16_t value) -> char16_t
{
	return static_cast<char16_t>(value + 1);
}

void test_lookup_before_init()
{
#if DOTNETPP_BACKEND_CORECLR
	TEST_CASE("dotnetpp : before init, DOTNET_ROOT gives the compiler and the framework it compiles against")
	{
		auto expression = [&]()
		{
			const std::string root = LOOKUP_ROOT;
			const auto version = dotnet::get_dotnet_version();
			const std::string compiler_dir = root + "/sdk/" + version + ".100/Roslyn/bincore";
			const std::string framework_dir = root + "/packs/Microsoft.NETCore.App.Ref/" + version + ".1/ref/net" + version;
			make_folders(compiler_dir);
			make_folders(framework_dir);
			std::ofstream(compiler_dir + "/csc.dll") << "";
			std::ofstream(framework_dir + "/System.Runtime.dll") << "";

			const auto variable = clr::path_utils::get_env("DOTNET_ROOT");
			put_env("DOTNET_ROOT", root);
			const auto compile = dotnet::create_compile_command(dotnet::compiler_params{});
			put_env("DOTNET_ROOT", variable);
			EXPECT(compile.find(compiler_dir + "/csc.dll") != std::string::npos);
			EXPECT(compile.find(framework_dir + "/System.Runtime.dll") != std::string::npos);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : the running program's file is known")
	{
		auto expression = [&]()
		{
			// Init looks for the bridge beside it, whatever the working directory is.
			const auto program = clr::path_utils::current_executable_path();
			EXPECT(program.find("monopp_test") != std::string::npos);
			EXPECT(clr::path_utils::path_exists(program));
		};
		EXPECT_NOTHROWS(expression());
	};
#endif
}

void test_suite()
{
	dotnet::domain domain("dotnetpp_domain");
	dotnet::domain::set_current_domain(domain);

	TEST_CASE("dotnetpp : load invalid assembly")
	{
		EXPECT_THROWS_AS(domain.get_assembly("doesnt_exist_12345.dll"), dotnet::exception);
	};

	TEST_CASE("dotnetpp : compile assembly")
	{
		dotnet::compiler_params cmd;
		cmd.files = {DATA_DIR DOTNETPP_TESTS_FIXTURE};
		cmd.output_name = DATA_DIR "dotnetpp_tests_managed.dll";

		bool compile_result = dotnet::compile(cmd);

		EXPECT(compile_result == true);
	};

	TEST_CASE("dotnetpp : load valid assembly")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto refs = assembly.dump_references();
			for(const auto& ref : refs)
			{
				std::cout << ref << std::endl;
			}
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : bind internal calls")
	{
		auto expression = [&]()
		{
			dotnet::add_internal_call("Tests.MyObject::CreateInternal",
									  dotnet_internal_call(MyObject_CreateInternal));
			dotnet::add_internal_call("Tests.MyObject::DestroyInternal",
									  dotnet_internal_call(MyObject_DestroyInternal));
			dotnet::add_internal_call("Tests.MyObject::DoStuff", dotnet_internal_call(MyObject_DoStuff));
			dotnet::add_internal_call("Tests.MyObject::ReturnAString",
									  dotnet_internal_call(MyObject_ReturnAString));

			dotnet::add_internal_call("Tests.MonortTest::TestInternalPODCall(Tests.Vector2f)",
									  dotnet_internal_call(MyVec_TestInternalPODCall));

			// Registry helper: same registration through a per-type prefix.
			dotnet::internal_call_registry registry("Tests.MonoppTest");
			registry.add_internal_call("ThrowNative", dotnet_internal_call(MonoppTest_ThrowNative));
			registry.add_internal_call("ThrowNativeTwice", dotnet_internal_call(MonoppTest_ThrowNativeTwice));
			registry.add_internal_call("NativeAdd", dotnet_internal_call(MonoppTest_NativeAdd));
			registry.add_internal_call("NativeTypeName", dotnet_internal_call(MonoppTest_NativeTypeName));
			registry.add_internal_call("NativeJoinStrings", dotnet_internal_call(MonoppTest_NativeJoinStrings));
			registry.add_internal_call("NativeSplitStrings", dotnet_internal_call(MonoppTest_NativeSplitStrings));

			dotnet::internal_call_registry pack_registry("Tests.PackTest");
			pack_registry.add_internal_call("NativeInvertPack",
											dotnet_internal_call(PackTest_NativeInvertPack));
			pack_registry.add_internal_call("NativeFillPack",
											dotnet_internal_call(PackTest_NativeFillPack));
			pack_registry.add_internal_call("NativeBumpId",
											dotnet_internal_call(PackTest_NativeBumpId));
			pack_registry.add_internal_call("NativeNextChar",
											dotnet_internal_call(PackTest_NativeNextChar));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get invalid type")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");

			auto type = assembly.get_type("SometypeThatDoesntExist12345");
			EXPECT(!type.valid());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get valid type")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			EXPECT(type.valid());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get nested valid type")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests.Nested", "TestClassNested1");
			EXPECT(type.valid());

			auto type2 = assembly.get_type("Tests.Nested.TestClassNested1");
			EXPECT(type2.valid());

			auto type3 = assembly.get_type("Tests.Nested.TestClassNested1.TestClassNested2");
			EXPECT(type3.valid());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : type lookup takes full names only")
	{
		auto expression = [&]()
		{
			// A name without a namespace names a global type, it is not a search by simple name:
			// a domain asks corlib last, where "Vector3" would find System.Numerics.Vector3
			// instead of a global Vector3.
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			EXPECT(!assembly.get_type("MonoppTest").valid());
			EXPECT(!domain.get_type("String").valid());
			EXPECT(domain.get_type("System.String").valid());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : type reflection")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			EXPECT(type.get_namespace() == std::string("Tests"));
			EXPECT(type.get_name() == std::string("MonoppTest"));
			EXPECT(type.get_fullname() == std::string("Tests.MonoppTest"));
			EXPECT(type.is_class());
			EXPECT(!type.is_struct());
			EXPECT(!type.is_enum());

			EXPECT(!type.get_fields().empty());
			EXPECT(!type.get_properties().empty());
			EXPECT(!type.get_methods().empty());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : struct reflection")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "Vector2f");

			EXPECT(type.valid());
			EXPECT(type.is_struct());
			EXPECT(type.is_valuetype());
			EXPECT(!type.is_enum());
			EXPECT(type.get_sizeof() == sizeof(dn_vec2));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : enum reflection")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "TestEnum");

			EXPECT(type.valid());
			EXPECT(type.is_enum());

			auto values = type.get_enum_values<int>();
			EXPECT(values.size() == 3u);

			auto contains = [&](int value, const std::string& name)
			{
				return std::find_if(values.begin(), values.end(),
									[&](const std::pair<int, std::string>& entry) {
										return entry.first == value && entry.second == name;
									}) != values.end();
			};
			EXPECT(contains(1, "First"));
			EXPECT(contains(5, "Second"));
			EXPECT(contains(42, "Third"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : inheritance reflection")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto base = assembly.get_type("Tests", "MonoppTest");
			auto derived = assembly.get_type("Tests", "DerivedTest");

			EXPECT(derived.valid());
			EXPECT(derived.has_base_type());
			EXPECT(derived.get_base_type().get_fullname() == std::string("Tests.MonoppTest"));
			EXPECT(derived.is_derived_from(base));
			EXPECT(!base.is_derived_from(derived));

			auto derived_types = assembly.get_types_derived_from(base);
			bool found = std::find_if(derived_types.begin(), derived_types.end(),
									  [](const dotnet::type& t) {
										  return t.get_fullname() == "Tests.DerivedTest";
									  }) != derived_types.end();
			EXPECT(found);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get valid method")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto method1 = dotnet::make_method_invoker<void()>(type, "Method1");
			auto method2 = dotnet::make_method_invoker<void(std::string)>(type, "Method2");
			auto method3 = dotnet::make_method_invoker<void(int)>(type, "Method3");
			auto method4 = dotnet::make_method_invoker<void(int, int)>(type, "Method4");
			auto method5 = dotnet::make_method_invoker<std::string(std::string, int)>(type, "Method5");

			dotnet::ignore(method1, method2, method3, method4, method5);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get invalid method")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			EXPECT_THROWS_AS(dotnet::make_method_invoker<int(int, float)>(type, "NonExistingFunction"),
							 dotnet::exception);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : method metadata")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto method = type.get_method("Method5", 2);
			EXPECT(method.get_name() == std::string("Method5"));
			EXPECT(!method.is_static());
			EXPECT(method.get_visibility() == dotnet::visibility::vis_public);
			EXPECT(method.get_param_types().size() == 2u);
			EXPECT(method.get_return_type().get_fullname() == std::string("System.String"));

			// Signature based lookup.
			auto method_sig = type.get_method("Method2(string)");
			EXPECT(method_sig.get_name() == std::string("Method2"));

			auto function = type.get_method("Function1", 1);
			EXPECT(function.is_static());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get/set field")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto field = type.get_field("someField");
			auto mutable_field = dotnet::make_field_invoker<int>(field);

			auto obj = type.new_instance();

			auto some_field = mutable_field.get_value(obj);
			EXPECT(some_field == 12);

			int arg = 6;
			mutable_field.set_value(obj, arg);

			some_field = mutable_field.get_value(obj);
			EXPECT(some_field == 6);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get/set static field")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto field = type.get_field("someFieldStatic");
			auto mutable_field = dotnet::make_field_invoker<int>(field);

			auto some_field = mutable_field.get_value();
			EXPECT(some_field == 12);

			int arg = 6;
			mutable_field.set_value(arg);

			some_field = mutable_field.get_value();
			EXPECT(some_field == 6);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get invalid field")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			EXPECT_THROWS(type.get_field("someInvalidField"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : field metadata")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto field = type.get_field("someField");
			EXPECT(field.get_name() == std::string("someField"));
			EXPECT(!field.is_static());
			EXPECT(field.get_visibility() == dotnet::visibility::vis_public);
			EXPECT(field.get_type().get_fullname() == std::string("System.Int32"));

			auto static_field = type.get_field("someFieldStatic");
			EXPECT(static_field.is_static());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get/set string field")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto field = type.get_field("someFieldStr");
			auto mutable_field = dotnet::make_field_invoker<std::string>(field);

			auto obj = type.new_instance();
			EXPECT(mutable_field.get_value(obj) == std::string("InitialString"));

			mutable_field.set_value(obj, std::string("Changed"));
			EXPECT(mutable_field.get_value(obj) == std::string("Changed"));

			auto static_field = type.get_field("someFieldStrStatic");
			auto mutable_static_field = dotnet::make_field_invoker<std::string>(static_field);
			EXPECT(mutable_static_field.get_value() == std::string("InitialStatic"));

			mutable_static_field.set_value(std::string("ChangedStatic"));
			EXPECT(mutable_static_field.get_value() == std::string("ChangedStatic"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get/set field helpers")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto obj = type.new_instance();

			int value = 0;
			EXPECT(dotnet::get_field_value(obj, "someField", value));
			EXPECT(value == 12);

			EXPECT(dotnet::set_field_value(obj, "someField", 42));
			EXPECT(dotnet::get_field_value(obj, "someField", value));
			EXPECT(value == 42);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get/set property")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto prop = type.get_property("someProperty");
			auto mutable_prop = dotnet::make_property_invoker<int>(prop);

			auto obj = type.new_instance();
			EXPECT(obj.valid());

			auto some_prop = mutable_prop.get_value(obj);
			EXPECT(some_prop == 12);

			int arg = 55;
			mutable_prop.set_value(obj, arg);

			some_prop = mutable_prop.get_value(obj);
			EXPECT(some_prop == 55);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get/set static property")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto prop = type.get_property("somePropertyStatic");
			auto mutable_prop = dotnet::make_property_invoker<int>(prop);

			auto some_prop = mutable_prop.get_value();
			EXPECT(some_prop == 6);

			int arg = 55;
			mutable_prop.set_value(arg);

			some_prop = mutable_prop.get_value();
			EXPECT(some_prop == 55);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get invalid property")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			EXPECT_THROWS(type.get_property("someInvalidProperty"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : property metadata and accessor methods")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto prop = type.get_property("someProperty");
			EXPECT(prop.get_name() == std::string("someProperty"));
			EXPECT(!prop.is_static());
			EXPECT(prop.get_visibility() == dotnet::visibility::vis_public);
			EXPECT(prop.get_type().get_fullname() == std::string("System.Int32"));

			// The get/set accessors behave as regular methods.
			auto obj = type.new_instance();
			auto getter_thunk = dotnet::make_method_invoker<int()>(prop.get_get_method());
			auto setter_thunk = dotnet::make_method_invoker<void(int)>(prop.get_set_method());

			setter_thunk(obj, 99);
			EXPECT(getter_thunk(obj) == 99);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : get/set string property")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto prop = type.get_property("somePropertyStr");
			auto mutable_prop = dotnet::make_property_invoker<std::string>(prop);

			auto obj = type.new_instance();
			EXPECT(mutable_prop.get_value(obj) == std::string("InitialString"));

			mutable_prop.set_value(obj, std::string("PropChanged"));
			EXPECT(mutable_prop.get_value(obj) == std::string("PropChanged"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call static method 1")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<int(int)>(type, "Function1");
			const auto number = 1000;
			auto result = method_thunk(number);
			EXPECT(number + 1337 == result);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call static method 2")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<void(float, int, float)>(type, "Function2");
			method_thunk(13.37f, 42, 9000.0f);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call static method 3")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<void(std::string)>(type, "Function3");
			method_thunk("Hello!");
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call static method 4")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<std::string(std::string)>(type, "Function4");
			auto expected_string = std::string("Hello!");
			auto result = method_thunk(expected_string);
			EXPECT(result == std::string("The string value was: " + expected_string));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call static method 5 (managed exception)")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<void()>(type, "Function5");
			EXPECT_THROWS_AS(method_thunk(), dotnet::thunk_exception);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call static method 6 (internal calls)")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<void()>(type, "Function6");
			method_thunk();
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : primitive marshalling")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto echo_bool = dotnet::make_method_invoker<bool(bool)>(type, "EchoBool");
			EXPECT(echo_bool(false) == true);
			EXPECT(echo_bool(true) == false);

			auto echo_long = dotnet::make_method_invoker<std::int64_t(std::int64_t)>(type, "EchoLong");
			EXPECT(echo_long(1234567890123LL) == 1234567890124LL);

			auto echo_double = dotnet::make_method_invoker<double(double)>(type, "EchoDouble");
			EXPECT(echo_double(21.5) == 43.0);

			auto echo_float = dotnet::make_method_invoker<float(float)>(type, "EchoFloat");
			EXPECT(echo_float(1.5f) == 2.0f);

			auto sum =
				dotnet::make_method_invoker<double(int, float, double, std::int64_t)>(type, "Sum");
			EXPECT(sum(1, 2.0f, 3.0, 4) == 10.0);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : strings (unicode roundtrip)")
	{
		auto expression = [&]()
		{
			const std::string utf8 = u8"\u0417\u0434\u0440\u0430\u0432\u0435\u0439, \u4E16\u754C!";

			dotnet::string str(domain, utf8);
			EXPECT(str.as_utf8() == utf8);
			EXPECT(!str.as_utf16().empty());

			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto echo = dotnet::make_method_invoker<std::string(std::string)>(type, "Function4");
			EXPECT(echo(utf8) == std::string("The string value was: " + utf8));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call member method 1")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto obj = type.new_instance();
			auto method_thunk = dotnet::make_method_invoker<void()>(type, "Method1");
			method_thunk(obj);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call member method 2")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto obj = type.new_instance();
			auto method_thunk = dotnet::make_method_invoker<std::string(std::string, int)>(type, "Method5");
			auto result = method_thunk(obj, "test", 5);
			EXPECT(result == std::string("Return Value: test"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call member method POD")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonortTest");
			auto obj = type.new_instance();

			auto method_thunk = dotnet::make_method_invoker<dn_vec2(dn_vec2)>(type, "MethodPodAR");
			dn_vec2 p;
			p.x = 12;
			p.y = 15;
			auto result = method_thunk(obj, p);
			EXPECT(result.x == 165.0f);
			EXPECT(result.y == 7.0f);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : call internal call with POD arg")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonortTest");
			auto obj = type.new_instance();

			auto method_thunk = dotnet::make_method_invoker<void(dn_vec2)>(type, "TestInternalPODCall");
			dn_vec2 p;
			p.x = 5;
			p.y = 12;
			method_thunk(obj, p);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : internal call verified from managed")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<bool()>(type, "CheckNativeAdd");
			EXPECT(method_thunk() == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : native exception caught in managed")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<bool()>(type, "CatchNativeException");
			EXPECT(method_thunk() == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : first native exception of a call wins")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<bool()>(type, "CatchFirstNativeException");
			EXPECT(method_thunk() == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : member POD field")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonortTest");
			auto field = type.get_field("someFieldPOD");
			auto obj = type.new_instance();
			EXPECT(obj.valid());

			auto mutable_field = dotnet::make_field_invoker<dn_vec2>(field);
			auto some_field = mutable_field.get_value(obj);
			EXPECT(some_field.x == 12.0f);
			EXPECT(some_field.y == 13.0f);

			dn_vec2 arg = {6.0f, 7.0f};
			mutable_field.set_value(obj, arg);

			some_field = mutable_field.get_value(obj);
			EXPECT(some_field.x == 6.0f);
			EXPECT(some_field.y == 7.0f);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : member POD property")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonortTest");
			auto prop = type.get_property("somePropertyPOD");
			auto mutable_prop = dotnet::make_property_invoker<dn_vec2>(prop);

			auto obj = type.new_instance();
			EXPECT(obj.valid());

			auto some_prop = mutable_prop.get_value(obj);
			EXPECT(some_prop.x == 12.0f);
			EXPECT(some_prop.y == 13.0f);

			dn_vec2 arg = {55.0f, 56.0f};
			mutable_prop.set_value(obj, arg);

			some_prop = mutable_prop.get_value(obj);
			EXPECT(some_prop.x == 55.0f);
			EXPECT(some_prop.y == 56.0f);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : static POD field")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonortTest");
			auto field = type.get_field("someFieldPODStatic");
			auto mutable_field = dotnet::make_field_invoker<dn_vec2>(field);
			auto some_field = mutable_field.get_value();
			EXPECT(some_field.x == 12.0f);
			EXPECT(some_field.y == 13.0f);

			dn_vec2 arg = {6.0f, 7.0f};
			mutable_field.set_value(arg);

			some_field = mutable_field.get_value();
			EXPECT(some_field.x == 6.0f);
			EXPECT(some_field.y == 7.0f);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : static POD property")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonortTest");
			auto prop = type.get_property("somePropertyPODStatic");
			auto mutable_prop = dotnet::make_property_invoker<dn_vec2>(prop);

			auto some_prop = mutable_prop.get_value();
			EXPECT(some_prop.x == 6.0f);
			EXPECT(some_prop.y == 7.0f);

			dn_vec2 arg = {55.0f, 56.0f};
			mutable_prop.set_value(arg);

			some_prop = mutable_prop.get_value();
			EXPECT(some_prop.x == 55.0f);
			EXPECT(some_prop.y == 56.0f);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : POD box/unbox")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto vec_type = assembly.get_type("Tests", "Vector2f");

			dn_vec2 value = {3.0f, 4.0f};
			auto boxed = dotnet::box_value(value, vec_type);
			EXPECT(boxed.valid());

			auto unboxed = dotnet::unbox_value<dn_vec2>(boxed);
			EXPECT(unboxed.x == 3.0f);
			EXPECT(unboxed.y == 4.0f);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : bool-bearing struct layout and box/unbox")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");

			// Sizes must reflect the copied (CLR) layout, not the interop-
			// marshalled one (which would report 12 -> 20 and 2 -> 8).
			auto pack_type = assembly.get_type("Tests", "BoolPack");
			EXPECT(pack_type.get_sizeof() == sizeof(dn_bool_pack));

			auto flags_type = assembly.get_type("Tests", "TwoBools");
			EXPECT(flags_type.get_sizeof() == sizeof(dn_two_bools));

			dn_bool_pack value = {true, 2.5f, false, u'x'};
			auto boxed = dotnet::box_value(value, pack_type);
			EXPECT(boxed.valid());

			auto unboxed = dotnet::unbox_value<dn_bool_pack>(boxed);
			EXPECT(unboxed.before == true);
			EXPECT(unboxed.value == 2.5f);
			EXPECT(unboxed.after == false);
			EXPECT(unboxed.letter == u'x');
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : bool-bearing struct method arguments and returns")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "PackTest");

			// bool/char arguments in, struct blob out.
			auto make =
				dotnet::make_method_invoker<dn_bool_pack(bool, float, bool, char16_t)>(type, "MakePack");
			auto pack = make(true, 3.5f, false, u'k');
			EXPECT(pack.before == true);
			EXPECT(pack.value == 3.5f);
			EXPECT(pack.after == false);
			EXPECT(pack.letter == u'k');

			// Struct blob in, verified field-by-field on the managed side.
			auto check = dotnet::make_method_invoker<bool(dn_bool_pack)>(type, "CheckPack");
			EXPECT(check(pack) == true);

			// Struct in both directions.
			auto invert = dotnet::make_method_invoker<dn_bool_pack(dn_bool_pack)>(type, "InvertPack");
			auto inverted = invert(pack);
			EXPECT(inverted.before == false);
			EXPECT(inverted.value == -3.5f);
			EXPECT(inverted.after == true);
			EXPECT(inverted.letter == u'l');
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : bool-bearing struct fields")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "PackTest");

			auto pack_field = dotnet::make_field_invoker<dn_bool_pack>(type.get_field("packField"));
			auto pack = pack_field.get_value();
			EXPECT(pack.before == true);
			EXPECT(pack.value == 2.5f);
			EXPECT(pack.after == false);
			EXPECT(pack.letter == u'x');

			dn_bool_pack changed = {false, -1.5f, true, u'z'};
			pack_field.set_value(changed);
			pack = pack_field.get_value();
			EXPECT(pack.before == false);
			EXPECT(pack.value == -1.5f);
			EXPECT(pack.after == true);
			EXPECT(pack.letter == u'z');

			// 2-byte struct: fits its blob only with the CLR layout.
			auto flags_field = dotnet::make_field_invoker<dn_two_bools>(type.get_field("flagsField"));
			auto flags = flags_field.get_value();
			EXPECT(flags.a == true);
			EXPECT(flags.b == false);

			dn_two_bools swapped = {false, true};
			flags_field.set_value(swapped);
			flags = flags_field.get_value();
			EXPECT(flags.a == false);
			EXPECT(flags.b == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : bool-bearing struct internal calls")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "PackTest");

			// By-value struct icall, checked from the managed side.
			auto check_invert = dotnet::make_method_invoker<bool()>(type, "CheckNativeInvertPack");
			EXPECT(check_invert() == true);

			// By-ref (out) struct icall.
			auto check_fill = dotnet::make_method_invoker<bool()>(type, "CheckNativeFillPack");
			EXPECT(check_fill() == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : scalar-wrapper struct internal calls")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "PackTest");

			// Managed struct wrapping one scalar <-> native plain uint32_t,
			// the engine's Entity/entt::entity mapping. Regression test for
			// the pointer-passing ABI, which broke this silently (native
			// read the pointer bits as the id -> "Entity is invalid").
			auto check_bump = dotnet::make_method_invoker<bool()>(type, "CheckNativeBumpId");
			EXPECT(check_bump() == true);

			// Standalone utf16 chars (would truncate under ANSI marshalling).
			auto check_char = dotnet::make_method_invoker<bool()>(type, "CheckNativeNextChar");
			EXPECT(check_char() == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : bool arrays")
	{
		auto expression = [&]()
		{
			// bool[] elements are 1 byte on both sides.
			std::vector<bool> values = {true, false, true, true};
			dotnet::array<bool> arr(values);
			EXPECT(arr.size() == values.size());
			for(size_t i = 0; i < values.size(); ++i)
			{
				EXPECT(arr.get(i) == values[i]);
			}

			arr.set(1, true);
			EXPECT(arr.get(1) == true);

			auto back = arr.to_vector();
			EXPECT(back.size() == values.size());
			EXPECT(back[1] == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : typed struct arrays")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");

			// A real managed element type (not the raw byte fallback):
			// bulk copies must handle non-primitive element arrays.
			auto vec_type = assembly.get_type("Tests", "Vector2f");
			std::vector<dn_vec2> vecs = {{1.0f, 2.0f}, {3.0f, 4.0f}, {5.0f, 6.0f}};
			dotnet::array<dn_vec2> vec_arr(vecs, vec_type);
			EXPECT(vec_arr.size() == vecs.size());

			auto element = vec_arr.get(1);
			EXPECT(element.x == 3.0f);
			EXPECT(element.y == 4.0f);

			vec_arr.set(0, {9.0f, 8.0f});
			element = vec_arr.get(0);
			EXPECT(element.x == 9.0f);
			EXPECT(element.y == 8.0f);

			auto back = vec_arr.to_vector();
			EXPECT(back.size() == vecs.size());
			EXPECT(back[2].y == 6.0f);

			// Element type with sub-word fields: per-element offsets only
			// line up when both sides agree on the 12-byte layout.
			auto pack_type = assembly.get_type("Tests", "BoolPack");
			std::vector<dn_bool_pack> packs = {{true, 1.0f, false, u'a'}, {false, 2.0f, true, u'b'}};
			dotnet::array<dn_bool_pack> pack_arr(packs, pack_type);
			EXPECT(pack_arr.size() == packs.size());

			auto pack = pack_arr.get(1);
			EXPECT(pack.before == false);
			EXPECT(pack.value == 2.0f);
			EXPECT(pack.after == true);
			EXPECT(pack.letter == u'b');
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : arrays")
	{
		auto expression = [&]()
		{
			std::vector<int> values = {1, 2, 3, 4, 5};
			dotnet::array<int> arr(values);
			EXPECT(arr.size() == values.size());
			for(size_t i = 0; i < values.size(); ++i)
			{
				EXPECT(arr.get(i) == values[i]);
			}

			arr.set(0, 42);
			EXPECT(arr.get(0) == 42);

			auto back = arr.to_vector();
			EXPECT(back.size() == values.size());
			EXPECT(back[0] == 42);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : arrays as method arguments")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto sum_array = dotnet::make_method_invoker<int(std::vector<int>)>(type, "SumArray");
			EXPECT(sum_array(std::vector<int>{1, 2, 3, 4}) == 10);

			std::vector<int> values = {10, 20, 30};
			dotnet::array<int> arr(values);
			auto sum_managed_array = dotnet::make_method_invoker<int(dotnet::array<int>)>(type, "SumArray");
			EXPECT(sum_managed_array(arr) == 60);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : string arrays")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto join = dotnet::make_method_invoker<std::string(std::vector<std::string>)>(type, "JoinStrings");
			EXPECT(join(std::vector<std::string>{"a", "", "c"}) == "a||c");
			EXPECT(join(std::vector<std::string>{}).empty());

			auto make = dotnet::make_method_invoker<std::vector<std::string>()>(type, "MakeStringArray");
			const auto made = make();
			EXPECT(made.size() == 3u);
			EXPECT(made[0] == "first");
			EXPECT(made[1].empty());
			EXPECT(made[2] == "third");

			auto icalls = dotnet::make_method_invoker<bool()>(type, "CheckStringArrayIcalls");
			EXPECT(icalls());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : lists")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto make_list = dotnet::make_method_invoker<dotnet::list<int>()>(type, "MakeList");
			auto list = make_list();
			EXPECT(list.valid());
			EXPECT(list.size() == 3u);
			EXPECT(list.get(0) == 1);
			EXPECT(list.get(2) == 3);

			list.set(0, 42);
			list.add(7);
			EXPECT(list.size() == 4u);
			EXPECT(list.get(0) == 42);
			EXPECT(list.get(3) == 7);

			auto sum_list = dotnet::make_method_invoker<int(dotnet::list<int>)>(type, "SumList");
			EXPECT(sum_list(list) == 42 + 2 + 3 + 7);

			list.remove_at(0);
			EXPECT(list.size() == 3u);
			EXPECT(sum_list(list) == 2 + 3 + 7);

			// Native side list construction.
			std::vector<int> values = {5, 6, 7};
			dotnet::list<int> native_list(values, dotnet::type{});
			EXPECT(native_list.valid());
			EXPECT(sum_list(native_list) == 18);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : dictionaries")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto corlib = dotnet::assembly::get_corlib();
			auto string_type = corlib.get_type("System", "String");
			auto int_type = corlib.get_type("System", "Int32");
			auto text = [&](const std::string& value) -> dotnet::object { return dotnet::string(domain, value); };
			auto number = [&](int32_t value) { return dotnet::box_value(value, int_type); };
			auto read_entries = [](const dotnet::dictionary& dictionary)
			{
				std::map<std::string, int32_t> entries;
				for(const auto& entry : dictionary.to_vector())
				{
					entries[dotnet::string(entry.first).as_utf8()] = dotnet::unbox_value<int32_t>(entry.second);
				}
				return entries;
			};

			auto make_dictionary = dotnet::make_method_invoker<dotnet::object()>(type, "MakeDictionary");
			auto sum_dictionary = dotnet::make_method_invoker<int(dotnet::object)>(type, "SumDictionary");
			dotnet::dictionary dictionary(make_dictionary());
			EXPECT(dictionary.valid());
			EXPECT(dictionary.get_type().is_dictionary());
			EXPECT(!dictionary.get_type().is_list());
			EXPECT(dictionary.get_type().get_generic_arguments().size() == 2u);
			EXPECT(dictionary.get_key_type() == string_type);
			EXPECT(dictionary.get_value_type() == int_type);
			EXPECT(dictionary.size() == 3u);
			EXPECT(dictionary.contains_key(text("two")));
			EXPECT(!dictionary.contains_key(text("missing")));
			EXPECT(dotnet::unbox_value<int32_t>(dictionary.get(text("two"))) == 2);

			dictionary.set(text("four"), number(4));
			dictionary.set(text("one"), number(10));
			EXPECT(dictionary.size() == 4u);
			EXPECT(sum_dictionary(dictionary) == 10 + 2 + 3 + 4);

			EXPECT(dictionary.remove(text("two")));
			EXPECT(!dictionary.remove(text("missing")));
			const std::map<std::string, int32_t> expected_entries = {{"one", 10}, {"three", 3}, {"four", 4}};
			EXPECT(read_entries(dictionary) == expected_entries);

			// Assign: a later key wins, a missing value is created, an entry without a key is skipped.
			dictionary.assign({{text("a"), number(1)},
							   {text("b"), dotnet::object{}},
							   {dotnet::object{}, number(5)},
							   {text("a"), number(7)}},
							  true);
			const std::map<std::string, int32_t> expected_assigned = {{"a", 7}, {"b", 0}};
			EXPECT(read_entries(dictionary) == expected_assigned);

			auto created = dotnet::dictionary::create(dictionary.get_type());
			EXPECT(created.valid());
			EXPECT(created.size() == 0u);
			EXPECT(created.to_vector().empty());
			created.set(text("x"), number(6));
			EXPECT(sum_dictionary(created) == 6);

			auto list_obj = dotnet::make_method_invoker<dotnet::list<int>()>(type, "MakeList")();
			EXPECT(!list_obj.get_type().is_dictionary());
			EXPECT(!int_type.is_dictionary());
			EXPECT(int_type.get_generic_arguments().empty());

			// Enum keys, and a null value that still tells its type.
			auto make_enum_dictionary = dotnet::make_method_invoker<dotnet::object()>(type, "MakeEnumDictionary");
			dotnet::dictionary enum_dictionary(make_enum_dictionary());
			EXPECT(enum_dictionary.get_key_type().is_enum());
			EXPECT(enum_dictionary.get_value_type() == string_type);
			std::map<int32_t, std::string> enum_entries;
			for(const auto& entry : enum_dictionary.to_vector())
			{
				EXPECT(entry.second.get_type() == string_type);
				enum_entries[dotnet::unbox_value<int32_t>(entry.first)] =
					entry.second.valid() ? dotnet::string(entry.second).as_utf8() : "null";
			}
			const std::map<int32_t, std::string> expected_enum_entries = {{5, "second"}, {42, "null"}};
			EXPECT(enum_entries == expected_enum_entries);

			// An enum key boxed on the native side finds the same entry.
			auto enum_key = [&](int32_t value) { return dotnet::box_value(value, enum_dictionary.get_key_type()); };
			EXPECT(enum_dictionary.contains_key(enum_key(5)));
			enum_dictionary.set(enum_key(1), text("first"));
			EXPECT(enum_dictionary.size() == 3u);
			EXPECT(dotnet::string(enum_dictionary.get(enum_key(1))).as_utf8() == "first");
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : new string instance is empty")
	{
		auto expression = [&]()
		{
			auto string_type = dotnet::assembly::get_corlib().get_type("System", "String");
			auto instance = string_type.new_instance();
			EXPECT(instance.valid());
			EXPECT(dotnet::string(instance).as_utf8().empty());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : gc handles")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto obj = type.new_instance();

			dotnet::scoped_gc_handle handle(obj);
			EXPECT(handle.is_locked());
			EXPECT(handle.get_object().valid());

			auto pinned = dotnet::make_object_pinned(obj);
			EXPECT(pinned->is_locked());

			dotnet::gc_collect();
			EXPECT(handle.get_object().valid());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : gc stats")
	{
		auto expression = [&]()
		{
			auto heap = dotnet::gc_get_heap_size();
			auto used = dotnet::gc_get_used_size();
			EXPECT(heap >= 0);
			EXPECT(used >= 0);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : domain helpers")
	{
		auto expression = [&]()
		{
			EXPECT(domain.get_name() == std::string("dotnetpp_domain"));
			EXPECT(dotnet::domain::get_current_domain().get_name() == std::string("dotnetpp_domain"));

			auto via_domain = domain.get_type("Tests", "MonoppTest");
			EXPECT(via_domain.valid());
			EXPECT(via_domain.get_fullname() == std::string("Tests.MonoppTest"));

			auto via_fullname = domain.get_type("Tests.MonoppTest");
			EXPECT(via_fullname.valid());

			auto str = domain.new_string("hello-domain");
			EXPECT(str.as_utf8() == std::string("hello-domain"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : assembly enumeration and corlib")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto types = assembly.get_types();
			EXPECT(!types.empty());

			bool found_monopp = false;
			for(const auto& t : types)
			{
				if(t.get_fullname() == "Tests.MonoppTest")
				{
					found_monopp = true;
					break;
				}
			}
			EXPECT(found_monopp);

			auto corlib = dotnet::assembly::get_corlib();
			auto string_type = corlib.get_type("System", "String");
			EXPECT(string_type.valid());
			EXPECT(string_type.is_string());
			EXPECT(string_type.is_class());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : type classification and nested types")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");

			auto nested_outer = assembly.get_type("Tests.Nested", "TestClassNested1");
			auto nested = nested_outer.get_nested_types();
			EXPECT(!nested.empty());
			bool found_inner = false;
			for(const auto& t : nested)
			{
				if(t.get_name() == "TestClassNested2")
				{
					found_inner = true;
					EXPECT(t.get_nesting_type().get_fullname() == nested_outer.get_fullname());
				}
			}
			EXPECT(found_inner);

			EXPECT(assembly.get_type("Tests", "IMarker").is_interface());
			EXPECT(assembly.get_type("Tests", "AbstractBase").is_abstract());
			EXPECT(assembly.get_type("Tests", "SealedMarker").is_sealed());
			EXPECT(assembly.get_type("Tests", "SealedMarker").is_serializable());

			auto enum_type = assembly.get_type("Tests", "TestEnum");
			EXPECT(enum_type.get_enum_base_type().get_fullname() == std::string("System.Int32"));
			EXPECT(enum_type.get_hash() == dotnet::type::get_hash("Tests.TestEnum"));
			EXPECT(enum_type.get_alignof() >= 1u);

			auto list_obj = dotnet::make_method_invoker<dotnet::list<int>()>(
				assembly.get_type("Tests", "MonoppTest"), "MakeList")();
			EXPECT(list_obj.get_type().is_list());
			EXPECT(list_obj.get_element_type().get_fullname() == std::string("System.Int32"));

			std::vector<int> values = {1, 2};
			dotnet::array<int> arr(values);
			EXPECT(arr.get_type().is_array());
			EXPECT(arr.get_type().get_rank() == 1);
			EXPECT(arr.get_element_type().get_fullname() == std::string("System.Int32"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : attributes and include_base members")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto derived = assembly.get_type("Tests", "DerivedTest");

			auto attrs = type.get_attributes();
			EXPECT(!attrs.empty());
			bool found_marker = false;
			for(const auto& attr : attrs)
			{
				if(attr.get_type().get_fullname() == "Tests.MarkerAttribute")
				{
					found_marker = true;
				}
			}
			EXPECT(found_marker);

			auto field = type.get_field("markedField");
			EXPECT(field.has_attribute("MarkerAttribute"));
			EXPECT(field.has_attribute_fullname("Tests.MarkerAttribute"));
			EXPECT(field.get_attribute("MarkerAttribute").valid());
			EXPECT(field.get_attribute_fullname("Tests.MarkerAttribute").valid());
			EXPECT(!field.get_attributes().empty());

			auto prop = type.get_property("MarkedProperty");
			EXPECT(prop.has_attribute("MarkerAttribute"));
			EXPECT(!prop.get_attributes().empty());

			auto method = type.get_method("VirtualEcho", 1);
			EXPECT(!method.get_attributes().empty());

			auto derived_only = derived.get_fields(false);
			auto derived_with_base = derived.get_fields(true);
			EXPECT(derived_with_base.size() > derived_only.size());

			auto methods_local = derived.get_methods(false);
			auto methods_base = derived.get_methods(true);
			EXPECT(methods_base.size() > methods_local.size());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : field flags and declnames")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto const_field = type.get_field("ConstValue");
			EXPECT(const_field.is_const());
			EXPECT(const_field.is_static());
			EXPECT(const_field.get_fullname().find("ConstValue") != std::string::npos);
			EXPECT(const_field.get_full_declname().find("ConstValue") != std::string::npos);

			auto readonly_field = type.get_field("ReadonlyValue");
			EXPECT(readonly_field.is_readonly());
			EXPECT(!readonly_field.is_const());

			bool found_backing = false;
			for(const auto& field : type.get_fields())
			{
				if(field.is_backing_field())
				{
					found_backing = true;
					break;
				}
			}
			EXPECT(found_backing);

			EXPECT(dotnet::to_string(dotnet::visibility::vis_public) == std::string("public"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : method flags and invoker factories")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto obj = type.new_instance();

			auto virtual_method = type.get_method("VirtualEcho", 1);
			EXPECT(virtual_method.valid());
			EXPECT(virtual_method.is_virtual());
			EXPECT(virtual_method.get_fullname().find("VirtualEcho") != std::string::npos);
			EXPECT(virtual_method.get_full_declname().find("VirtualEcho") != std::string::npos);

			auto from_method = dotnet::make_method_invoker<int(int)>(virtual_method);
			EXPECT(from_method(obj, 5) == 6);

			auto from_object = dotnet::make_method_invoker<int(int)>(obj, "VirtualEcho");
			EXPECT(from_object(obj, 5) == 6);

			auto derived = assembly.get_type("Tests", "DerivedTest");
			auto derived_obj = derived.new_instance();
			auto derived_virtual = dotnet::make_method_invoker<int(int)>(derived, "VirtualEcho");
			EXPECT(derived_virtual(derived_obj, 5) == 15);

			auto icall = type.get_method("NativeAdd", 2);
#if DOTNETPP_BACKEND_MONO
			EXPECT(icall.is_internal_call());
#else
			// The weaver emits a real body and clears MethodImplOptions.InternalCall.
			EXPECT(!icall.is_internal_call());
#endif
			EXPECT(icall.is_static());

			EXPECT(obj.get_type().get_fullname() == std::string("Tests.MonoppTest"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : object reference fields")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto obj = type.new_instance();
			auto other = type.new_instance();

			auto field = dotnet::make_field_invoker<dotnet::object>(type.get_field("objField"));
			EXPECT(!field.get_value(obj).valid());

			field.set_value(obj, other);
			auto got = field.get_value(obj);
			EXPECT(got.valid());
			EXPECT(got.get_type().get_fullname() == std::string("Tests.MonoppTest"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : object equality")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto a = type.new_instance();
			auto b = type.new_instance();
			auto a_copy = a;

			EXPECT(a == a_copy);
			EXPECT(a.equals(a_copy));
			EXPECT(!(a != a_copy));
			EXPECT(a != b);
			EXPECT(!(a == b));
			EXPECT(dotnet::object{} == dotnet::object{});
			EXPECT(dotnet::object{} != a);

#if DOTNETPP_BACKEND_CORECLR
			// Distinct GCHandles for the same instance must still compare equal.
			auto a_dup = dotnet::object(clr::managed_ptr::share(a.get_internal_ptr()));
			EXPECT(a == a_dup);
			EXPECT(a.equals(a_dup));
			EXPECT(a.get_internal_ptr() != a_dup.get_internal_ptr());
#endif
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : type equality")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type_a = assembly.get_type("Tests", "MonoppTest");
			auto type_b = assembly.get_type("Tests", "MonoppTest");
			auto type_other = assembly.get_type("Tests", "DerivedTest");

			EXPECT(type_a == type_b);
			EXPECT(type_a.equals(type_b));
			EXPECT(type_a != type_other);
			EXPECT(!(type_a == type_other));
			EXPECT(dotnet::type{} == dotnet::type{});
			EXPECT(dotnet::type{} != type_a);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : field / method / property equality")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto field_a = type.get_field("someField");
			auto field_b = type.get_field("someField");
			auto field_other = type.get_field("someFieldStatic");
			EXPECT(field_a == field_b);
			EXPECT(field_a.equals(field_b));
			EXPECT(field_a != field_other);

			auto method_a = type.get_method("Method1", 0);
			auto method_b = type.get_method("Method1", 0);
			auto method_other = type.get_method("Method2", 1);
			EXPECT(method_a == method_b);
			EXPECT(method_a.equals(method_b));
			EXPECT(method_a != method_other);
			EXPECT(dotnet::method{} == dotnet::method{});
			EXPECT(dotnet::method{} != method_a);

			auto prop_a = type.get_property("someProperty");
			auto prop_b = type.get_property("someProperty");
			auto prop_other = type.get_property("somePropertyStatic");
			EXPECT(prop_a == prop_b);
			EXPECT(prop_a.equals(prop_b));
			EXPECT(prop_a != prop_other);
			EXPECT(prop_a.is_valid());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : assembly equality")
	{
		auto expression = [&]()
		{
			auto assembly_a = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto assembly_b = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto corlib = dotnet::assembly::get_corlib();

			EXPECT(assembly_a == assembly_b);
			EXPECT(assembly_a.equals(assembly_b));
			EXPECT(assembly_a != corlib);
			EXPECT(corlib == dotnet::assembly::get_corlib());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : domain equality")
	{
		auto expression = [&]()
		{
			EXPECT(domain == dotnet::domain::get_current_domain());
			EXPECT(domain.equals(dotnet::domain::get_current_domain()));

			dotnet::domain child("dotnetpp_equality_child");
			EXPECT(domain != child);
			EXPECT(!(domain == child));

			dotnet::domain::set_current_domain(child);
			EXPECT(child == dotnet::domain::get_current_domain());
			dotnet::domain::set_current_domain(domain);
			EXPECT(domain == dotnet::domain::get_current_domain());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : indexed property")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto obj = type.new_instance();

			auto prop = type.get_property("Item");
			auto invoker = dotnet::make_property_invoker<int>(prop);
			EXPECT(invoker.get_value_with_args(obj, 1) == 20);

			invoker.set_value_with_args(obj, 1, 77);
			EXPECT(invoker.get_value_with_args(obj, 1) == 77);

			auto readonly_prop = type.get_property("ReadonlyProperty");
			EXPECT(readonly_prop.is_readonly());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : extended primitive and enum marshalling")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto echo_byte = dotnet::make_method_invoker<std::uint8_t(std::uint8_t)>(type, "EchoByte");
			EXPECT(echo_byte(static_cast<std::uint8_t>(10)) == static_cast<std::uint8_t>(11));

			auto echo_sbyte = dotnet::make_method_invoker<std::int8_t(std::int8_t)>(type, "EchoSByte");
			EXPECT(echo_sbyte(static_cast<std::int8_t>(10)) == static_cast<std::int8_t>(9));

			auto echo_ushort =
				dotnet::make_method_invoker<std::uint16_t(std::uint16_t)>(type, "EchoUShort");
			EXPECT(echo_ushort(static_cast<std::uint16_t>(1000)) == static_cast<std::uint16_t>(1001));

			auto echo_uint = dotnet::make_method_invoker<std::uint32_t(std::uint32_t)>(type, "EchoUInt");
			EXPECT(echo_uint(100u) == 101u);

			auto echo_char = dotnet::make_method_invoker<char16_t(char16_t)>(type, "EchoChar");
			EXPECT(echo_char(u'a') == u'b');

			auto echo_enum = dotnet::make_method_invoker<int(int)>(type, "EchoEnum");
			EXPECT(echo_enum(5) == 5);

			auto enum_to_int = dotnet::make_method_invoker<int(int)>(type, "EnumToInt");
			EXPECT(enum_to_int(42) == 42);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : converted custom POD type")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto brighten = dotnet::make_method_invoker<dn_color(dn_color)>(type, "Brighten");
			dn_color input{25, 50, 75, 255};
			auto output = brighten(input);

			// Managed adds 0.1f to each channel (clamped through converter).
			EXPECT(output.r > input.r);
			EXPECT(output.g > input.g);
			EXPECT(output.b > input.b);
			EXPECT(output.a == input.a);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : array returns and object arrays")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto make_ints = dotnet::make_method_invoker<std::vector<int>()>(type, "MakeIntArray");
			auto ints = make_ints();
			EXPECT(ints.size() == 4u);
			EXPECT(ints[0] == 1);
			EXPECT(ints[3] == 4);

			auto as_array = dotnet::make_method_invoker<dotnet::array<int>()>(type, "MakeIntArray");
			auto managed_arr = as_array();
			EXPECT(managed_arr.size() == 4u);
			EXPECT(managed_arr.get_element_type().get_fullname() == std::string("System.Int32"));

			auto host = assembly.get_type("Tests", "ObjectArrayHost");
			auto make_method = host.get_method("MakeObjectArray", 0);
			auto make_objs =
				dotnet::make_method_invoker<dotnet::array<dotnet::object>()>(make_method, false);
			auto objs = make_objs();
			EXPECT(objs.size() == 2u);
			EXPECT(objs.get(0).valid());
			EXPECT(objs.get(1).get_type().get_fullname() == std::string("Tests.MonoppTest"));

			auto count_method = host.get_method("CountValid", 1);
			auto count =
				dotnet::make_method_invoker<int(dotnet::array<dotnet::object>)>(count_method, false);
			EXPECT(count(objs) == 2);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : list clear to_vector to_list and std::list")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");

			auto make_list = dotnet::make_method_invoker<dotnet::list<int>()>(type, "MakeList");
			auto list = make_list();
			auto as_vector = list.to_vector();
			EXPECT(as_vector.size() == 3u);
			EXPECT(as_vector[1] == 2);

			auto as_std_list = list.to_list();
			EXPECT(as_std_list.size() == 3u);
			EXPECT(as_std_list.front() == 1);

			list.clear();
			EXPECT(list.size() == 0u);

			auto double_list =
				dotnet::make_method_invoker<std::list<int>(std::list<int>)>(type, "DoubleList");
			std::list<int> input = {1, 2, 3};
			auto doubled = double_list(input);
			EXPECT(doubled.size() == 3u);
			EXPECT(doubled.front() == 2);
			EXPECT(doubled.back() == 6);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : array and list pinning helpers")
	{
		auto expression = [&]()
		{
			std::vector<int> values = {1, 2, 3};
			dotnet::array<int> arr(values);
			auto pinned_arr = dotnet::make_array_pinned(arr);
			EXPECT(pinned_arr->is_locked());
			EXPECT(pinned_arr->get_array().size() == 3u);

			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto list = dotnet::make_method_invoker<dotnet::list<int>()>(type, "MakeList")();
			auto pinned_list = dotnet::make_list_pinned(list);
			EXPECT(pinned_list->is_locked());
			EXPECT(pinned_list->get_list().size() == 3u);

			auto obj = type.new_instance();
			auto result = dotnet::with_pinned(obj,
											 [](const dotnet::object& pinned) {
												 return pinned.valid();
											 });
			EXPECT(result == true);

			std::vector<dotnet::object> objs = {obj, type.new_instance()};
			auto pins = dotnet::pin_vector_elements(objs);
			EXPECT(pins.size() == 2u);
			EXPECT(pins[0]->is_locked());
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : thunk exception details and stack frame parse")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto method_thunk = dotnet::make_method_invoker<void()>(type, "Function5");

			bool caught = false;
			try
			{
				method_thunk();
			}
			catch(const dotnet::thunk_exception& ex)
			{
				caught = true;
				EXPECT(ex.exception_typename().find("Exception") != std::string::npos);
				EXPECT(ex.message().find("Hello!") != std::string::npos);
				EXPECT(!ex.stacktrace().empty());
			}
			EXPECT(caught);

			const std::string sample = "at Tests.MonoppTest.Function5() in /tmp/tests.cs:42\n"
									   "at Other.Thing() in /tmp/other.cs:9\n";
			auto frame = dotnet::extract_relevant_stack_frame(sample);
			EXPECT(frame.file_name.find("tests.cs") != std::string::npos);
			EXPECT(frame.line == 42);

			const std::string spaced = "System.Exception: Hello!\n"
									   "   at Game.Mover.OnUpdate() in C:\\My Games\\First (1)\\Mover.cs:line 7\n";
			frame = dotnet::extract_relevant_stack_frame(spaced);
			EXPECT(frame.file_name == "C:\\My Games\\First (1)\\Mover.cs");
			EXPECT(frame.line == 7);
			EXPECT(dotnet::extract_relevant_stack_frame("System.Exception: Hello!\n").file_name.empty());
#if DOTNETPP_BACKEND_MONO
			const std::string with_offset = "  at Game.Mover.OnUpdate () [0x00012] in C:\\My Games\\First\\Mover.cs:7 \n";
			frame = dotnet::extract_relevant_stack_frame(with_offset);
			EXPECT(frame.file_name == "C:\\My Games\\First\\Mover.cs");
			EXPECT(frame.line == 7);
#endif
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : logger")
	{
		auto expression = [&]()
		{
			std::string captured;
			dotnet::set_log_handler("tests",
									[&](const std::string& message) {
										captured = message;
									});
			EXPECT(static_cast<bool>(dotnet::get_log_handler("tests")));
			dotnet::log_message("ping", "tests");
			EXPECT(captured == std::string("ping"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : compile helpers weave and runtime queries")
	{
		auto expression = [&]()
		{
			dotnet::compiler_params params;
			params.files = {DATA_DIR DOTNETPP_TESTS_FIXTURE};
			params.output_name = DATA_DIR "dotnetpp_tests_managed_helpers.dll";

			auto cmd = dotnet::create_compile_command(params);
			EXPECT(!cmd.empty());

			auto detailed = dotnet::create_compile_command_detailed(params);
			EXPECT(!detailed.cmd.empty());
			EXPECT(!detailed.args.empty());

			EXPECT(dotnet::weave_assembly(DATA_DIR "dotnetpp_tests_managed.dll") == true);

			auto core = dotnet::get_core_assembly_path();
			EXPECT(!core.empty());

			auto libs = dotnet::get_common_library_names();
			EXPECT(!libs.empty());

			auto paths = dotnet::get_common_library_paths();
			EXPECT(!paths.empty());

			// Soft debugger is off in the suite.
			EXPECT(dotnet::is_debugger_attached() == false);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : optimized compile writes symbols on request")
	{
		auto expression = [&]()
		{
			const auto has_option = [](const std::vector<std::string>& args, const std::string& option)
			{
				return std::any_of(args.begin(), args.end(), [&](const std::string& arg)
				{
					return arg.rfind(option, 0) == 0;
				});
			};
			const auto get_rsp_lines = [](const dotnet::compiler_params& params)
			{
				std::vector<std::string> lines;
				std::istringstream rsp(dotnet::create_compile_rsp(params));
				for(std::string line; std::getline(rsp, line);)
				{
					lines.push_back(line);
				}
				return lines;
			};
			dotnet::compiler_params params;
			params.files = {DATA_DIR DOTNETPP_TESTS_FIXTURE};
			params.output_name = DATA_DIR "dotnetpp_tests_managed_symbols.dll";
			params.debug = false;
			const auto optimized = dotnet::create_compile_command_detailed(params).args;
			EXPECT(has_option(optimized, "-optimize"));
			EXPECT(!has_option(optimized, "-debug"));
			EXPECT(!has_option(get_rsp_lines(params), "-debug"));
			params.debug_symbols = true;
			const auto optimized_with_symbols = dotnet::create_compile_command_detailed(params).args;
			EXPECT(has_option(optimized_with_symbols, "-optimize"));
			EXPECT(has_option(optimized_with_symbols, "-debug"));
			EXPECT(has_option(get_rsp_lines(params), "-optimize"));
			EXPECT(has_option(get_rsp_lines(params), "-debug"));
			params.debug = true;
			params.debug_symbols = false;
			const auto debug = dotnet::create_compile_command_detailed(params).args;
			EXPECT(!has_option(debug, "-optimize"));
			EXPECT(has_option(debug, "-debug"));
#if DOTNETPP_BACKEND_CORECLR
			// csc writes a portable pdb beside the dll; older mcs writes an mdb instead.
			params.debug = false;
			params.debug_symbols = true;
			const char* pdb = DATA_DIR "dotnetpp_tests_managed_symbols.pdb";
			std::remove(pdb);
			EXPECT(dotnet::compile(params) == true);
			const bool has_pdb = std::ifstream(pdb).good();
			EXPECT(has_pdb);
#endif
		};
		EXPECT_NOTHROWS(expression());
	};

#if DOTNETPP_BACKEND_CORECLR
	TEST_CASE("dotnetpp : a woven pdb names no wrong file for a type")
	{
		auto expression = [&]()
		{
			const std::string output = DATA_DIR "dotnetpp_tests_symbols.dll";
			dotnet::compiler_params params;
			params.files = {DATA_DIR "managed/symbols.cs", DATA_DIR "managed/symbols_fields.cs"};
			params.output_name = output;
			EXPECT(dotnet::compile(params) == true);
			dotnet::domain child("dotnetpp_symbols");
			auto assembly = child.get_assembly(output);
			auto count_wrong = dotnet::make_method_invoker<int(std::string)>(assembly.get_type("Tests", "SymbolsCheck"),
																			  "CountWrongTypeDocuments");
			const int wrong = count_wrong(output);
			EXPECT(wrong == 0);
		};
		EXPECT_NOTHROWS(expression());
	};
#endif

#if DOTNETPP_BACKEND_CORECLR
	TEST_CASE("dotnetpp : an attribute argument of another assembly's enum weaves")
	{
		auto expression = [&]()
		{
			// The library lies in another folder than the assembly woven, which finds it through the
			// compile's reference locations alone.
			dotnet::compiler_params library;
			library.files = {DATA_DIR "managed/attribute_enum_library.cs"};
			library.output_name = DATA_DIR "managed/dotnetpp_tests_attribute_enums.dll";
			EXPECT(dotnet::compile(library) == true);

			dotnet::compiler_params user;
			user.files = {DATA_DIR "managed/attribute_enum_user.cs"};
			user.output_name = DATA_DIR "dotnetpp_tests_attribute_enum_user.dll";
			user.references = {"dotnetpp_tests_attribute_enums.dll"};
			user.references_locations = {DATA_DIR "managed"};
			EXPECT(dotnet::compile(user) == true);
			EXPECT(dotnet::weave_assembly(user.output_name, user.references_locations) == true);
		};
		EXPECT_NOTHROWS(expression());
	};
#endif

#if DOTNETPP_BACKEND_CORECLR
	TEST_CASE("dotnetpp : runtime selection and compile surface")
	{
		auto expression = [&]()
		{
			constexpr int CSHARP_VERSION_ABOVE_DOTNET_MAJOR = 4;
			const auto& runtime_version = dotnet::get_runtime_version();
			const int runtime_major = std::atoi(runtime_version.c_str());
			const int target_major = std::atoi(dotnet::get_dotnet_version().c_str());
			const int preferred_major = std::atoi(dotnet::get_preferred_dotnet_version().c_str());
			EXPECT(!runtime_version.empty());
			EXPECT(!dotnet::get_runtime_framework_dir().empty());
			EXPECT(runtime_major >= target_major);
			EXPECT(dotnet::is_preferred_runtime() == (runtime_major == preferred_major));

			// Scripts compile for the target framework whatever runtime and SDK are installed.
			dotnet::compiler_params params;
			params.files = {DATA_DIR DOTNETPP_TESTS_FIXTURE};
			params.output_name = DATA_DIR "dotnetpp_tests_managed_surface.dll";
			const auto rsp = dotnet::create_compile_rsp(params);
			const auto language_version = std::to_string(target_major + CSHARP_VERSION_ABOVE_DOTNET_MAJOR);
			EXPECT(rsp.find("-langversion:" + language_version) != std::string::npos);
			EXPECT(rsp.find("net" + dotnet::get_dotnet_version()) != std::string::npos);
			// What a compile before init found does not stay: the framework beside the bridge is used now.
			EXPECT(rsp.find(LOOKUP_ROOT) == std::string::npos);
		};
		EXPECT_NOTHROWS(expression());
	};
#endif

#if DOTNETPP_BACKEND_CORECLR
	TEST_CASE("dotnetpp : installed runtimes and SDKs are listed by root")
	{
		auto expression = [&]()
		{
			// A dotnet root of folders alone: three runtimes (one a preview), an SDK with a compiler, one
			// without and a folder whose name is no version.
			const std::string root = DATA_DIR "dotnetpp_tests_dotnet_root";
			const std::string runtimes = root + "/shared/Microsoft.NETCore.App/";
			make_folders(runtimes + "9.0.5");
			make_folders(runtimes + "10.0.1");
			make_folders(runtimes + "11.0.0-preview.1");
			make_folders(root + "/sdk/10.0.100/Roslyn/bincore");
			std::ofstream(root + "/sdk/10.0.100/Roslyn/bincore/csc.dll") << "";
			make_folders(root + "/sdk/9.0.300");
			make_folders(root + "/sdk/NuGetFallbackFolder");

			dotnet::compiler_paths paths;
			paths.config_dir = root;
			const auto found = dotnet::find_dotnet_installs(paths);
			EXPECT(found.roots == std::vector<std::string>{root});
			EXPECT(found.dotnet_root_variable.empty());
			EXPECT(sorted_versions(found.runtimes) == (std::vector<std::string>{"10.0.1", "11.0.0-preview.1", "9.0.5"}));
			EXPECT(sorted_versions(found.sdks) == std::vector<std::string>{"10.0.100"});
			EXPECT(!found.runtimes.empty() && found.runtimes.front().dotnet_root == root);

			// The usual roots hold the runtime the suite started on, and the SDK that compiles its scripts is
			// of the target version or newer.
			const auto installed = dotnet::find_dotnet_installs();
			const bool lists_started_runtime = std::any_of(installed.runtimes.begin(),
														   installed.runtimes.end(),
														   [](const dotnet::dotnet_install& install)
														   {
															   return install.version == dotnet::get_runtime_version();
														   });
			EXPECT(lists_started_runtime);
			const auto sdk = dotnet::get_compiler_sdk_version();
			EXPECT(!sdk.empty());
			EXPECT(std::atoi(sdk.c_str()) >= std::atoi(dotnet::get_dotnet_version().c_str()));
		};
		EXPECT_NOTHROWS(expression());
	};
#endif

	TEST_CASE("dotnetpp : child domain")
	{
		auto expression = [&]()
		{
			dotnet::domain child("dotnetpp_child");
			EXPECT(child.get_name() == std::string("dotnetpp_child"));

			dotnet::domain::set_current_domain(child);
			EXPECT(dotnet::domain::get_current_domain().get_name() == std::string("dotnetpp_child"));

			auto assembly = child.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto thunk = dotnet::make_method_invoker<int(int)>(type, "Function1");
			EXPECT(thunk(1) == 1338);

			dotnet::domain::set_current_domain(domain);
			EXPECT(dotnet::domain::get_current_domain().get_name() == std::string("dotnetpp_domain"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : non-blittable icall is uncallable")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "PackTest");
			auto check = dotnet::make_method_invoker<bool()>(type, "RejectNonBlittableIsUncallable");
			EXPECT(check() == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : new_instance into explicit domain")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto obj = type.new_instance(domain);
			EXPECT(obj.valid());
			EXPECT(obj.get_type().get_fullname() == std::string("Tests.MonoppTest"));
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : Type argument through an internal call")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto check = dotnet::make_method_invoker<bool()>(type, "CheckTypeIcall");
			EXPECT(check() == true);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : base virtual method dispatches to the override")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto base_type = assembly.get_type("Tests", "MonoppTest");
			auto base_obj = base_type.new_instance();
			auto derived_obj = assembly.get_type("Tests", "DerivedTest").new_instance();
			auto base_virtual = dotnet::make_method_invoker<int(int)>(base_type, "VirtualEcho");
			EXPECT(base_virtual(base_obj, 5) == 6);
			EXPECT(base_virtual(derived_obj, 5) == 15);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : empty string argument and result")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto type = assembly.get_type("Tests", "MonoppTest");
			auto echo = dotnet::make_method_invoker<std::string(std::string)>(type, "Function4");
			EXPECT(echo(std::string{}) == std::string("The string value was: "));
		};
		EXPECT_NOTHROWS(expression());
	};

#if DOTNETPP_BACKEND_CORECLR
	TEST_CASE("dotnetpp : instance invoke rejects a foreign or missing target")
	{
		auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
		auto type_a = assembly.get_type("Tests", "InvokeTargetA");
		auto type_b = assembly.get_type("Tests", "InvokeTargetB");
		auto obj_a = type_a.new_instance();
		auto obj_b = type_b.new_instance();
		auto bump = dotnet::make_method_invoker<void()>(type_a.get_method("Bump", 0));
		auto twice = dotnet::make_method_invoker<int(int)>(type_a, "Twice");

		EXPECT_THROWS_AS(bump(obj_b), dotnet::exception);
		EXPECT_THROWS_AS(twice(obj_b, 1), dotnet::exception);
		EXPECT_THROWS_AS(bump(dotnet::object{}), dotnet::exception);

		auto field_a = dotnet::make_field_invoker<std::int64_t>(type_b.get_field("a"));
		auto field_b = dotnet::make_field_invoker<std::int64_t>(type_b.get_field("b"));
		EXPECT(field_a.get_value(obj_b) == 0);
		EXPECT(field_b.get_value(obj_b) == 0);

		auto expression = [&]()
		{
			bump(obj_a);
			bump(obj_a);
			EXPECT(twice(obj_a, 3) == 8);
		};
		EXPECT_NOTHROWS(expression());
	};

	TEST_CASE("dotnetpp : pinned object resolves its runtime type")
	{
		auto expression = [&]()
		{
			auto assembly = domain.get_assembly(DATA_DIR "dotnetpp_tests_managed.dll");
			auto base_type = assembly.get_type("Tests", "MonoppTest");
			auto derived_obj = assembly.get_type("Tests", "DerivedTest").new_instance();
			dotnet::object declared(derived_obj.get_managed_ptr(), base_type);
			EXPECT(declared.get_type().get_fullname() == std::string("Tests.MonoppTest"));

			auto pinned = dotnet::make_object_pinned(declared);
			auto resolved = pinned->get_object();
			EXPECT(resolved.valid());
			EXPECT(resolved.get_type().get_fullname() == std::string("Tests.DerivedTest"));
		};
		EXPECT_NOTHROWS(expression());
	};

#if DOTNETPP_BACKEND_CORECLR
	TEST_CASE("dotnetpp : domain finds what its assemblies use in its search paths")
	{
		auto expression = []()
		{
			// Each lies in a folder of its own: the library's caller finds neither beside itself.
			dotnet::compiler_params library;
			library.files = {DATA_DIR "managed/search_path_library.cs"};
			library.output_name = SEARCH_PATH_LIBRARY_DIR "/dotnetpp_tests_search_path_library.dll";
			EXPECT(dotnet::compile(library) == true);

			dotnet::compiler_params user;
			user.files = {DATA_DIR "managed/search_path_user.cs"};
			user.references = {library.output_name};
			user.output_name = DATA_DIR "dotnetpp_tests_search_path_user.dll";
			EXPECT(dotnet::compile(user) == true);

			dotnet::domain child("dotnetpp_search_path");
			child.add_search_path(SEARCH_PATH_LIBRARY_DIR);
			child.add_search_path(SEARCH_PATH_NATIVE_DIR);
			auto assembly = child.get_assembly(user.output_name);
			auto type = assembly.get_type("Tests", "SearchPathUser");

			auto add = dotnet::make_method_invoker<int(int, int)>(type, "AddInLibrary");
			EXPECT(add(2, 3) == 5);
			auto add_native = dotnet::make_method_invoker<int(int, int)>(type, "AddInNativeLibrary");
			EXPECT(add_native(4, 5) == 9);
			auto finds_missing = dotnet::make_method_invoker<bool()>(type, "FindsMissingLibrary");
			EXPECT(finds_missing() == false);
		};
		EXPECT_NOTHROWS(expression());
	};
#endif

	TEST_CASE("dotnetpp : domain using System.Text.Json unloads")
	{
		// The bridge logs its verdict for every unloaded domain; a framework
		// cache still holding a type of the domain turns it into a leak report.
		const std::string domain_name = "dotnetpp_json_unload";
		const auto default_handler = dotnet::get_log_handler("default");
		const auto trace_handler = dotnet::get_log_handler("trace");
		const auto error_handler = dotnet::get_log_handler("error");
		bool unloaded_cleanly = false;
		bool leaked = false;
		auto capture = [&](const std::string& message)
		{
			if(message.find("domain '" + domain_name + "' unloaded cleanly") != std::string::npos)
			{
				unloaded_cleanly = true;
			}
			if(message.find("domain '" + domain_name + "' LEAKED") != std::string::npos)
			{
				leaked = true;
			}
			if(default_handler)
			{
				default_handler(message);
			}
		};
		dotnet::set_log_handler("trace", capture);
		dotnet::set_log_handler("error", capture);
		auto expression = [&]()
		{
			dotnet::compiler_params params;
			params.files = {DATA_DIR "managed/json_unload.cs"};
			params.output_name = DATA_DIR "dotnetpp_tests_json_unload.dll";
			EXPECT(dotnet::compile(params) == true);
			dotnet::domain child(domain_name);
			auto assembly = child.get_assembly(DATA_DIR "dotnetpp_tests_json_unload.dll");
			auto round_trip =
				dotnet::make_method_invoker<bool()>(assembly.get_type("Tests", "JsonSaver"), "RoundTrip");
			EXPECT(round_trip() == true);
		};
		EXPECT_NOTHROWS(expression());
		dotnet::set_log_handler("trace", trace_handler);
		dotnet::set_log_handler("error", error_handler);
		EXPECT(unloaded_cleanly);
		EXPECT(!leaked);
	};

	TEST_CASE("dotnetpp : a domain whose member attributes were read unloads")
	{
		// The member caches outlive a domain's unload; an attribute instance kept in them would keep the domain
		// alive through the values it holds.
		const std::string domain_name = "dotnetpp_attribute_unload";
		const auto default_handler = dotnet::get_log_handler("default");
		const auto trace_handler = dotnet::get_log_handler("trace");
		const auto error_handler = dotnet::get_log_handler("error");
		bool unloaded_cleanly = false;
		bool leaked = false;
		auto capture = [&](const std::string& message)
		{
			if(message.find("domain '" + domain_name + "' unloaded cleanly") != std::string::npos)
			{
				unloaded_cleanly = true;
			}
			if(message.find("domain '" + domain_name + "' LEAKED") != std::string::npos)
			{
				leaked = true;
			}
			if(default_handler)
			{
				default_handler(message);
			}
		};
		dotnet::set_log_handler("trace", capture);
		dotnet::set_log_handler("error", capture);
		auto expression = [&]()
		{
			dotnet::compiler_params params;
			params.files = {DATA_DIR "managed/attribute_unload.cs"};
			params.output_name = DATA_DIR "dotnetpp_tests_attribute_unload.dll";
			EXPECT(dotnet::compile(params) == true);
			dotnet::domain child(domain_name);
			auto assembly = child.get_assembly(DATA_DIR "dotnetpp_tests_attribute_unload.dll");
			auto type = assembly.get_type("Tests", "AttributeUnloadHolder");
			auto field = type.get_field("noted");
			EXPECT(field.has_attribute("UnloadNoteAttribute"));
			EXPECT(field.has_attribute_fullname("Tests.UnloadNoteAttribute"));
			EXPECT(!field.has_attribute("ObsoleteAttribute"));
			EXPECT(field.get_attribute("UnloadNoteAttribute").valid());
			EXPECT(!field.get_attribute("ObsoleteAttribute").valid());
			EXPECT(field.get_attributes().size() == 1);
			auto property = type.get_property("Noted");
			EXPECT(property.has_attribute("UnloadNoteAttribute"));
			EXPECT(property.get_attribute_fullname("Tests.UnloadNoteAttribute").valid());
			EXPECT(property.get_attributes().size() == 1);
		};
		EXPECT_NOTHROWS(expression());
		dotnet::set_log_handler("trace", trace_handler);
		dotnet::set_log_handler("error", error_handler);
		EXPECT(unloaded_cleanly);
		EXPECT(!leaked);
	};
#endif
}

} // namespace dotnetpp
