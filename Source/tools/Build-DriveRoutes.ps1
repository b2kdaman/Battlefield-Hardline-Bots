# Run from a Visual Studio x64 developer PowerShell. Output is separate from live files.
param([Parameter(Mandatory=$true)][string]$Server,[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
$Server=(Resolve-Path -LiteralPath $Server).Path
$src=Split-Path $PSScriptRoot -Parent
$nav=Join-Path $Server 'Thugbot_nav'
$learned=Join-Path $Server 'Thugbot_learned'
$flags=Join-Path $PSScriptRoot 'navigation20.flags'
New-Item -ItemType Directory -Path $Output -Force|Out-Null
Push-Location $Output
try {
    & cl.exe /nologo /O2 /Gy /W3 /D_CRT_SECURE_NO_WARNINGS "/I$src\src" "$PSScriptRoot\build_drives.c" /link /OPT:REF
    if($LASTEXITCODE){throw "Route builder compilation failed"}
    & cl.exe /nologo /O2 /Gy /W3 /D_CRT_SECURE_NO_WARNINGS "/I$src\src" "$PSScriptRoot\test_drive_bank.c" /link /OPT:REF
    if($LASTEXITCODE){throw "Route verifier compilation failed"}
    'level,stored,joined' | Set-Content -Encoding ASCII verify.csv
    $header='level,roadNodes,flags,spawns,requests,candidates,trials,bike,sedan,suv,truck,stored'
    $header | Set-Content -Encoding ASCII summary.csv
    foreach($grid in (Get-ChildItem -LiteralPath $nav -File -Filter '*.v8.nav' | Sort-Object Name)){
        if($grid.Name -notmatch '^((?:mp|xp\d+)_[a-zA-Z0-9]+)_([a-zA-Z]+[0-9])\.v8\.nav$'){continue}
        $name=$Matches[1]
        $row=& .\build_drives.exe $grid.FullName $name $flags $learned .
        if($LASTEXITCODE -or !$row){throw "Failed to process $($grid.Name) with exit code $LASTEXITCODE"}
        $level=$row.Split(',')[0]
        if($grid.Name -ne "$level.v8.nav"){throw "Mismatched grid $level"}
        $verified=& .\test_drive_bank.exe $grid.FullName "$level.drives" "$level.replay.csv"
        $stored=$row.Split(',')[-1]
        if($LASTEXITCODE -or $verified -ne "$level,$stored,$stored"){throw "Verification failed for $level"}
        $verified | Add-Content -Encoding ASCII verify.csv
        $row | Add-Content -Encoding ASCII summary.csv
        Write-Output $row
    }
} finally {Pop-Location}
