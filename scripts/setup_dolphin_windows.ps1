param([string]$ArchivePath)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$application = Join-Path $root 'third_party\dolphin-windows'
$executable = Join-Path $application 'Dolphin-x64\Dolphin.exe'
$user = Join-Path $root 'saves\dolphin-windows\User'
$shared = Join-Path $root 'third_party\libretro\save\User'

function Ensure-Junction([string]$Path, [string]$Target) {
    New-Item -ItemType Directory -Force -Path $Target | Out-Null
    if (Test-Path -LiteralPath $Path) {
        $item = Get-Item -LiteralPath $Path
        if ($item.LinkType -ne 'Junction' -or
            [IO.Path]::GetFullPath([string]$item.Target) -ne [IO.Path]::GetFullPath($Target)) {
            throw "Existing folder $Path is not the expected save junction. It has NOT been replaced. Back up and reconcile its contents with $Target before retrying."
        }
    } else {
        New-Item -ItemType Junction -Path $Path -Target $Target | Out-Null
    }
}

function Write-InitialConfig([string]$Name, [string[]]$Lines) {
    $path = Join-Path $user "Config\$Name"
    if (-not (Test-Path -LiteralPath $path)) {
        [IO.File]::WriteAllLines($path, $Lines, [Text.Encoding]::ASCII)
    }
}

if (-not (Test-Path -LiteralPath $executable)) {
    $sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
    if (-not (Test-Path -LiteralPath $sevenZip)) {
        $command = Get-Command 7z.exe -ErrorAction SilentlyContinue
        if (-not $command) { throw 'Install 7-Zip first, then rerun this script.' }
        $sevenZip = $command.Source
    }
    $temporary = -not $ArchivePath
    if ($temporary) { $ArchivePath = [IO.Path]::GetTempFileName() }
    try {
        if ($temporary) {
            Invoke-WebRequest -UseBasicParsing -Uri 'https://dl.dolphin-emu.org/releases/2609/dolphin-2609-x64.7z' -OutFile $ArchivePath
        }
        $hash = (Get-FileHash -LiteralPath $ArchivePath -Algorithm SHA256).Hash
        if ($hash -ne '1AA25785B7D4CB76259754C5FBCDD8856857B8E7BB4E523C57A8AC56665FBA75') {
            throw 'Dolphin archive checksum mismatch; refusing to extract it.'
        }
        & $sevenZip x -y -bso0 -bsp0 "-o$application" $ArchivePath
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $executable)) {
            throw 'Dolphin extraction failed.'
        }
    } finally {
        if ($temporary) { Remove-Item -LiteralPath $ArchivePath }
    }
}

New-Item -ItemType Directory -Force -Path (Join-Path $user 'Config') | Out-Null
Ensure-Junction (Join-Path $user 'GC') (Join-Path $shared 'GC')
Ensure-Junction (Join-Path $user 'Wii') (Join-Path $shared 'Wii')
Ensure-Junction (Join-Path $application 'Dolphin-x64\User') $user
[IO.File]::WriteAllText((Join-Path $application 'Dolphin-x64\portable.txt'), '')

Write-InitialConfig 'Dolphin.ini' @(
    '[Core]', 'GFXBackend = D3D', 'CPUThread = True', 'SkipIPL = True',
    'EmulationSpeed = 1.0', 'SlotA = 8', 'SIDevice0 = 6',
    '[DSP]', 'Backend = Cubeb',
    '[Interface]', 'ConfirmStop = False',
    '[Display]', 'RenderWindowWidth = 960', 'RenderWindowHeight = 720',
    '[Analytics]', 'Enabled = False', 'PermissionAsked = True',
    '[AutoUpdate]', 'UpdateTrack = '
)
Write-InitialConfig 'GFX.ini' @(
    '[Settings]', 'InternalResolution = 2',
    '[Hardware]', 'VSync = False'
)

function Get-Binding([string]$Keyboard, [string]$Gamepad) {
    if (-not $Gamepad) { return $Keyboard }
    $binding = "``XInput/0/Gamepad:$Gamepad`` | ``SDL/0/Nintendo Switch Pro Controller:$Gamepad``"
    if ($Keyboard) { return "$Keyboard | $binding" }
    return $binding
}

