#pragma once

#include "clr_config.h"

#include <memory>
#include <string>
#include <vector>

namespace clr
{

/// The type of an attribute a member carries, by its names: what a member's cache keeps to answer
/// has_attribute. The cache keeps no attribute instance: an instance holds whatever its constructor was given,
/// values of a collectible context's types too, and a handle to it kept past that context's unload would keep
/// the context alive.
struct clr_attribute_type_names
{
	std::string name;
	std::string fullname;
};

struct clr_member_meta_info
{
	std::string name;
	std::string fullname;
	std::string full_declname;
	int32_t flags = 0;
};

template<typename Meta>
auto meta_name(const std::shared_ptr<Meta>& meta) -> std::string
{
	return meta ? meta->name : std::string{};
}

template<typename Meta>
auto meta_fullname(const std::shared_ptr<Meta>& meta) -> std::string
{
	return meta ? meta->fullname : std::string{};
}

template<typename Meta>
auto meta_full_declname(const std::shared_ptr<Meta>& meta) -> std::string
{
	return meta ? meta->full_declname : std::string{};
}

} // namespace clr
