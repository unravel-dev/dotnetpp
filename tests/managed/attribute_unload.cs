/*
 * Fixture for the coreclr test "a domain whose member attributes were read unloads": a field and a property
 * whose attribute holds a value of a type of this collectible context. Asking the native side whether they
 * carry the attribute must leave nothing that keeps the context alive.
 */
using System;

namespace Tests
{

public enum UnloadMode
{
	First,
	Second,
}

[AttributeUsage(AttributeTargets.Field | AttributeTargets.Property)]
public sealed class UnloadNoteAttribute : Attribute
{
	public UnloadNoteAttribute(params object[] values)
	{
		Values = values;
	}

	public object[] Values { get; }
}

public class AttributeUnloadHolder
{
	[UnloadNote(UnloadMode.Second)]
	public int noted;

	[UnloadNote(UnloadMode.First)]
	public int Noted { get; set; }
}

} // namespace Tests
