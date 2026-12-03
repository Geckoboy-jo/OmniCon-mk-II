$ErrorActionPreference = 'Stop'
$setup = Join-Path (Split-Path -Parent $PSScriptRoot) 'scripts\setup_dolphin_windows.ps1'
$root = Join-Path ([IO.Path]::GetTempPath()) "omnicon_dolphin_setup_$([Guid]::NewGuid().ToString('N'))"
$user = Join-Path $root 'saves\dolphin-windows\User'
$appUser = Join-Path $root 'third_party\dolphin-windows\Dolphin-x64\User'
$shared = Join-Path $root 'third_party\libretro\save\User'
$junctions = @($appUser, (Join-Path $user 'GC'), (Join-Path $user 'Wii'))

function Assert([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw $Message }
}

try {
    New-Item -ItemType Directory -Force -Path (Join-Path $root 'scripts') | Out-Null
    Copy-Item -LiteralPath $setup -Destination (Join-Path $root 'scripts\setup_dolphin_windows.ps1')
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $appUser) | Out-Null
    [IO.File]::WriteAllText((Join-Path (Split-Path -Parent $appUser) 'Dolphin.exe'), 'not an executable')
    New-Item -ItemType Directory -Force -Path (Join-Path $shared 'GC\USA\Card A') | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $shared 'Config') | Out-Null
    $save = Join-Path $shared 'GC\USA\Card A\existing.gci'
    $legacy = Join-Path $shared 'Config\Dolphin.ini'
    [IO.File]::WriteAllText($save, 'existing progress')
    [IO.File]::WriteAllText($legacy, 'Backend = Libretro')
    $copy = Join-Path $root 'scripts\setup_dolphin_windows.ps1'
    & $copy
    foreach ($junction in $junctions) {
        Assert ((Get-Item -LiteralPath $junction).LinkType -eq 'Junction') "Missing junction: $junction"
    }
    Assert ([IO.File]::ReadAllText((Join-Path $user 'GC\USA\Card A\existing.gci')) -eq 'existing progress') 'Existing GameCube progress not visible'
    [IO.File]::WriteAllText((Join-Path $user 'Wii\test-save'), 'new Wii progress')
    Assert ([IO.File]::ReadAllText((Join-Path $shared 'Wii\test-save')) -eq 'new Wii progress') 'Wii writes not shared'
    $pad = [IO.File]::ReadAllText((Join-Path $user 'Config\GCPadNew.ini'))
    Assert ($pad.Contains('Buttons/A = X | `XInput/0/Gamepad:Button A` | `SDL/0/Nintendo Switch Pro Controller:Button A`')) 'Native controller expressions malformed'
    $remote = [IO.File]::ReadAllLines((Join-Path $user 'Config\WiimoteNew.ini'))
    Assert ($remote -contains 'Nunchuk/Swing/Forward = (`XInput/0/Gamepad:Trigger L` | `SDL/0/Nintendo Switch Pro Controller:Trigger L`) > 0.5') 'Left trigger does not produce a digital full-strength simulated Nunchuk thrust'
    Assert (-not ($remote -match '^\s*(Nunchuk/)?IMU(?:Accelerometer|Gyroscope)/[^=]+\s*=\s*\S')) 'Physical motion inputs must remain unbound'
    Assert ($remote -contains 'Nunchuk/Buttons/Z = E') 'Left trigger still presses Nunchuk Z'
    $config = Join-Path $user 'Config\Dolphin.ini'
    [IO.File]::WriteAllText($config, 'custom native settings')
    & $copy
    Assert ([IO.File]::ReadAllText($config) -eq 'custom native settings') 'Rerun overwrote native settings'
    Assert ([IO.File]::ReadAllText($legacy) -eq 'Backend = Libretro') 'Libretro settings changed'
    Assert ([IO.File]::ReadAllText($save) -eq 'existing progress') 'Existing progress changed'

    [IO.Directory]::Delete((Join-Path $user 'GC'))
    New-Item -ItemType Directory -Path (Join-Path $user 'GC') | Out-Null
    [IO.File]::WriteAllText((Join-Path $user 'GC\conflicting-save'), 'keep this too')
    $rejected = $false
    try { & $copy } catch {
        Assert ($_.Exception.Message.Contains('NOT been replaced')) 'Unexpected setup failure'
        $rejected = $true
    }
    Assert $rejected 'Conflicting save folder was accepted'
    Assert ([IO.File]::ReadAllText((Join-Path $user 'GC\conflicting-save')) -eq 'keep this too') 'Conflicting progress lost'
    Write-Host 'Native Dolphin setup, shared saves, configuration preservation and conflict tests passed'
} finally {
    foreach ($junction in $junctions) {
        if ((Test-Path -LiteralPath $junction) -and
            (Get-Item -LiteralPath $junction).LinkType -eq 'Junction') {
            [IO.Directory]::Delete($junction)
        }
    }
    if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
}
