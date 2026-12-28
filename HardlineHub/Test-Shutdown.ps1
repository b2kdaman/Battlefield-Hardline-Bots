# Run under Windows PowerShell 5.1. No live processes, ports or services.
$ErrorActionPreference='Stop'
. "$PSScriptRoot\Shutdown.ps1"
function Assert-HubTest($ok, $message) { if (!$ok) { throw $message } }
$Portable='C:\Test App\BF-Portable'
$server=Join-Path $Portable 'Battlefield_BFH_Server'
$emuDir=Join-Path $Portable 'BFH-EMU'
$redirDir=Join-Path $Portable 'Redirector'
$xampp=Join-Path $Portable 'xampp'
$dir='C:\Test App\_modfiles\ThugbotHardline-V0.5'
$srv=@{1=@{N=1;GamePort=25200;RconPort=47200;BotBat="$server\!StartServer-Bots.bat"}}
$row=@{Name='node.exe';CommandLine="node.exe `"$dir\tools\Map3D\record.js`" `"$server\!StartServer-Bots.bat`""}
Assert-HubTest (Test-HubHelper $row $srv[1] $dir) 'Local recorder excluded'
$row.CommandLine=$row.CommandLine.Replace('Test App','Other App')
Assert-HubTest (!(Test-HubHelper $row $srv[1] $dir)) 'Foreign recorder included'
$row=@{Name='powershell.exe';CommandLine=('powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "{0}\Thugbot-Chat.ps1" -Portable "{1}" -ServerNumber 1' -f $dir,$Portable)}
Assert-HubTest (Test-HubHelper $row $srv[1] $dir) 'Chat helper excluded'
$row.CommandLine=$row.CommandLine.Replace('Number 1','Number 2')
Assert-HubTest (!(Test-HubHelper $row $srv[1] $dir)) 'Wrong chat slot'
$row.CommandLine=$row.CommandLine.Replace('Chat','Keys').Replace('-ServerNumber 2','-Player "Test"')
Assert-HubTest (Test-HubHelper $row $srv[1] $dir) 'Keys helper excluded'

function Get-CimInstance { @(@{LocalAddress='0.0.0.0';OwningProcess=101}) }
Assert-HubTest (Test-HubListener 3306 101) 'Local listener excluded'
Assert-HubTest (!(Test-HubListener 3306 102)) 'Wrong database owner'
# A second instance and another installation must never receive the shutdown.
function Get-HubLocalProcess($file) {
    foreach ($id in 101,102,103) {
        $p=[pscustomobject]@{Id=$id;HasExited=$false}
        $p | Add-Member ScriptMethod WaitForExit {param($ms) $true}
        $p
    }
}
function Get-ServerProcs {
    @{ProcessId=101;ExecutablePath="$server\bfh_server_Final.exe";CommandLine='-GamePort 25200'}
    @{ProcessId=102;ExecutablePath="$server\bfh_server_Final.exe";CommandLine='-GamePort 25201'}
    @{ProcessId=103;ExecutablePath='C:\Other\bfh_server_Final.exe';CommandLine='-GamePort 25200'}
}
function Find-ServerPid($s,$procs) {
    foreach ($p in $procs) {
        if ($p.CommandLine -match "-GamePort\s+$($s.GamePort)(\D|$)") { return $p.ProcessId }
    }
    return 0
}
function Invoke-Rcon($slot,$commands) {
    $script:sent += "$($slot.N) $($commands[0][0])"
}
function Stop-HubProcess($p) { $script:fallback += $p.Id }
$sent=@(); $fallback=@()
Stop-HubMatch $srv[1]
Assert-HubTest (($sent -join ',') -eq '1 admin.shutDown' -and !$fallback.Count) 'Wrong RCON shutdown scope'
function Get-CimInstance { @() }
Stop-HubMatch $srv[1]
Assert-HubTest ($sent.Count -eq 1 -and ($fallback -join ',') -eq '101') 'Wrong starting server targeted'
function Get-CimInstance { @(@{LocalAddress='0.0.0.0';OwningProcess=101}) }

function Get-HubLocalProcess($file) {
    if ($file -like '*bfh_server_Final.exe') { if ($script:shared) { 'slot2' } }
    elseif ($file -like '*mysqld.exe') { @{Id=102} }
    elseif (!$script:stopped.Contains($file)) { $file }
}
function Start-Process { $script:unsafe=$true }
$unsafe=$false
try { Stop-HubDatabase } catch { if ($_.Exception.Message -notlike '*database listener*') { throw } }
Assert-HubTest (!$unsafe) 'Unverified database shutdown'

$stopped=[Collections.Generic.List[string]]::new()
function Stop-HubMatch($slot) { $stopped.Add("server$($slot.N)") }
function Stop-HubHelpers { $stopped.Add('helpers') }
function Stop-HubDatabase { $stopped.Add('database') }
function Stop-HubProcess($p) { $stopped.Add($p) }
$hubDir=Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
[void][IO.Directory]::CreateDirectory($hubDir)
try {
    $shared=$true
    Stop-HubSession
    Assert-HubTest (($stopped -join ',') -eq 'server1') 'Shared services affected'
    $shared=$false
    $stopped.Clear()
    Stop-HubSession
    Assert-HubTest (($stopped -join ',') -eq "server1,helpers,$emuDir\BlazeServerH.exe,$redirDir\gosredirector.ea.com.exe,$xampp\apache\bin\httpd.exe,database") 'Wrong shutdown order'
} finally {
    [IO.File]::Delete((Join-Path $hubDir 'shutdown.log'))
    [IO.Directory]::Delete($hubDir)
}
'Hub shutdown tests passed'