$pad = [ordered]@{
    'Buttons/A' = @('X', 'Button A')
    'Buttons/B' = @('Z', 'Button B')
    'Buttons/X' = @('A', 'Button X')
    'Buttons/Y' = @('S', 'Button Y')
    'Buttons/Z' = @('W', 'Shoulder R')
    'Buttons/Start' = @('RETURN', 'Start')
    'Main Stick/Up' = @('UP', 'Left Y+')
    'Main Stick/Down' = @('DOWN', 'Left Y-')
    'Main Stick/Left' = @('LEFT', 'Left X-')
    'Main Stick/Right' = @('RIGHT', 'Left X+')
    'C-Stick/Up' = @('NUMPAD8', 'Right Y+')
    'C-Stick/Down' = @('NUMPAD5', 'Right Y-')
    'C-Stick/Left' = @('NUMPAD4', 'Right X-')
    'C-Stick/Right' = @('NUMPAD6', 'Right X+')
    'Triggers/L' = @('Q | E', 'Shoulder L')
    'Triggers/R' = @('R', 'Trigger R')
    'Triggers/L-Analog' = @('Q | E', 'Trigger L')
    'Triggers/R-Analog' = @('R', 'Trigger R')
    'D-Pad/Up' = @('UP', 'Pad N')
    'D-Pad/Down' = @('DOWN', 'Pad S')
    'D-Pad/Left' = @('LEFT', 'Pad W')
    'D-Pad/Right' = @('RIGHT', 'Pad E')
}
$lines = @('[GCPad1]', 'Device = DInput/0/Keyboard Mouse')
foreach ($key in $pad.Keys) {
    $lines += "$key = $(Get-Binding $pad[$key][0] $pad[$key][1])"
}
Write-InitialConfig 'GCPadNew.ini' $lines

$remote = [ordered]@{
    'Buttons/A' = @('X | `Click 0`', 'Button A')
    'Buttons/B' = @('Z | `Click 1`', 'Button B')
    'Buttons/1' = @('A', 'Button X')
    'Buttons/2' = @('S', 'Button Y')
    'Buttons/+' = @('RETURN', 'Start')
    'Buttons/-' = @('RSHIFT', 'Back')
    'Buttons/Home' = @('HOME', 'Guide')
    'D-Pad/Up' = @('UP', 'Pad N')
    'D-Pad/Down' = @('DOWN', 'Pad S')
    'D-Pad/Left' = @('LEFT', 'Pad W')
    'D-Pad/Right' = @('RIGHT', 'Pad E')
    'Shake/X' = @('`Click 2`', 'Trigger R')
    'Shake/Y' = @('`Click 2`', 'Trigger R')
    'Shake/Z' = @('`Click 2`', 'Trigger R')
    'Nunchuk/Buttons/C' = @('Q', 'Shoulder L')
    'Nunchuk/Buttons/Z' = @('E', '')
    'Nunchuk/Stick/Up' = @('I', 'Left Y+')
    'Nunchuk/Stick/Down' = @('K', 'Left Y-')
    'Nunchuk/Stick/Left' = @('J', 'Left X-')
    'Nunchuk/Stick/Right' = @('L', 'Left X+')
}
$lines = @(
    '[Wiimote1]', 'Device = DInput/0/Keyboard Mouse', 'Source = 1',
    'Extension = Nunchuk', 'IR/Up = `Cursor Y-`', 'IR/Down = `Cursor Y+`',
    'IR/Left = `Cursor X-`', 'IR/Right = `Cursor X+`'
)
foreach ($key in $remote.Keys) {
    $lines += "$key = $(Get-Binding $remote[$key][0] $remote[$key][1])"
}
$lines += "Nunchuk/Swing/Forward = ($(Get-Binding '' 'Trigger L')) > 0.5"
Write-InitialConfig 'WiimoteNew.ini' $lines
Write-Host "Portable Windows Dolphin is ready: $executable"
Write-Host "Settings: $user\Config. GC and Wii saves remain shared with libretro."
