#pragma once

#include "clr_bridge.h"
#include "clr_bridge_utils.h"
#include "clr_member_flags.h"
#include "clr_object.h"
#include "clr_visibility.h"

#include <string>
#include <vector>

namespace clr
{

inline auto make_member_full_declname(int32_t flags, const std::string& fullname) -> std::string
{
	std::string storage = has_member_flag_static(flags) ? " static " : " ";
	return to_string(visibility_from_flags(flags)) + storage + fullname;
}

inline auto find_attribute_by_name(const std::vector<clr_object>& attributes, const std::string& attribute_name)
	-> clr_object
{
	for(const auto& attr : attributes)
	{
		if(attr.get_type().get_name() == attribute_name)
		{
			return attr;
		}
	}
	return {};
}

inline auto find_attribute_by_fullname(const std::vector<clr_object>& attributes,
									   const std::string& attribute_full_name) -> clr_object
{
	for(const auto& attr : attributes)
	{
		if(attr.get_type().get_fullname() == attribute_full_name)
		{
			return attr;
		}
	}
	return {};
}

template<typename FillFn>
auto fetch_managed_objects(FillFn fill) -> std::vector<clr_object>
{
	return fetch_and_map<clr_object>(fill,
									 [](clr_handle handle) { return clr_object(managed_ptr::adopt(handle)); });
}

/// The type names of @p attributes, in order.
inline auto get_attribute_type_names(const std::vector<clr_object>& attributes)
	-> std::vector<clr_attribute_type_names>
{
	std::vector<clr_attribute_type_names> names;
	names.reserve(attributes.size());
	for(const auto& attr : attributes)
	{
		const auto& type = attr.get_type();
		names.push_back({type.get_name(), type.get_fullname()});
	}
	return names;
}

inline auto has_attribute_type_name(const std::vector<clr_attribute_type_names>& names,
									const std::string& attribute_name) -> bool
{
	for(const auto& entry : names)
	{
		if(entry.name == attribute_name)
		{
			return true;
		}
	}
	return false;
}

inline auto has_attribute_type_fullname(const std::vector<clr_attribute_type_names>& names,
										const std::string& attribute_full_name) -> bool
{
	for(const auto& entry : names)
	{
		if(entry.fullname == attribute_full_name)
		{
			return true;
		}
	}
	return false;
}

} // namespace clr
