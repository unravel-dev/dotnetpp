#pragma once

#include "clr_bridge.h"
#include "clr_config.h"
#include "clr_member_meta.h"
#include "clr_object.h"
#include "clr_type.h"
#include "clr_visibility.h"

#include <vector>

namespace clr
{

class clr_method;

class clr_property
{
public:
	struct meta_info;

	explicit clr_property(clr_handle property_handle);
	explicit clr_property(const clr_type& type, const std::string& name);

	auto get_name() const -> std::string;

	auto get_fullname() const -> std::string;

	auto get_full_declname() const -> std::string;

	auto get_type() const -> const clr_type&;

	auto get_get_method() const -> clr_method;

	auto get_set_method() const -> clr_method;

	auto get_visibility() const -> visibility;

	auto is_static() const -> bool;

	auto is_readonly() const -> bool;

	/// The attribute instances the property carries, made anew by each call.
	auto get_attributes() const -> std::vector<clr_object>;

	auto has_attribute_fullname(const std::string& attribute_full_name) const -> bool;

	auto has_attribute(const std::string& attribute_name) const -> bool;

	auto get_attribute(const std::string& attribute_name) const -> clr_object;

	auto get_attribute_fullname(const std::string& attribute_full_name) const -> clr_object;

	auto is_special_name() const -> bool;

	auto has_default() const -> bool;

	auto is_valid() const -> bool;

	/// True if both wrappers refer to the same PropertyInfo.
	auto equals(const clr_property& other) const -> bool;

	friend auto operator==(const clr_property& a, const clr_property& b) -> bool
	{
		return a.equals(b);
	}

	friend auto operator!=(const clr_property& a, const clr_property& b) -> bool
	{
		return !a.equals(b);
	}

	/// Backend handle. Prefer is_valid() / equals() over raw handle checks.
	auto get_internal_ptr() const -> clr_handle;

private:
	void generate_meta(const clr_type& declaring_type);

	/// The type names of the property's attributes, read once and kept in its metadata.
	auto get_attribute_type_names() const -> const std::vector<clr_attribute_type_names>&;

	clr_type type_;

	non_owning_ptr<void> property_ = nullptr;

	std::shared_ptr<meta_info> meta_{};
};

struct clr_property::meta_info : clr_member_meta_info
{
	mutable std::vector<clr_attribute_type_names> attribute_types;
	mutable bool attribute_types_cached = false;
};

void reset_property_cache();

} // namespace clr
