#include "clr_exception.h"

#include <algorithm>
#include <sstream>

namespace clr
{

clr_thunk_exception::clr_thunk_exception(const clr_exception_info& info)
	: clr_exception(info.exception_typename + "(" + info.message + ")\n" + info.stacktrace)
	, info_(info)
{
}

auto clr_thunk_exception::exception_typename() const -> const std::string&
{
	return info_.exception_typename;
}

auto clr_thunk_exception::message() const -> const std::string&
{
	return info_.message;
}

auto clr_thunk_exception::source() const -> const std::string&
{
	return info_.source;
}

auto clr_thunk_exception::stacktrace() const -> const std::string&
{
	return info_.stacktrace;
}

auto make_thunk_exception(clr_exception_info_raw& raw) -> clr_thunk_exception
{
	clr_thunk_exception::clr_exception_info info;
	info.exception_typename = take_string(raw.type_name);
	info.message = take_string(raw.message);
	info.source = take_string(raw.source);
	info.stacktrace = take_string(raw.stack_trace);
	raw = {};
	return clr_thunk_exception(info);
}

void throw_if_exception(clr_exception_info_raw& raw)
{
	if(raw.has_value != 0)
	{
		throw make_thunk_exception(raw);
	}
}

namespace
{
thread_local std::string pending_exception_payload;
thread_local bool pending_exception_set = false;
} // namespace

void raise_exception(const std::string& name_space, const std::string& class_name, const std::string& message)
{
	// The first exception of a call wins: on mono it unwinds at once and nothing after it runs.
	if(pending_exception_set)
	{
		return;
	}
	pending_exception_payload = name_space + "|" + class_name + "|" + message;
	pending_exception_set = true;
}

auto consume_pending_exception() -> const char*
{
	if(!pending_exception_set)
	{
		return nullptr;
	}

	pending_exception_set = false;
	return pending_exception_payload.c_str();
}

namespace
{
/// Where a stack trace line names its source, "<path>.cs:line <number>" or "<path>.cs:<number>"; false when it names none.
auto parse_source_location(const std::string& line, stack_frame_info& frame) -> bool
{
	static const std::string extension = ".cs:";
	static const std::string line_word = "line ";
	static const std::string path_start = ") in ";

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
	// A frame's path follows its method's parameters and may hold spaces; elsewhere it is the word before the number.
	const auto parameters_end = line.rfind(path_start, extension_begin);
	const auto word_begin = line.find_last_of(" \t", extension_begin) + 1;
	const auto path_begin = parameters_end == std::string::npos ? word_begin : parameters_end + path_start.size();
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

} // namespace clr
