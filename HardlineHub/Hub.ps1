# The managed view lives inside Thugbot's existing WPF window. The Rust parent
# streams one bounded JSON sample at a time. No HTTP server or stored credentials.
param([switch]$TestHub)
$ErrorActionPreference = 'Stop'
# Load the inbox cmdlets before the nested WPF event loop handles profile actions.
Import-Module -Name "$PSHOME\Modules\Microsoft.PowerShell.Security\Microsoft.PowerShell.Security.psd1" -ErrorAction Stop
Add-Type -AssemblyName PresentationFramework, PresentationCore, WindowsBase, System.Drawing
$hubDir = $PSScriptRoot
. "$hubDir\Rotation.ps1"
. "$hubDir\Shutdown.ps1"
. "$hubDir\Tools.ps1"
. "$hubDir\Icons.ps1"
$hubLauncher = Join-Path (Split-Path $hubDir) 'ThugbotHardline-V0.5\Thugbot-Launcher.ps1'
$hubView = [Windows.Markup.XamlReader]::Parse([IO.File]::ReadAllText("$hubDir\Hub.xaml"))
$hub = @{}
foreach ($match in [regex]::Matches([IO.File]::ReadAllText("$hubDir\Hub.xaml"),'x:Name="(\w+)"')) {
    $key = $match.Groups[1].Value
    $hub[$key] = $hubView.FindName($key)
}
$hubPipe = [IO.StreamReader]::new([Console]::OpenStandardInput(),[Text.Encoding]::UTF8)
$hubRead = $hubPipe.ReadLineAsync()
$hubTimer = New-Object Windows.Threading.DispatcherTimer
$hubTimer.Interval = [TimeSpan]::FromMilliseconds(300)
$hubState = @{ reading=$false; packet=$null; page='Home'; listed=$false; nextLookup=[datetime]::MinValue
    prior=''; info=''; playAfter=[DateTime]::MinValue; ready=$false; testPhase=0; busy=$false; map=''; birth=[DateTime]::UtcNow }
$hubGreen='#72E4B1'; $hubOrange='#FFAC62'; $hubDim='#98A7B6'

