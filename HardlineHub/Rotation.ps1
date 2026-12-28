# Read Server 1 independently from the server selected on the Thugbot tab.
function Get-HubRotation($instance) {
    $reply=Invoke-Rcon $instance @(@('mapList.list'),@('mapList.getMapIndices'))
    if (!$reply -or $reply[0][0] -ne 'OK') {throw 'Server 1 did not return a map list.'}
    $rows=ConvertFrom-HardlineRotation $reply[0]
    if (!$rows.Count) {throw 'No maps in the rotation. Add a map on the Thugbot tab.'}
    $next=-1
    if ($reply[1][0] -eq 'OK' -and $reply[1][2] -match '^\d+$') { $next=[int]$reply[1][2] }
    if ($next -lt 0 -or $next -ge $rows.Count) {
        $next=0
        for ($i=0;$i -lt $rows.Count;$i++) {
            if ($rows[$i][0] -eq $instance.Info[5] -and $rows[$i][1] -eq $instance.Info[4]) {
                $next=($i+1)%$rows.Count; break
            }
        }
    }
    return @{rows=$rows;key=(Get-RotationKey $rows);next=$next;current="$($instance.Pid)|$($instance.Info[5])|$($instance.Info[4])|$($instance.Info[6])"}
}

function Update-HubRotation {
    if ($hub.MapChoice.IsDropDownOpen -or $script:busy) {return}
    $instance=$srv[1]
    if ($instance.State -ne 'live') {
        $hubState.rotation=$null
        $hubState.refreshMaps=[datetime]::MinValue
        $hub.MapChoice.Items.Clear()
        [void]$hub.MapChoice.Items.Add('Available when Server 1 is live')
        $hub.MapChoice.SelectedIndex=0
        $hub.MapChoice.IsEnabled=$hub.NextMap.IsEnabled=$false
        return
    }
    if ($hubState.refreshMaps -gt [datetime]::UtcNow) {return}
    $hubState.refreshMaps=[datetime]::UtcNow.AddSeconds(6)
    try {
        $list=Get-HubRotation $instance
        $old=$hubState.rotation
        if (!$old -or $list.key -ne $old.key) {
            $hub.MapChoice.Items.Clear()
            for ($i=0;$i -lt $list.rows.Count;$i++) {
                $r=$list.rows[$i]
                [void]$hub.MapChoice.Items.Add(('{0:00}   {1}  /  {2}' -f ($i+1),(Map-Name $r[0]),(Mode-Name $r[1])))
            }
        }
        if (!$old -or $list.key -ne $old.key -or $old.current -ne $list.current -or
            ($old.next -ne $list.next -and $hub.MapChoice.SelectedIndex -eq $old.next)) {
            $hub.MapChoice.SelectedIndex=$list.next
        }
        $hubState.rotation=$list
        $hub.MapChoice.IsEnabled=$hub.NextMap.IsEnabled=$true
    } catch {
        $hubState.rotation=$null
        $hub.MapChoice.Items.Clear()
        [void]$hub.MapChoice.Items.Add('Rotation unavailable')
        $hub.MapChoice.SelectedIndex=0
        $hub.MapChoice.IsEnabled=$hub.NextMap.IsEnabled=$false
    }
}
function Invoke-HubNextMap {
    $i=$hub.MapChoice.SelectedIndex
    $shown=$hubState.rotation
    if (!$shown -or $i -lt 0 -or $i -ge $shown.rows.Count) {return}
    $r=$shown.rows[$i]
    $label="$(Map-Name $r[0]) / $(Mode-Name $r[1])"
    if (!(Confirm-HubAction "End this round and switch Server 1 to $label now?")) {return}
    Refresh-Servers
    $s1=$srv[1]
    $hubState.refreshMaps=[datetime]::MinValue
    if ($s1.State -ne 'live') {Say 'Server 1 is no longer live.'; return}
    $current=Get-HubRotation $s1
    if ($current.key -ne $shown.key -or $shown.current -ne $current.current) {
        Say 'The match or rotation changed. Choose the map again.'; return
    }
    if (!(Rcon-Do $s1 @(, @('mapList.setNextMapIndex', "$i")) "Queued $label")) {return}
    $hub.NextMap.IsEnabled=$false
    $hub.MapChoice.IsEnabled=$false
    if (Rcon-Do $s1 @(, @('mapList.runNextRound')) "Switching to $label") {
        $hubState.rotation=$null
        $hubState.refreshMaps=[datetime]::UtcNow.AddSeconds(5)
    } else {
        Say "Queued $label. The server did not confirm the round change."
    }
}
