# Run inside --check only. Dispatch to local fakes, never a listening RCON port.
function Test-HubRotation {
    $rows=Read-Rows $srv[1]
    if ($rows.Count -lt 3) { $rows=@(@('mp_bank','TurfWarLarge0',1),@('mp_hills','Heist0',1),@('mp_bank','Heist0',1)) }
    $srv=@{1=@{State='live';Pid=0;RconPort=0;Info=@('OK','Test',63,64,$rows[0][1],$rows[0][0],0,0)}}
    $fake=@{calls=@();ok=$true;confirm=$true}
    function Invoke-Rcon($instance,$requests) {
        $words=@('OK',$rows.Count,3)
        foreach ($entry in $rows) { $words+=$entry }
        return ,@($words,@('OK',0,1))
    }
    function Rcon-Do($instance,$requests,$message) {
        $fake.calls+=($requests[0] -join ' ')
        return $fake.ok
    }
    function Refresh-Servers {}
    function Confirm-HubAction($prompt) {return $fake.confirm}
    function Say($message) {}
    $hubState.refreshMaps=[datetime]::MinValue
    Update-HubRotation
    if (!$hub.NextMap.IsEnabled -or $hub.MapChoice.Items.Count -ne $rows.Count -or $hub.MapChoice.SelectedIndex -ne 1) {throw 'Next index or map count mismatch'}
    $hub.MapChoice.SelectedIndex=2
    $hubState.refreshMaps=[datetime]::MinValue
    Update-HubRotation
    if ($hub.MapChoice.SelectedIndex -ne 2) {throw 'Manual selection lost during refresh'}
    $fake.confirm=$false
    Invoke-HubNextMap
    if ($fake.calls.Count) {throw 'Cancellation did not abort'}
    $fake.confirm=$true
    $rows[2][1]='changed'
    Invoke-HubNextMap
    if ($fake.calls.Count) {throw 'Stale rotation accepted'}
    $rows[2][1]=$hubState.rotation.rows[2][1]
    $fake.ok=$false
    Invoke-HubNextMap
    if (($fake.calls -join ',') -ne 'mapList.setNextMapIndex 2') {throw 'Rejected queue was not handled'}
    $fake.ok=$true; $fake.calls=@()
    Invoke-HubNextMap
    if (($fake.calls -join ',') -ne 'mapList.setNextMapIndex 2,mapList.runNextRound') {throw 'Incorrect map switch sequence'}
    $hubState.testCount=$rows.Count
}
