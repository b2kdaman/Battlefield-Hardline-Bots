# Hand-drawn vector paths in a 24-unit grid. Content stays a string so Thugbot's
# dynamic button labels, access keys, automation names and Tag values still work.
$hubGlyphPaths = @{
    dashboard='M3 3H10V10H3Z M14 3H21V10H14Z M3 14H10V21H3Z M14 14H21V21H14Z'
    bot='M12 3V7 M10 3H14 M5 7H19Q21 7 21 9V18Q21 20 19 20H5Q3 20 3 18V9Q3 7 5 7Z M8 12V14 M16 12V14 M10 17H14'
    cube='M12 2L21 7V17L12 22L3 17V7Z M3 7L12 12L21 7 M12 12V22 M7.5 4.5L16.5 9.5'
    pulse='M2 12H7L10 4L14 20L17 12H22'
    server='M3 4H21V10H3Z M3 14H21V20H3Z M7 7H8 M7 17H8'
    power='M12 2V12 M6 5A9 9 0 1 0 18 5'
    stop='M5 5H19V19H5Z'
    reload='M3 5V11H9 M3 11A9 9 0 1 1 5 18'
    windows='M3 7H17V21H3Z M7 3H21V17 M3 11H17'
    hide='M3 3L21 21 M10 5H21V16 M4 7H3V19H16'
    sliders='M3 6H7M11 6H21 M3 12H14M18 12H21 M3 18H6M10 18H21 M7 4H11V8H7Z M14 10H18V14H14Z M6 16H10V20H6Z'
    user='M8 7A4 4 0 1 0 16 7A4 4 0 1 0 8 7 M4 21C4 12 20 12 20 21'
    more='M2 12A1.6 1.6 0 1 0 5.2 12A1.6 1.6 0 1 0 2 12 M10.4 12A1.6 1.6 0 1 0 13.6 12A1.6 1.6 0 1 0 10.4 12 M18.8 12A1.6 1.6 0 1 0 22 12A1.6 1.6 0 1 0 18.8 12'
    next='M4 4L15 12L4 20Z M19 4V20'
    play='M6 4L19 12L6 20Z'
    car='M3 12L6 5H18L21 12V18H3Z M3 12H21 M7 15H8 M16 15H17 M5 18V20 M19 18V20'
    cycle='M3 10V9Q3 6 6 6H20 M16 2L20 6L16 10 M21 14V15Q21 18 18 18H4 M8 14L4 18L8 22'
    map='M2 6L9 3L15 6L22 3V18L15 21L9 18L2 21Z M9 3V18 M15 6V21'
    up='M12 21V3 M5 10L12 3L19 10'
    down='M12 3V21 M5 14L12 21L19 14'
    remove='M3 6H21 M9 6V3H15V6 M6 6L7 21H17L18 6 M10 10V17 M14 10V17'
    add='M12 4V20 M4 12H20'
    list='M4 5H5 M9 5H21 M4 12H5 M9 12H21 M4 19H5 M9 19H21'
    flag='M5 22V3 M5 4C10 0 14 8 20 4V15C14 19 10 11 5 15'
    target='M3 12A9 9 0 1 0 21 12 A9 9 0 1 0 3 12 M12 1V6 M12 18V23 M1 12H6 M18 12H23 M11 12H13'
    chat='M3 4H21V17H10L5 21V17H3Z M7 9H17 M7 12H13'
    banter='M5 5H21V15H18V19L13 15H8 M2 9V19H7L10 22V19H12'
    trend='M3 19L10 12L14 15L21 5 M14 5H21V12'
    bars='M4 20V16H7V20Z M11 20V10H14V20Z M18 20V4H21V20Z'
    shield='M12 2L20 5V11Q20 17 12 22Q4 17 4 11V5Z M9 12H15'
    login='M13 3H21V21H13 M3 12H16 M11 7L16 12L11 17'
    external='M13 3H21V11 M21 3L10 14 M9 5H4V20H19V15'
    download='M12 3V15 M7 10L12 15L17 10 M3 16V21H21V16'
    search='M3 10A7 7 0 1 0 17 10A7 7 0 1 0 3 10 M15 15L21 21'
}
$hubGlyphTemplates=@{}
function Set-HubGlyph($button,[string]$key,[int]$size=15,[int]$gap=6) {
    $cacheKey="$key/$size/$gap"
    if (!$hubGlyphTemplates.ContainsKey($cacheKey)) {
        if (!$hubGlyphPaths.ContainsKey($key)) {throw "Unknown icon $key"}
        $xml=@"
<DataTemplate xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <StackPanel Orientation="Horizontal">
  <Viewbox Width="$size" Height="$size" Margin="0,0,$gap,0" VerticalAlignment="Center">
   <Canvas Width="24" Height="24">
    <Path Stroke="{Binding Foreground, RelativeSource={RelativeSource AncestorType={x:Type Button}}}" Data="$($hubGlyphPaths[$key])" StrokeThickness="2" StrokeStartLineCap="Round" StrokeEndLineCap="Round" StrokeLineJoin="Round"/>
   </Canvas>
  </Viewbox>
  <TextBlock Text="{Binding}" VerticalAlignment="Center"/>
 </StackPanel>
</DataTemplate>
"@
        $hubGlyphTemplates[$cacheKey]=[Windows.Markup.XamlReader]::Parse($xml)
    }
    if ($button.ContentTemplate -ne $hubGlyphTemplates[$cacheKey]) {
        $button.ContentTemplate=$hubGlyphTemplates[$cacheKey]
    }
}
function Initialize-HubGlyphs {
    Set-HubGlyph $hub.Home dashboard 17 8
    Set-HubGlyph $hub.Tools bot 18 8
    Set-HubGlyph $hub.MapView cube 18 8
    Set-HubGlyph $hub.Restart reload 16
    $tabs=@{PaneMatch='sliders'; PaneBots='bot'; PaneProfile='user'; PaneMore='more'}
    foreach ($entry in $tabs.GetEnumerator()) {
        Set-HubGlyph $tools[$entry.Key] $entry.Value 14 4
    }
    $actions=@{
        BtnStart='power'; BtnStop='stop'; BtnRestart='reload'; BtnRound='cycle'; BtnNext='next'; BtnVeh='car'
        BtnPlay='play'; BtnUp='up'; BtnDown='down'; BtnRemove='remove'; BtnRowMode='flag'; BtnAdd='add'
        BtnFill='list'; BtnAllMode='flag'; BtnProfSave='login'; BtnBotsOn='bot'; BtnDiff='bars'; BtnAimLearn='target'
        BtnAimMax='trend'; BtnVehDmg='shield'; BtnBotChat='chat'; BtnBanter='banter'; BtnMapBrowser='external'
        BtnBackStart='power'; BtnBackStop='stop'; Btn3D='cube'; BtnLearned='map'; BtnClassic='windows'
        BtnGitHub='external'; BtnCheckUpd='search'; BtnUpdate='download'; BtnShow3D='cube'; BtnMapReload='reload'
    }
    foreach ($entry in $actions.GetEnumerator()) {
        Set-HubGlyph $ui[$entry.Key] $entry.Value 14 5
    }
    foreach ($i in 1..4) { Set-HubGlyph $ui["CardJoin$i"] login 13 4 }
    foreach ($pair in @(@('MatchIcon','pulse'),@('ServicesIcon','server'),@('RotationIcon','cycle'),@('LibraryIcon','map'))) {
        $icon=if($hub.ContainsKey($pair[0])){$hub[$pair[0]]}else{$tools[$pair[0]]}
        $icon.Data=[Windows.Media.Geometry]::Parse($hubGlyphPaths[$pair[1]])
    }
}
function Update-HubGlyphs {
    Set-HubGlyph $hub.StartStop $(if ($hub.StartStop.Content -eq 'Start server'){'power'}else{'stop'}) 16
    Set-HubGlyph $hub.Backend $(if ($hub.Backend.Content -eq 'Start services'){'power'}else{'stop'}) 15
    Set-HubGlyph $hub.Consoles $(if ($hubState.packet.show){'hide'}else{'windows'}) 14 4
}
