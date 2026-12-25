$OpenDAWPrograms = @('OpenDAW','OpenDAW-MCP-Server','OpenDAWPluginScanner','OpenDAW-Cluster-Worker','OpenDAW-Cluster-Compute')

# NSIS extracts a native plug-in named System.dll alongside this script.
$frameworkSystem = [Diagnostics.Process].Assembly.Location
Add-Type -ReferencedAssemblies $frameworkSystem -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

public sealed class OpenDAWUpdateImage : IDisposable {
    const uint QueryAndWait = 0x101000;
    const uint Terminate = 1;
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern SafeWaitHandle OpenProcess(uint rights, bool inherit, int id);
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern bool QueryFullProcessImageName(SafeWaitHandle process, int flags, StringBuilder path, ref int length);
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern uint GetShortPathName(string path, StringBuilder result, uint capacity);
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern uint WaitForSingleObject(SafeWaitHandle process, uint millis);
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool TerminateProcess(SafeWaitHandle process, uint code);

    readonly SafeWaitHandle handle;
    readonly bool canTerminate;
    public readonly int Id;
    public readonly string Name, Path;
    public OpenDAWUpdateImage(int id) {
        Id = id;
        handle = OpenProcess(QueryAndWait | Terminate, false, id);
        canTerminate = !handle.IsInvalid;
        if (!canTerminate) {
            handle.Dispose();
            handle = OpenProcess(QueryAndWait, false, id);
        }
        if (handle.IsInvalid) {
            int error = Marshal.GetLastWin32Error();
            handle.Dispose();
            throw new Win32Exception(error);
        }
        var path = new StringBuilder(32768);
        int length = path.Capacity;
        if (!QueryFullProcessImageName(handle, 0, path, ref length)) {
            int error = Marshal.GetLastWin32Error();
            handle.Dispose();
            throw new Win32Exception(error);
        }
        try {
            Path = System.IO.Path.GetFullPath(path.ToString());
            Name = System.IO.Path.GetFileNameWithoutExtension(Path);
        } catch { handle.Dispose(); throw; }
    }
    public static string ShortProcessName(string path) {
        var shortPath = new StringBuilder(32768);
        uint length = GetShortPathName(path, shortPath, (uint)shortPath.Capacity);
        if (length == 0 || length >= shortPath.Capacity) return null;
        return System.IO.Path.GetFileNameWithoutExtension(shortPath.ToString());
    }
    public bool Running { get {
        uint result = WaitForSingleObject(handle, 0);
        if (result == 258) return true;
        if (result == 0) return false;
        throw new Win32Exception(Marshal.GetLastWin32Error());
    }}
    public bool RequestClose() {
        if (!Running) return true;
        using (var process = Process.GetProcessById(Id)) return process.CloseMainWindow();
    }
    public void EndStatelessHelper() {
        if (!Running) return;
        if (!canTerminate) throw new Win32Exception(5);
        if (!TerminateProcess(handle, 75)) {
            int error = Marshal.GetLastWin32Error();
            if (Running) throw new Win32Exception(error);
        }
    }
    public void Dispose() { handle.Dispose(); }
}
'@

function Get-OpenDAWImages([string] $Root) {
    $snapshotNames = @($OpenDAWPrograms)
    foreach ($program in $OpenDAWPrograms) {
        $alias = [OpenDAWUpdateImage]::ShortProcessName((Join-Path $Root ($program + '.exe')))
        if ($alias -and $snapshotNames -notcontains $alias) { $snapshotNames += $alias }
    }
    foreach ($candidate in Get-Process -Name $snapshotNames -ErrorAction SilentlyContinue) {
        try {
            $image = [OpenDAWUpdateImage]::new($candidate.Id)
        } catch {
            if (Get-Process -Id $candidate.Id -ErrorAction SilentlyContinue) {
                throw "$($candidate.ProcessName) (PID $($candidate.Id)): executable path could not be verified. $($_.Exception.Message)"
            }
            continue
        } finally { $candidate.Dispose() }
        $expected = Join-Path $Root ($image.Name + '.exe')
        if ($OpenDAWPrograms -contains $image.Name -and
            [string]::Equals($image.Path,$expected,[StringComparison]::OrdinalIgnoreCase) -and $image.Running) {
            $image
        } else { $image.Dispose() }
    }
}

function Describe-OpenDAWImages($Images) {
    return (($Images | ForEach-Object {"$($_.Name) (PID $($_.Id))"}) -join ', ')
}

function Confirm-OpenDAWClosure($Images, [bool] $Interactive, [bool] $Consent) {
    if (!$Images.Count) { return }
    $description = Describe-OpenDAWImages $Images
    Write-UpdateLog "OpenDAW processes: $description"
    if ($Consent) { return }
    if (!$Interactive) { throw "$description. Restart the interactive installer or explicitly pass /CLOSEOPENDAW." }
    Add-Type -AssemblyName System.Windows.Forms
    $message = "The updater will close these OpenDAW processes after saved work and audio jobs are ready to close.`n`n$description`n`nFinish ongoing work and save songs and SoundFont projects before continuing. OpenCode and other client applications will stay open.`n`nAllow the updater to close this installation and, if necessary, end its MCP and scanner helpers?"
    $choice = [Windows.Forms.MessageBox]::Show($message,'OpenDAW Update','YesNo','Question','Button2')
    if ($choice -ne 'Yes') { throw 'Automatic OpenDAW shutdown was declined.' }
}

