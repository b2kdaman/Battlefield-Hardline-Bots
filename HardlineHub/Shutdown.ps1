# Used only after a normal, interactive Hub close. Keep the supervisor alive
# until the local processes have exited, including during a slow database flush.
function Get-HubLocalProcess([string]$file) {
    $name = [IO.Path]::GetFileNameWithoutExtension($file)
    foreach ($p in Get-Process -Name $name -ErrorAction SilentlyContinue) {
        if ($p.Path -eq $file) { $p }
    }
}

function Test-HubListener([int]$port, [int]$owner) {
    # RCON and mysqladmin both connect to IPv4 loopback.
    $listeners = Get-CimInstance -Namespace root/StandardCimv2 -ClassName MSFT_NetTCPConnection -Filter "LocalPort=$port AND State=2" -ErrorAction Stop
    $local = @($listeners | Where-Object { $_.LocalAddress -in '127.0.0.1','0.0.0.0','::' })
    return $local.Count -gt 0 -and !($local | Where-Object { $_.OwningProcess -ne $owner })
}

function Stop-HubProcess($process) {
    # Use the same process object throughout to avoid targeting a reused PID.
    if ($process.HasExited) { return }
    if ($process.CloseMainWindow() -and $process.WaitForExit(2000)) { return }
    if (!$process.HasExited) { $process.Kill() }
    if (!$process.WaitForExit(4000)) { throw "Still running: $($process.ProcessName)" }
}

function Stop-HubMatch($slot) {
    $exe = Join-Path $server 'bfh_server_Final.exe'
    $matchesHere = @(Get-HubLocalProcess $exe)
    if (!$matchesHere.Count) { return }
    $records = @(Get-ServerProcs)
    foreach ($p in $matchesHere) {
        $row = $records | Where-Object { $_.ProcessId -eq $p.Id -and $_.ExecutablePath -eq $exe }
        if (!$row -or (Find-ServerPid $slot @($row)) -ne $p.Id -or $p.HasExited) { continue }
        if (Test-HubListener $slot.RconPort $p.Id) {
            Invoke-Rcon $slot @(, @('admin.shutDown')) | Out-Null
            if ($p.WaitForExit(15000)) { continue }
        }
        # A server still starting up may not have opened its RCON port.
        Stop-HubProcess $p
    }
}

function Test-HubHelper($row, $slot, [string]$dir) {
    # Never stop a general-purpose shell, terminal or unrelated Node server.
    $cmd = $row.CommandLine
    if (!$cmd -or $row.ProcessId -eq $PID) { return $false }
    if ($row.Name -eq 'node.exe') {
        $rec = [regex]::Escape((Join-Path $dir 'tools\Map3D\record.js'))
        $bat = [regex]::Escape($slot.BotBat)
        $pattern = '^\s*(?:"[^"]+"|\S+)\s+"{0}"\s+"{1}"\s*$' -f $rec,$bat
        return $cmd -match $pattern
    }
    if ($row.Name -ne 'powershell.exe' -or $cmd -notmatch '^\s*(?:"[^"]+"|\S+)\s+-NoProfile\s+-ExecutionPolicy\s+Bypass\s+-WindowStyle\s+Hidden\s+-File\s+') { return $false }
    $file = [regex]::Escape($dir)
    $path = [regex]::Escape($Portable)
    $pattern = '(?i)\s-File\s+"{0}\\Thugbot-(Chat|Keys)\.ps1"\s+-Portable\s+"{1}"(?:\s|$)' -f $file,$path
    if ($cmd -notmatch $pattern) { return $false }
    if ($cmd -match '\s-ServerNumber\s+(\d+)') { return [int]$Matches[1] -eq $slot.N }
    return $slot.N -eq 1
}

function Stop-HubHelpers($slot) {
    $dir = Split-Path $hubLauncher
    $rows = Get-CimInstance Win32_Process -Filter "Name='node.exe' OR Name='powershell.exe'" -ErrorAction Stop
    foreach ($row in $rows) {
        if (!(Test-HubHelper $row $slot $dir)) { continue }
        $p = Get-Process -Id $row.ProcessId -ErrorAction SilentlyContinue
        if ($p -and $p.Path -eq $row.ExecutablePath -and
            [math]::Abs(($p.StartTime - $row.CreationDate).TotalSeconds) -lt 1) {
            Stop-HubProcess $p
        }
    }
}

function Stop-HubDatabase {
    $db = @(Get-HubLocalProcess (Join-Path $xampp 'mysql\bin\mysqld.exe'))
    if (!$db.Count) { return }
    if ($db.Count -ne 1 -or !(Test-HubListener 3306 $db[0].Id)) {
        throw 'Could not verify the local database listener. MySQL was left running.'
    }
    $admin = Join-Path $xampp 'mysql\bin\mysqladmin.exe'
    $argsList = '--no-defaults --protocol=tcp --host=127.0.0.1 --port=3306 --connect-timeout=3 --user=root shutdown'
    $request = Start-Process -FilePath $admin -ArgumentList $argsList -WorkingDirectory $xampp -WindowStyle Hidden -PassThru -ErrorAction Stop
    if (!$db[0].WaitForExit(15000)) {
        throw 'MySQL did not complete a clean shutdown. The database was not forced to exit.'
    }
    [void]$request.WaitForExit(1000)
}

function Stop-HubSession {
    $ErrorActionPreference = 'Stop'
    $notes = [Collections.Generic.List[string]]::new()
    try {
        Stop-HubMatch $srv[1]
        if (Get-HubLocalProcess (Join-Path $server 'bfh_server_Final.exe')) {
            $notes.Add('Kept shared services for another local Hardline server.')
        } else {
            try { Stop-HubHelpers $srv[1] } catch { $notes.Add('A recorder or chat helper could not be stopped.') }
            foreach ($exe in @(
                (Join-Path $emuDir 'BlazeServerH.exe'),
                (Join-Path $redirDir 'gosredirector.ea.com.exe'),
                (Join-Path $xampp 'apache\bin\httpd.exe')
            )) {
                foreach ($p in Get-HubLocalProcess $exe) {
                    try { Stop-HubProcess $p } catch { $notes.Add("Could not stop $exe") }
                }
            }
            if (Get-HubLocalProcess (Join-Path $emuDir 'BlazeServerH.exe')) {
                $notes.Add('Kept the database while the emulator is running.')
            } else {
                Stop-HubDatabase
            }
        }
    } catch { $notes.Add($_.Exception.Message) }
    if (!$notes.Count) { $notes.Add('Local shutdown complete.') }
    [IO.File]::WriteAllLines((Join-Path $hubDir 'shutdown.log'),$notes.ToArray())
}
