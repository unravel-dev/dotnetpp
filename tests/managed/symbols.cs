/*
 * Fixture for the coreclr test of the symbols a woven assembly keeps: compiled with
 * symbols_fields.cs, whose type has no method body, so the compiler lists that file in a
 * TypeDefinitionDocuments record; weaving rewrites the pdb and must not leave that record naming
 * another file. SymbolsCheck has a nested type, which the rewritten assembly lists right after it
 * rather than after every top-level type, so the rows of the types move.
 */
using System;
using System.IO;
using System.Reflection.Metadata;
using System.Reflection.Metadata.Ecma335;
using System.Reflection.PortableExecutable;
using System.Runtime.CompilerServices;

namespace Tests
{

public static class SymbolsCheck
{
	private static readonly Guid TypeDefinitionDocumentsKind = new Guid("932E74BC-DBA9-4478-8D46-0F32A7BAB3D3");

	// Never called: an internal call makes the weaver rewrite this assembly and its pdb.
	[MethodImpl(MethodImplOptions.InternalCall)]
	private static extern int NativeUnused();

	/// Counts the TypeDefinitionDocuments records of the assembly's pdb that name a row past the
	/// end of the document table, or a file that does not declare the type; -1 without a pdb.
	public static int CountWrongTypeDocuments(string assemblyPath)
	{
		string pdbPath = Path.ChangeExtension(assemblyPath, ".pdb");
		if (!File.Exists(pdbPath))
		{
			return -1;
		}
		using var library = new PEReader(new MemoryStream(File.ReadAllBytes(assemblyPath)));
		using var symbols = MetadataReaderProvider.FromPortablePdbStream(new MemoryStream(File.ReadAllBytes(pdbPath)));
		MetadataReader metadata = library.GetMetadataReader();
		MetadataReader pdb = symbols.GetMetadataReader();
		int wrong = 0;
		foreach (TypeDefinitionHandle handle in metadata.TypeDefinitions)
		{
			string name = metadata.GetString(metadata.GetTypeDefinition(handle).Name);
			foreach (CustomDebugInformationHandle recordHandle in pdb.GetCustomDebugInformation(handle))
			{
				CustomDebugInformation record = pdb.GetCustomDebugInformation(recordHandle);
				if (pdb.GetGuid(record.Kind) != TypeDefinitionDocumentsKind)
				{
					continue;
				}
				BlobReader blob = pdb.GetBlobReader(record.Value);
				while (blob.RemainingBytes > 0)
				{
					int row = blob.ReadCompressedInteger();
					if (!Documents.DoesDeclare(pdb, row, name))
					{
						wrong++;
					}
				}
			}
		}
		return wrong;
	}

	private static class Documents
	{
		internal static bool DoesDeclare(MetadataReader pdb, int row, string typeName)
		{
			if (row < 1 || row > pdb.Documents.Count)
			{
				return false;
			}
			string file = pdb.GetString(pdb.GetDocument(MetadataTokens.DocumentHandle(row)).Name);
			return File.ReadAllText(file).Contains("class " + typeName);
		}
	}
}

} // namespace Tests
