# Run from an x64 Visual Studio developer PowerShell.
param([Parameter(Mandatory=$true)][string]$Server)
$ErrorActionPreference='Stop'
$serverPath=(Resolve-Path -LiteralPath $Server).Path
$nav=Join-Path $serverPath Thugbot_nav
$roads=@(Get-ChildItem -Path (Join-Path $serverPath 'Thugbot_learned\*.vroutes') -File)
if(!$roads.Count){throw 'No saved vehicle drawings'}
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Force -Path out | Out-Null
    foreach($testName in 'navigation20','crossing','drive_arc','road_routes'){
        $file="tools\test_$testName.c"
        $exe="out\test_$testName.exe"
        & cl.exe /nologo /O2 /Gy /W3 /D_CRT_SECURE_NO_WARNINGS /Isrc /Foout\ "/Fe:$exe" $file /link /OPT:REF
        if($LASTEXITCODE){throw "Build failed for $file"}
    }
    & .\out\test_navigation20.exe $nav tools\navigation20.flags out\navigation20-pairs.csv
    if($LASTEXITCODE){throw 'Objective route regression'}
    & .\out\test_crossing.exe
    if($LASTEXITCODE){throw 'Crossing regression'}
    & .\out\test_drive_arc.exe $roads.FullName
    if($LASTEXITCODE){throw 'Turn regression'}
    $grids=@(Get-ChildItem -Path (Join-Path $nav '*_TurfWarLarge0.v8.nav') -File)
    & .\out\test_road_routes.exe $grids.FullName
    if($LASTEXITCODE){throw 'Road regression'}
} finally { Pop-Location }