function Set-HubPage([string]$page) {
    $hubState.page=$page
    $isOverview=$page -eq 'Home'
    $hub.Overview.Visibility=if($isOverview){'Visible'}else{'Collapsed'}
    $hub.Original.Visibility=if($isOverview){'Collapsed'}else{'Visible'}
    foreach($n in 'Home','Tools','MapView'){
        $hub[$n].Background=if($n -eq $page){'#303842'}else{'Transparent'}
        $hub[$n].Foreground=if($n -eq $page){'#FFFFFF'}else{'#AAB7C2'}
    }
    $glTimer.Stop(); $polTimer.Stop()
    if ($isOverview) { $hubState.refreshMaps=[datetime]::MinValue }
    else {
        if ($page -eq 'Tools') { Show-Page 'servers';Update-HubTools }
        elseif ($page -eq 'MapView') {
            if ($script:wv -and $script:webUrl -eq "http://localhost:$map3dPort/" -and (Port-Open $map3dPort)) { Show-Page 'maps' }
            elseif (Ensure-WebView) { Show-3D }
            else { Show-Page 'maps'; Say 'The map needs WebView2. Check the local runtime.' }
        }
    }
}
function Confirm-HubAction($text) {
    [Windows.MessageBox]::Show($win,$text,'Hardline Hub','YesNo','Question','No') -eq 'Yes'
}
# The WPF process owns the foreground when Play is pressed. Rust identifies
# the local game window. Recheck ownership here before requesting activation.
Add-Type -Name GameWindow -Namespace HardlineHub -MemberDefinition '
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindowAsync(IntPtr h, int show);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
'
function Request-HubGameFocus {
    if ($TestHub) {return}
    $hubState.focusUntil=[DateTime]::UtcNow.AddSeconds(90)
    $hubState.focusAttempts=0
}
function Update-HubGameFocus($packet) {
    if (!$hubState.focusUntil -or [DateTime]::UtcNow -ge $hubState.focusUntil -or !$packet.gameWindow) {return}
    $handle=[IntPtr]([long]$packet.gameWindow[0])
    [uint32]$owner=0
    [void][HardlineHub.GameWindow]::GetWindowThreadProcessId($handle,[ref]$owner)
    if (!$owner -or $owner -ne $packet.gameWindow[1]) {return}
    $hubState.focusAttempts++
    if ([HardlineHub.GameWindow]::IsIconic($handle)) {
        [void][HardlineHub.GameWindow]::ShowWindowAsync($handle,9)
    }
    if ([HardlineHub.GameWindow]::GetForegroundWindow() -eq $handle -or
        [HardlineHub.GameWindow]::SetForegroundWindow($handle) -or $hubState.focusAttempts -ge 3) {
        $hubState.focusUntil=$null
    }
}
function Test-HubClient {
    if (Get-Process -Name bfh,bfhcte,lanbfh -ErrorAction SilentlyContinue) { return $true }
    if (!$clientDir) { return $false }
    $helper = Join-Path $clientDir 'BFUlauncher.exe'
    return [bool](Get-Process -Name BFUlauncher -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $helper })
}
function Start-HubServer {
    if ($script:sel -ne 1) { Select-Server 1 } else { Refresh-Servers }
    if ($srv[1].State -eq 'off') {
        if (Port-Open $srv[1].RconPort) { Say 'Server 1 port is occupied. Check Thugbot before trying again.'; return }
        Say 'Starting Server 1 and required services...'
        Start-Bf4 1
        $hubState.nextLookup=[datetime]::MinValue
    } elseif (Start-Backend) { Say 'Server 1 is running.' }
}
function Test-HubBackendScope {
    # The original Stop-Backend uses process names. Refuse to apply it when
    # another installation is running a service with the same executable name.
    foreach ($file in 'xampp\mysql\bin\mysqld.exe','xampp\apache\bin\httpd.exe','Redirector\gosredirector.ea.com.exe','BFH-EMU\BlazeServerH.exe') {
        $name=[IO.Path]::GetFileNameWithoutExtension($file)
        $expected=Join-Path $Portable $file
        foreach ($process in Get-Process -Name $name -ErrorAction SilentlyContinue) {
            if ($process.Path -ne $expected) { Say "Another copy of $name is running. Services were left unchanged."; return $false }
        }
    }
    return $true
}
function Invoke-HubPlay {
    if ((Test-HubClient) -or [datetime]::UtcNow -lt $hubState.playAfter) { Say 'Hardline is already running or starting.'; return }
    Start-HubServer
    if (!$win.IsVisible -or $srv[1].State -eq 'off') { return }
    Say 'Waiting for Server 1 and the local game listing...'
    $until = [datetime]::UtcNow.AddMinutes(2)
    while ($win.IsVisible -and [datetime]::UtcNow -lt $until) {
        if ($srv[1].State -eq 'off') { Say 'Server 1 stopped before it was ready. Check Thugbot.'; return }
        if ($srv[1].State -eq 'live' -and (Get-GameId $srv[1])) {
            if (!$win.IsVisible -or (Test-HubClient)) { return }
            $hubState.playAfter=[datetime]::UtcNow.AddSeconds(15)
            Join-Bf4 1
            return
        }
        Wait-Ms 2000
        if ($win.IsVisible) { Refresh-Servers }
    }
    if ($win.IsVisible) { Say 'Server 1 is still loading. Press Play when it is listed.' }
}
function Invoke-HubAction([scriptblock]$job) {
    if ($script:busy -or $hubState.busy) {return}
    $hubState.busy=$true
    try { Safe $job } finally { $hubState.busy=$false; $hubState.nextLookup=[datetime]::MinValue }
}
function Set-HubStatus($packet) {
    $s1=$srv[1]
    $up=$s1.State -eq 'live'
    $off=$s1.State -eq 'off'
    $live=$packet.live
    if (!$up -or $live.map -ne $s1.Info[5]) { $live=$null }
    if (!$up -or !$packet.online[0]) { $hubState.listed=$false; $hubState.nextLookup=[datetime]::MinValue }
    elseif (!$script:busy -and [datetime]::UtcNow -ge $hubState.nextLookup) {
        $hubState.nextLookup=[datetime]::UtcNow.AddSeconds(10)
        $hubState.listed=[bool](Get-GameId $s1)
    }
    $ready=@($packet.online[0],$packet.online[1],$packet.online[2],$packet.online[3],$up,$hubState.listed)
    $total=0
    for($i=0;$i -lt 6;$i++) {
        $ok=$ready[$i]
        if($ok){$total++}
        $color=if($ok){$hubGreen}elseif(!$off){$hubOrange}else{$hubDim}
        $hub["Light$i"].Fill=$color
        $hub["State$i"].Foreground=$color
        $hub["State$i"].Text=if ($ok) { @('Running','Running','Running','Running','Online','Listed')[$i] } elseif ($off -and $i -ge 4) { 'Offline' } elseif ($i -ge 4) { 'Waiting' } else { 'Stopped' }
    }
    $hub.SvcCount.Text="$total of 6 ready"
    $launching=$packet.launcher -and !$packet.client
    $hub.Health.Text=if ($packet.client) {'GAME OPEN'} elseif ($launching) {'LAUNCHING'} elseif ($off) {'OFFLINE'} elseif (!$up) {'STARTING'} elseif ($total -lt 6) {'CHECK SERVICES'} elseif (!$live) {'SERVER ONLINE'} else {'LIVE'}
    $hub.Led.Fill=if($launching){$hubOrange}elseif($total -eq 6){$hubGreen}elseif($off){$hubDim}else{$hubOrange}
    $hub.Health.Foreground=$hub.Led.Fill
    $hub.ServerTag.Text=if($up){
        $round=[int]$s1.Info[6]+1
        $totalRounds=[int]$s1.Info[7]
        if ($totalRounds -ge $round) {"SERVER 01   /   ROUND $round OF $totalRounds"} else {"SERVER 01   /   ROUND $round"}
    }else{'SERVER 01   /   FIRST MAP'}
    $level=$s1.PicMap
    if ($level -ne $hubState.map) {
        $hubState.map=$level
        $hub.Backdrop.Source=Get-Thumb $level
    }
    $hub.MapTitle.Text=if ($level){Map-Name $level}else{'Hardline'}
    $mode=if($up){$s1.Info[4]}else{Get-StartMode $s1}
    $hub.Mode.Text="$(Mode-Name $mode)   /   $(Ini-Get 'Difficulty' 'hard') difficulty"
    $hub.Count.Text=if($up){"$($s1.Info[2]) / $($s1.Info[3]) players"}elseif($set.BotsOn1 -eq '1'){"$(Get-StartBots 1 $mode) bots on start"}else{'Bots off'}
    $hub.StartStop.Content=if ($off){'Start server'}else{'Stop server'}
    $running=@($packet.online[0..3] | Where-Object {$_}).Count
    $hub.Backend.Content=if ($running -lt 4){'Start services'}elseif($off){'Stop services'}else{'Stop all'}
    $enabled=!$script:busy -and !$hubState.busy
    $hub.Restart.IsEnabled=$enabled -and !$off
    $hub.Play.IsEnabled=$enabled -and !$packet.client -and !$launching -and [DateTime]::UtcNow -ge $hubState.playAfter
    $hub.StartStop.IsEnabled=$enabled
    $hub.Backend.IsEnabled=$enabled
    $hub.Consoles.Content=if ($packet.show) {'Hide windows'}else{"Show windows ($($packet.hidden))"}
    Update-HubGlyphs
    $hub.Consoles.ToolTip='Restore or tuck away the dedicated BF-Portable windows managed by this app.'
    $perf=if ($live) {$packet.perf}
    # The log spans restarts. Discard old samples even when a new match
    # starts writing to the same file before its first minute has elapsed.
    if ($perf) {
        $sampleAt=[datetime]::Today.Add([timespan]::Parse($perf.time))
        if ($sampleAt -gt [datetime]::Now) { $sampleAt=$sampleAt.AddDays(-1) }
        if ($hubState.process -ne $s1.Pid) {
            $hubState.startTime=(Get-Process -Id $s1.Pid -ErrorAction SilentlyContinue).StartTime
            $hubState.process=$s1.Pid
        }
        if ($sampleAt -lt $hubState.startTime -or ([datetime]::Now-$sampleAt).TotalSeconds -gt 90) { $perf=$null }
    }
    $hub.Sample.Text=if ($perf) {"Last minute sample   /   $($perf.time)"}elseif($live){'Waiting for minute sample'}else{'No live sample'}
    $hub.Bots.Text=if ($live) {"$($live.bots)"}else{'--'}
    $hub.Tick.Text=if ($perf) {"$($perf.hz)"}else{'--'}
    $hub.Frame.Text=if ($perf) {'{0:F2} ms' -f $perf.cost}else{'--'}
    $hub.Queue.Text=if ($null -ne $live.queued) {"$($live.queued)"}else{'--'}
    $hub.VehicleCount.Text=if ($live) {"$($live.vehicles) in vehicles"}else{''}
    for($i=0;$i -lt 4;$i++){
        $num=if ($live) {[int]$live.styles[$i]}else{0}
        $hub.Bars.ColumnDefinitions[$i].Width=[Windows.GridLength]::new($num,[Windows.GridUnitType]::Star)
        $hub["Style$i"].Text=@('Assault','Cautious','Mobile','Support')[$i]+'  '+$(if ($live){"$num"}else{'--'})
    }
    $hub.Core.Text=if (!$live){'Waiting for bot telemetry'}elseif ($packet.matching){'Loaded build matches launcher'}else{'Loaded build differs from launcher'}
    $hub.Core.Foreground=if (!$live){$hubDim}elseif($packet.matching){$hubGreen}else{$hubOrange}
    $hub.Load.Text=if ($live.pressure){'Reducing AI work'}elseif($perf){'Peak {0:0.#} ms    /    Load shedding {1:0.#}%' -f $perf.worst,$perf.shed}else{''}
    $issue=if ($launching){'BFUlauncher is starting Hardline. Waiting for the game process.'}elseif ($off){'Press Play to start the services, launch Server 1 and join.'}elseif(!$up){'Waiting for Server 1 to respond to RCON.'}elseif($total -lt 6){'Waiting for local services and game registration.'}elseif(!$live){'Server 1 is online. Waiting for a fresh bot snapshot.'}elseif(!$packet.matching){'Restart Server 1 to load the launcher build.'}elseif($packet.client){'Hardline is open. You can minimize this window.'}else{'Server 1 is ready. Press Play to join with your saved profile.'}
    if (!$hubState.info -or $hubState.prior -ne $issue) {
        $hubState.prior=$issue
        $hubState.info=$issue
    }
}

