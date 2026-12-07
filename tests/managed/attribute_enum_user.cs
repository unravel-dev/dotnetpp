/*
 * Fixture for the coreclr test "an attribute argument of another assembly's enum weaves": a field whose
 * attribute takes an enum declared in attribute_enum_library.cs, which is compiled into another assembly in
 * another folder. Reading this attribute needs that assembly, and so does the internal call the weaver
 * rewrites here.
 */
using System.Runtime.CompilerServices;
using Tests.AttributeEnums;

namespace Tests
{

public class AttributeEnumUser
{
	[Note("A field with a note.", Severity.High)]
	public int noted;

	[MethodImpl(MethodImplOptions.InternalCall)]
	public static extern int AttributeEnumUserCall();
}

} // namespace Tests
