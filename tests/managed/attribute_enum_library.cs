/*
 * Fixture for the coreclr test "an attribute argument of another assembly's enum weaves" (see
 * attribute_enum_user.cs): an enum and an attribute that takes it, compiled into a library of its own.
 */
using System;

namespace Tests.AttributeEnums
{

public enum Severity
{
	Low,
	High,
}

[AttributeUsage(AttributeTargets.Field)]
public sealed class NoteAttribute : Attribute
{
	public NoteAttribute(string text, Severity severity)
	{
		Text = text;
		Severity = severity;
	}

	public string Text { get; }

	public Severity Severity { get; }
}

} // namespace Tests.AttributeEnums