function Wait-OpenDAWImages([string] $Root, [string[]] $Names, [int] $Seconds) {
    $deadline = [Diagnostics.Stopwatch]::StartNew()
    do {
        $images = @(Get-OpenDAWImages $Root)
        try {
            $remaining = @($images | Where-Object Name -In $Names)
            if (!$remaining.Count) { return $true }
        } finally { foreach ($image in $images) { $image.Dispose() } }
        Start-Sleep -Milliseconds 200
    } while ($deadline.Elapsed.TotalSeconds -lt $Seconds)
    return $false
}

function Stop-OpenDAWImages([string] $Root, [bool] $Authorized, [string[]] $ModifiedImages) {
    $images = @(Get-OpenDAWImages $Root)
    try {
        if (!$images.Count) { return }
        if (!$Authorized) { throw "$(Describe-OpenDAWImages $images): a process started after confirmation. Retry to approve its shutdown." }
        $unverified = @($images | Where-Object Name -In $ModifiedImages)
        if ($unverified.Count) { throw "$(Describe-OpenDAWImages $unverified): close the modified executable before repairing it." }
        foreach ($image in $images | Where-Object Name -EQ OpenDAW) {
            Write-UpdateLog "Closing OpenDAW (PID $($image.Id))."
            try { [void] $image.RequestClose() }
            catch { if ($image.Running) { throw "OpenDAW (PID $($image.Id)): $($_.Exception.Message)" } }
        }
    } finally { foreach ($image in $images) { $image.Dispose() } }
    # Give the app and compute jobs time to finish. They cannot be force-stopped.
    $protected = @('OpenDAW','OpenDAW-Cluster-Compute','OpenDAW-Cluster-Worker')
    if (!(Wait-OpenDAWImages $Root $protected 45)) {
        $images = @(Get-OpenDAWImages $Root)
        try {
            throw "$(Describe-OpenDAWImages @($images | Where-Object Name -In $protected)): save open work and finish active jobs. A legacy Windows cluster worker must be stopped through its own console or service controls."
        } finally { foreach ($image in $images) { $image.Dispose() } }
    }
    $helpers = @('OpenDAW-MCP-Server','OpenDAWPluginScanner')
    Write-UpdateLog 'Disconnecting MCP servers and waiting for scanner helpers.'
    if (!(Wait-OpenDAWImages $Root $helpers 4)) {
        $images = @(Get-OpenDAWImages $Root)
        try {
            foreach ($image in $images | Where-Object Name -In $helpers) {
                Write-UpdateLog "Ending idle helper $($image.Name) (PID $($image.Id))."
                try { $image.EndStatelessHelper() }
                catch { throw "$($image.Name) (PID $($image.Id)): $($_.Exception.Message)" }
            }
        } finally { foreach ($image in $images) { $image.Dispose() } }
    }
    Assert-OpenDAWStopped $Root
}

function Assert-OpenDAWStopped([string] $Root) {
    if (Wait-OpenDAWImages $Root $OpenDAWPrograms 3) { return }
    $images = @(Get-OpenDAWImages $Root)
    try {
        if ($images.Count) { throw "$(Describe-OpenDAWImages $images): still running after the shutdown deadline." }
    } finally { foreach ($image in $images) { $image.Dispose() } }
}

function Read-OpenDAWLaunchPermissions([string] $Root) {
    foreach ($name in $OpenDAWPrograms) {
        $relative = $name + '.exe'
        $file = Resolve-PayloadPath $Root $relative
        if (Test-Path -LiteralPath $file -PathType Leaf) {
            $acl = Get-Acl -LiteralPath $file
            [pscustomobject]@{path=$relative;sddl=$acl.GetSecurityDescriptorSddlForm('Access')}
        }
    }
}

function Set-OpenDAWLaunchPermissions([string] $Root, $Entries, [bool] $Block) {
    foreach ($entry in $Entries) {
        if ($OpenDAWPrograms -notcontains ([IO.Path]::GetFileNameWithoutExtension($entry.path)) -or
            [IO.Path]::GetExtension($entry.path) -ne '.exe' -or [IO.Path]::GetFileName($entry.path) -ne $entry.path) {
            throw "Unexpected executable ACL entry: $($entry.path)"
        }
        $file = Resolve-PayloadPath $Root $entry.path
        $acl = Get-Acl -LiteralPath $file
        $acl.SetSecurityDescriptorSddlForm($entry.sddl,'Access')
        if ($Block) {
            $everyone = New-Object Security.Principal.SecurityIdentifier('S-1-1-0')
            $denyExecution = New-Object Security.AccessControl.FileSystemAccessRule($everyone,'ExecuteFile','Deny')
            $acl.AddAccessRule($denyExecution)
        }
        Set-Acl -LiteralPath $file -AclObject $acl
    }
}
