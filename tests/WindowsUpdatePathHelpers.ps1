Add-Type -TypeDefinition @'
using System.Runtime.InteropServices;
using System.Text;

public static class OpenDAWTestPaths {
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    public static extern uint GetShortPathName(string path, StringBuilder output, uint capacity);

    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    [return: MarshalAs(UnmanagedType.U1)]
    public static extern bool CreateSymbolicLink(string link, string target, int flags);
}
'@

function Get-TestShortPath([string] $Path) {
    $buffer = [Text.StringBuilder]::new(32768)
    $size = [OpenDAWTestPaths]::GetShortPathName($Path,$buffer,$buffer.Capacity)
    if (!$size -or $size -ge $buffer.Capacity) {
        throw [ComponentModel.Win32Exception]::new([Runtime.InteropServices.Marshal]::GetLastWin32Error())
    }
    return $buffer.ToString()
}