function Initialize-HubView {
    $area=[Windows.SystemParameters]::WorkArea
    $win.Title='Hardline Hub'
    $win.MinWidth=[math]::Min(760,$area.Width)
    $win.MinHeight=[math]::Min(555,$area.Height)
    $win.Width=[math]::Min(1020,$area.Width)
    $win.Height=[math]::Min(720,$area.Height)
    $win.Left=$area.Left+($area.Width-$win.Width)/2
    $win.Top=$area.Top+($area.Height-$win.Height)/2
    if ($TestHub) { $win.ShowInTaskbar=$false; $win.Left=-25000 }
    try {
        $ico=[Drawing.Icon]::ExtractAssociatedIcon((Join-Path $hubDir 'HardlineHub.exe'))
        $win.Icon=[Windows.Interop.Imaging]::CreateBitmapSourceFromHIcon($ico.Handle,[Windows.Int32Rect]::Empty,[Windows.Media.Imaging.BitmapSizeOptions]::FromEmptyOptions())
        $ico.Dispose()
    } catch {}
    $win.Content=$null
    $win.Content=$hubView
    Initialize-HubTools
    Initialize-HubGlyphs
    $win.Add_SizeChanged({
        $hub.LoginState.MaxWidth=[Math]::Max(0.0,[Math]::Min(220.0,$win.ActualWidth-780.0))
    })
    Set-HubPage 'Home'
    $hub.MapChoice.IsEnabled=$hub.NextMap.IsEnabled=$false
    $hub.NextMap.Add_Click({Invoke-HubAction { Invoke-HubNextMap }})
    $hub.Home.Add_Click({if (!$script:busy) {Set-HubPage 'Home'}})
    $hub.Tools.Add_Click({Invoke-HubAction {Set-HubPage 'Tools'}})
    $hub.MapView.Add_Click({Invoke-HubAction {Set-HubPage 'MapView'}})
    $hub.Play.Add_Click({Invoke-HubAction { Invoke-HubPlay }})
    $hub.StartStop.Add_Click({Invoke-HubAction {
        if ($srv[1].State -eq 'off') { Start-HubServer }
        elseif (Confirm-HubAction 'Stop Server 1 and disconnect its players?') {Stop-Bf4 1}
    }})
    $hub.Restart.Add_Click({Invoke-HubAction {
        if (Confirm-HubAction 'Restart Server 1 with the saved settings? This ends the current match.') {
            Stop-Bf4 1
            Wait-Ms 2000
            if ($win.IsVisible) { Start-HubServer }
        }
    }})
    $hub.Backend.Add_Click({Invoke-HubAction {
        if (!(Test-HubBackendScope)) {return}
        if ($hub.Backend.Content -eq 'Start services') {
            if (Start-Backend) { Say 'All four backend services are running.' }
        } elseif (Confirm-HubAction 'Stop Server 1 and its local backend? Other running Hardline servers will keep the backend online.') {
            if ($srv[1].State -ne 'off') { Stop-Bf4 1 }
            Stop-Backend
        }
    }})
    $hub.Consoles.Add_Click({
        $evt=[Threading.EventWaitHandle]::OpenExisting('Local\HardlineHub.BFH.Toggle')
        try { [void]$evt.Set() } finally { $evt.Dispose() }
    })
    $win.Add_Closed({
        $hubState.closed=$true
        $hubTimer.Stop()
        $hubPipe.Dispose()
    })
    $hubState.ready=$true
}
function Save-HubPreview([string]$name='preview') {
    $win.UpdateLayout()
    $shot = [Windows.Media.Imaging.RenderTargetBitmap]::new([int]$hubView.ActualWidth,[int]$hubView.ActualHeight,96,96,[Windows.Media.PixelFormats]::Pbgra32)
    $shot.Render($hubView)
    $encoder = New-Object Windows.Media.Imaging.PngBitmapEncoder
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($shot))
    $stream=[IO.File]::Create("$hubDir\$name.png")
    try { $encoder.Save($stream) } finally { $stream.Dispose() }
}
function Receive-Hub {
    if (!$hubState.ready -or $hubState.reading) {return}
    $hubState.reading=$true
    $ErrorActionPreference='Stop'
    try {
        if ($script:hubRead.IsCompleted) {
            $line=$script:hubRead.GetAwaiter().GetResult()
            if (!$line) { $hubState.disconnected=$true; $hubTimer.Stop(); $win.Close(); return }
            $script:hubRead=$hubPipe.ReadLineAsync()
            $hubState.packet=$line | ConvertFrom-Json
            if ($hubState.packet.activate) {
                $hubState.focusUntil=$null
                if ($win.WindowState -eq 'Minimized') { $win.WindowState='Normal' }
                [void]$win.Activate()
            }
            $glTimer.Stop(); $polTimer.Stop()
            if (!$hubState.packet.online[1]) { $hubState.auth='' }
            Update-HubGameFocus $hubState.packet
            Set-HubStatus $hubState.packet
            if ($hubState.page -eq 'Home') { Update-HubRotation }
        }
        Set-HubLoginState
        if ($hubState.page -eq 'Tools') { Update-HubTools }
        $msg=$logLines | Select-Object -Last 1
        if ($msg -and $msg -ne $hubState.last) {
            $hubState.last=$msg
            if ($msg -notmatch 'Ready. START BACKEND') { $hubState.until=[datetime]::UtcNow.AddSeconds(12) }
        }
        $hub.Notice.Text=if ($script:busy -or $hubState.until -gt [datetime]::UtcNow) { $msg } else { $hubState.info }
        $hub.Notice.ToolTip=$hub.Notice.Text
        $tools.StatusMessage.Text=$hub.Notice.Text
        $tools.StatusMessage.ToolTip=$ui.Log.Text
        if ($TestHub -and $hubState.packet -and !$script:busy) {
            switch ($hubState.testPhase) {
                0 {
                    if (!(Test-HubBackendScope)) {throw 'Service paths mismatch'}
                    $sample = [guid]::NewGuid().ToString()
                    $encoded = Protect-Pass $sample
                    if (!$encoded -or (Unprotect-Pass $encoded) -cne $sample) { throw 'Profile encryption test failed' }
                    if ($set.ProfileUser -and ![bool](Unprotect-Pass $set.ProfilePass)) { throw 'Saved profile unavailable in the Hub process' }
                    if ($env:HARDLINE_HUB_VERIFY_LOGIN -eq '1') {
                        if ((Test-HubClient) -or !$set.ProfileUser -or !$hubState.packet.online[1]) {throw 'Login check skipped: client active, no profile, or web service offline'}
                        $hubState.loginVerified = [bool](& {
                            $loginResult = Get-Login
                            return ($loginResult.Count -eq 2 -and $loginResult[0] -and $loginResult[1])
                        })
                        if (!$hubState.loginVerified) {throw 'Local profile authentication failed'}
                    }
                    $hubState.testPhase=1
                }
                1 {
                    if ($srv[1].State -eq 'live' -and (!$hub.NextMap.IsEnabled -or $hub.MapChoice.SelectedIndex -lt 0)) {throw 'Live map picker unavailable'}
                    $hubState.options=$hub.MapChoice.Items.Count
                    $hubState.chosen=$hub.MapChoice.SelectedItem
                    if ($hubState.loginVerified -and $hubState.auth -ne 'ok') {throw 'Login indicator did not update'}
                    Save-HubPreview
                    Set-HubPage 'Tools'
                    $hubState.testPhase=2
                }
                2 {
                    if (!$ui.PageServers.IsVisible -or $hub.Original.ActualHeight -lt 100) {throw 'Thugbot view unavailable'}
                    Save-HubPreview 'preview-tools'
                    Set-HubPane 'Bots'
                    $hubState.testPhase=5
                }
                5 {
                    if (!$ui.BtnDiff.IsVisible) {throw 'Bot settings unavailable'}
                    Save-HubPreview 'preview-bots'
                    Set-HubPane 'Profile'
                    $hubState.testPhase=6
                }
                6 {
                    if (!$ui.TxtProfUser.IsVisible -or !$ui.BtnProfSave.IsVisible) {throw 'Profile unavailable'}
                    Set-HubPane 'More'
                    $hubState.testPhase=7
                }
                7 {
                    Save-HubPreview 'preview-more'
                    Set-HubPane 'Match'
                    Set-HubPage 'MapView'
                    $hubState.testPhase=4
                }
                4 {
                    if (!$script:wv -or !$script:wv.IsVisible) {throw 'Map view unavailable'}
                    if (!$script:wv.CoreWebView2 -or !$script:wv.CoreWebView2.DocumentTitle) {return}
                    $hubState.mapTitle = $script:wv.CoreWebView2.DocumentTitle
                    Set-HubPage 'Home'
                    $hubState.testPhase=3
                }
                3 {
                    if (!$hub.Play.IsVisible -or !$hub.Overview.IsVisible) {throw 'Dashboard unavailable'}
                    @("State $($hub.Health.Text)","Ready $($hub.SvcCount.Text)","Map $($hub.MapTitle.Text)","Bots $($hub.Bots.Text)","Time $($hub.Frame.Text)","WebView $($hubState.mapTitle)",'Thugbot tab and dashboard OK') | Set-Content "$hubDir\test-result.txt"
                    $hubTimer.Stop()
                    Add-Content "$hubDir\test-result.txt" 'Profile encryption round trip OK'
                    Add-Content "$hubDir\test-result.txt" "Rotation entries $($hubState.options), selection $($hubState.chosen)"
                    if ($hubState.loginVerified) { Add-Content "$hubDir\test-result.txt" 'Saved profile accepted by the local server' }
                    . "$hubDir\CheckRotation.ps1"
                    Test-HubRotation
                    Add-Content "$hubDir\test-result.txt" "Simulated $($hubState.testCount) entries, manual selection, cancellation, changed list, rejection and switch passed"
                    $win.Close()
                }
            }
        }
    } catch {
        $hub.Notice.Text="Monitor error at line $($_.InvocationInfo.ScriptLineNumber) - $($_.Exception.Message)"
        if ($TestHub) { [Console]::Error.WriteLine($hub.Notice.Text); $hubTimer.Stop();$win.Close() }
    } finally { $hubState.reading=$false }
}
$hubTimer.Add_Tick({Receive-Hub})
$hubOnLoad=[Windows.RoutedEventHandler]{
    param($sender,$eventArgs)
    if ($sender -ne $win -or $hubState.ready) {return}
    try {
        $ErrorActionPreference='Stop'
        Initialize-HubView
        $hubTimer.Start()
    } catch {
        [Console]::Error.WriteLine($_.Exception.Message)
        if ($TestHub) { [Console]::Error.WriteLine($_.ScriptStackTrace) }
        if (!$TestHub){ [void][Windows.MessageBox]::Show($_.Exception.Message,'Hardline Hub') }
        $win.Close()
    }
}
[Windows.EventManager]::RegisterClassHandler([Windows.Window],[Windows.FrameworkElement]::LoadedEvent,$hubOnLoad)
. $hubLauncher
# Run after ShowDialog unwinds so a pending Play or Restart cannot race cleanup.
if ($hubState.disconnected) { exit 1 }
if (!$TestHub -and $hubState.ready -and $hubState.closed) {
    Stop-HubSession
}
if (!$hubState.ready -or ($TestHub -and $hubState.testPhase -ne 3)) {exit 1}
