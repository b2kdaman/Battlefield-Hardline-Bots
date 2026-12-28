function Set-HubPane($name) {
    foreach ($tab in 'Match','Bots','Profile','More') {
        $tools["Pane$tab"].Background=if ($tab -eq $name) {'#303B47'} else {'Transparent'}
        $tools["Pane$tab"].Foreground=if ($tab -eq $name) {'#FFFFFF'} else {'#A9B6C2'}
        $tools["$($tab)Pane"].Visibility=if ($tab -eq $name) {'Visible'}else{'Collapsed'}
    }
    $tools.SettingsScroll.ScrollToTop()
}
function Set-HubLoginState {
    $name=$set.ProfileUser
    if (!$name) { $hubState.auth=''; $hubState.user='' }
    $verified=$hubState.user -eq $name -and $hubState.auth -eq 'ok'
    $failed=$hubState.auth -eq 'failed'
    if ($failed) {
        $status='Sign-in failed'; $detail='Sign-in failed. Check the local web server and your profile.'
        $color=$hubOrange
    } elseif (!$name) {
        $status='Sign in';$detail='No local profile saved.';$color=$hubDim
    } elseif (!$set.ProfilePass) {
        $status='Password required';$detail='Enter your password to finish saving this profile.';$color=$hubOrange
    } elseif ($verified) {
        $status="Signed in  /  $name"; $detail="Signed in as $name at $($hubState.authTime)."; $color=$hubGreen
    } else {
        $status="Saved  /  $name"; $detail="Profile saved for $name. Press Play or sign in here to verify it."; $color='#BDD0E1'
    }
    $hub.LoginState.Text=$status
    $hub.LoginState.Foreground=$color
    $tools.ProfileInfo.Text=$detail
    $tools.ProfileInfo.Foreground=$color
    $hub.Account.ToolTip=$detail
}
function Set-HubButtonLabel($key,$text) {
    if ($ui[$key].Content -cne $text) { $ui[$key].Content=$text }
}
function Update-HubTools {
    $s=$srv[$script:sel]
    $tools.RotationTitle.Text="Rotation  /  Server $script:sel"
    $tools.LengthLabel.Text="$($ui.LstRot.Items.Count) maps"
    $tools.Details.Text="$($s.Name)   /   $($s.GamePort)   /   RCON $($s.RconPort)"
    foreach ($j in 1..4) {
        $item=$srv[$j]
        $on=$item.State -eq 'live'
        $ui["Card$j"].BorderBrush=if($script:sel -eq $j){'#FF994C'}else{'#35404A'}
        $ui["CardState$j"].Foreground=if($on){$hubGreen}elseif($item.State -eq 'starting'){$hubOrange}else{$hubDim}
        $tools["Map$j"].Text=if($item.PicMap){Map-Name $item.PicMap}else{'No map selected'}
        $tools["Players$j"].Text=if($on){"$($item.Info[2]) / $($item.Info[3]) players"}elseif($item.State -eq 'starting'){'Loading...'}else{$ui["CardPlayers$j"].Text}
    }
    Set-HubButtonLabel BtnPlay $(if($s.State -eq 'live'){'Play selected'}else{'Start on selected'})
    Set-HubButtonLabel BtnRestart 'Restart server'
    Set-HubButtonLabel BtnBotsOn $(if($set["BotsOn$script:sel"] -eq '1'){'Bots on'}else{'Bots off'})
    foreach ($entry in $script:shortLabels.GetEnumerator()) {
        $ctrl=$ui[$entry.Key]
        $content=[string]$ctrl.Content
        if ($content.Contains(':')) {
            $new=$entry.Value+' '+($content.Split(':')[-1].Trim().ToLowerInvariant())
            Set-HubButtonLabel $entry.Key $new
        }
    }
    for ($j=0;$j -lt $ui.LstRot.Items.Count;$j++) {
        $row=$script:shownRows[$j]
        if (!$row) {continue}
        $panel=$ui.LstRot.Items[$j]
        $panel.Children[0].Width=56
        $panel.Children[0].BorderThickness=0
        $name=Map-Name $row[0]
        $mode=Mode-Name $row[1]
        $current=$s.State -eq 'live' -and $s.Info[5] -eq $row[0] -and $s.Info[4] -eq $row[1]
        $line=$panel.Children[1]
        $line.Text=('{0:00}   {1}' -f ($j+1),$name)+[Environment]::NewLine+$mode
        $line.FontSize=12
        $line.FontFamily='Segoe UI'
        $line.Foreground=if($current){$hubGreen}else{'#D5DFE9'}
    }
}
function Initialize-HubTools {
    $script:toolRoot=[Windows.Markup.XamlReader]::Parse([IO.File]::ReadAllText("$hubDir\Tools.xaml"))
    $script:tools=@{}
    $hub.Original.Child=$toolRoot
    $ui.PageServers=$toolRoot.FindName('ServerTools')
    $ui.PageMaps=$toolRoot.FindName('MapTools')
    $script:shortLabels=@{BtnDiff='Difficulty';BtnVeh='Vehicles';BtnBotChat='Bot chat';BtnAimLearn='Aim learning';BtnAimMax='Learn limit';BtnBanter='Banter';BtnVehDmg='Damage'}
    $labels=@{
        BtnStart='Start server';BtnStop='Stop server';BtnRound='Restart round';BtnNext='Next map';BtnUp='Up';BtnDown='Down'
        BtnRowMode='Change mode';BtnRemove='Remove';BtnAdd='Add maps';BtnAllMode='Set mode';BtnFill='Fill list'
        BtnProfSave='Sign in and save';BtnBackStart='Start services';BtnBackStop='Stop services';Btn3D='3D map'
        BtnGitHub='GitHub';BtnLearned='Learned map';BtnClassic='Classic panel';BtnCheckUpd='Check updates';BtnUpdate='Update'
        BtnShow3D='3D map and route editor';BtnMapReload='Reload';BtnMapBrowser='Browser'
    }
    $ui.BtnAllMode.ToolTip='Apply this mode to the whole rotation.'
    $ui.BtnAdd.ToolTip='Add selected maps in this mode. Use Ctrl or Shift to select several.'
    $ui.BtnFill.ToolTip='Replace the rotation with all maps for this mode.'
    foreach ($match in [regex]::Matches([IO.File]::ReadAllText("$hubDir\Tools.xaml"),'x:Name="(\w+)"')) {
        $id=$match.Groups[1].Value
        $slot=$toolRoot.FindName($id)
        if (!$id.StartsWith('Slot_')) { $tools[$id]=$slot; continue }
        $key=$id.Substring(5)
        $control=$ui[$key]
        if (!$control) {throw "Thugbot control unavailable - $key"}
        if ($control.Parent -is [Windows.Controls.Decorator]) { $control.Parent.Child=$null }
        elseif ($control.Parent -is [Windows.Controls.Panel]) { $control.Parent.Children.Remove($control) }
        elseif ($control.Parent) {throw "Unexpected parent for $key"}
        $control.Margin=0
        $control.Width=[double]::NaN
        $control.Height=[double]::NaN
        if ($control -is [Windows.Controls.Button]) {
            $control.Style=$hubView.FindResource('Action')
            $control.FontFamily='Segoe UI'; $control.FontSize=12.5
            $control.Padding='3,5';$control.Margin='0,0,6,6';$control.Height=33
            $control.HorizontalAlignment='Stretch'
            if ($labels.ContainsKey($key)) { $control.Content=$labels[$key] }
            if ($key -match '^Card\d$') {
                $control.Content=$null
                $control.Margin=0; $control.Height=[double]::NaN
                $control.Background='#1B222A'
            } elseif ($key -match '^CardJoin') {
                $control.Content='Join'; $control.Height=26; $control.Padding=0
                $control.Background='#FF994C';$control.Foreground='#20160F'
            } elseif($key -in 'BtnPlay','BtnProfSave','BtnAdd','BtnShow3D') {
                $control.Background='#FF994C'; $control.Foreground='#21150B';$control.BorderBrush='#FFB06B'
            }
        } elseif ($control -is [Windows.Controls.ComboBox]) {
            $control.Style=$hubView.FindResource('Picker')
            $control.ClearValue([Windows.Controls.Control]::ForegroundProperty)
            $control.FontSize=12.5
        } elseif ($control -is [Windows.Controls.ListBox]) {
            $control.ItemContainerStyle=$toolRoot.FindResource('FlatList')
            $control.Background='#12171D';$control.BorderBrush='#2D3741'; $control.FontSize=13
        } elseif ($key -in 'TxtProfUser','TxtProfPass') {
            $control.Background='#10161D';$control.BorderBrush='#465463';$control.CaretBrush='White'
            $control.Margin='0,4,0,10';$control.Padding='8,6';$control.Height=34
        } elseif ($control -is [Windows.Controls.CheckBox]) {
            $control.FontSize=13; $control.Foreground='#DAE4ED';$control.Margin='0,4,0,8'
        } elseif ($key -match '^CardState') {
            $control.FontSize=12
        } elseif ($key -in 'TxtBots','TxtTix') {
            $control.FontFamily='Bahnschrift';$control.FontSize=18;$control.Margin='0,0,6,5'
        } elseif ($control -is [Windows.Controls.TextBlock]) {
            $control.FontFamily='Segoe UI'
            $control.Foreground='#AFBFCE';$control.FontSize=12;$control.Margin='0,3,0,7'
        }
        $slot.Child=$control
    }
    $tools.MapCount.Text="$($ui.LstMaps.Items.Count) maps"
    foreach ($p in $ui.LstMaps.Items) { $p.Children[0].BorderThickness=0; $p.Children[1].FontFamily='Segoe UI' }
    foreach ($tab in 'Match','Bots','Profile','More') {
        $tools["Pane$tab"].Tag=$tab
        $tools["Pane$tab"].Add_Click({ Set-HubPane $this.Tag })
    }
    Set-HubPane 'Match'
    # Observe the launcher's real authentication result, without retaining
    # the password, response, or auth code in dashboard state.
    $script:profileApi=(Get-Command Invoke-ProfileLogin -CommandType Function).ScriptBlock
    function script:Invoke-ProfileLogin([string]$u,[string]$p) {
        $result = if ($u -and $p) { & $script:profileApi $u $p } else { @('','','No saved password. Enter it in the Profile tab.') }
        $hubState.auth=if ($result[0]) {'ok'}else{'failed'}
        $hubState.authTime=Get-Date -Format HH:mm
        $hubState.user=$u
        return $result
    }
    $hub.Account.Add_Click({if (!$script:busy) {Set-HubPage 'Tools';Set-HubPane 'Profile'}})
    Set-HubLoginState
}
