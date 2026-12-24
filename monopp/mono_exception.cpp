#include "mono_exception.h"
#include "mono_object.h"
#include "mono_property_invoker.h"
#include "mono_type.h"

#include <algorithm>
#include <sstream>

BEGIN_MONO_INCLUDE
#include <mono/metadata/exception.h>
END_MONO_INCLUDE

namespace mono
{

auto get_exception_info(MonoObject* ex) -> mono_thunk_exception::mono_exception_info
{
	auto obj = mono_object(ex);
	const auto& type = obj.get_type();
	const auto& exception_typename = type.get_fullname();

	auto source_prop = type.get_property("Source");
	auto mutable_source_prop = make_property_invoker<std::string>(source_prop);

	auto message_prop = type.get_property("Message");
	auto mutable_message_prop = make_property_invoker<std::string>(message_prop);

	auto stacktrace_prop = type.get_property("StackTrace");
	auto mutable_stack_prop = make_property_invoker<std::string>(stacktrace_prop);

	auto source = mutable_source_prop.get_value(obj);
	auto message = mutable_message_prop.get_value(obj);
	auto stacktrace = mutable_stack_prop.get_value(obj);
	return {exception_typename, message, source, stacktrace};
}

mono_thunk_exception::mono_thunk_exception(MonoObject* ex)
	: mono_thunk_exception(get_exception_info(ex))
{
}

auto mono_thunk_exception::exception_typename() const -> const std::string&
{
	return info_.exception_typename;
}

auto mono_thunk_exception::message() const -> const std::string&
{
	return info_.message;
}

auto mono_thunk_exception::source() const -> const std::string&
{
	return info_.source;
}

auto mono_thunk_exception::stacktrace() const -> const std::string&
{
	return info_.stacktrace;
}

mono_thunk_exception::mono_thunk_exception(const mono_exception_info& info)
	: mono_exception(info.exception_typename + "(" + info.message + ")\n" + info.stacktrace)
	, info_(info)
{
}

void raise_exception(const std::string& name_space, const std::string& class_name, const std::string& message)
{
	// Create a managed exception: System.InvalidOperationException
	MonoException* exception =
		mono_exception_from_name_msg(mono_get_corlib(),
									 name_space.c_str(), class_name.c_str(), message.c_str());

	// Raise the exception in the managed runtime
	mono_raise_exception(exception);
}

namespace
{
/// Where a stack trace line names its source, "<path>.cs:line <number>" or "<path>.cs:<number>"; false when it names none.
auto parse_source_location(const std::string& line, stack_frame_info& frame) -> bool
{
	static const std::string extension = ".cs:";
	static const std::string line_word = "line ";
	static const std::string path_start = "] in ";

	const auto extension_begin = line.find(extension);
	if(extension_begin == std::string::npos)
	{
		return false;
	}
	auto number_begin = extension_begin + extension.size();
	if(line.compare(number_begin, line_word.size(), line_word) == 0)
	{
		number_begin += line_word.size();
	}
	const auto number_end = std::min(line.find_first_not_of("0123456789", number_begin), line.size());
	if(number_end == number_begin || number_end - number_begin > 9)
	{
		return false;
	}
	// A frame's path follows the offset in its method, "Method () [0x00012] in <path>", or without one the method's
	// parameters, and may hold spaces; elsewhere it is the word before the number.
	auto method_end = line.rfind(path_start, extension_begin);
	if(method_end == std::string::npos)
	{
		method_end = line.rfind(") in ", extension_begin);
	}
	const auto word_begin = line.find_last_of(" \t", extension_begin) + 1;
	const auto path_begin = method_end == std::string::npos ? word_begin : method_end + path_start.size();
	const auto path_end = extension_begin + extension.size() - 1;
	frame.file_name = line.substr(path_begin, path_end - path_begin);
	frame.line = std::stoi(line.substr(number_begin, number_end - number_begin));
	return true;
}
} // namespace

auto extract_relevant_stack_frame(const std::string& input) -> stack_frame_info
{
	std::istringstream lines(input);
	std::string line;
	stack_frame_info frame{};
	// The first line with a source is the topmost frame that has one.
	while(std::getline(lines, line) && !parse_source_location(line, frame))
	{
	}
	return frame;
}

} // namespace mono
