using System;
using System.Runtime.InteropServices;

namespace Tests
{
public static class SearchPathUser
{
    [DllImport("dotnetpp_tests_native")]
    private static extern int dotnetpp_tests_add(int a, int b);

    [DllImport("dotnetpp_tests_missing")]
    private static extern int dotnetpp_tests_missing();

    public static int AddInLibrary(int a, int b)
    {
        return SearchPathLibrary.Add(a, b);
    }

    public static int AddInNativeLibrary(int a, int b)
    {
        return dotnetpp_tests_add(a, b);
    }

    public static bool FindsMissingLibrary()
    {
        try
        {
            dotnetpp_tests_missing();
            return true;
        }
        catch (DllNotFoundException)
        {
            return false;
        }
    }
}
}
