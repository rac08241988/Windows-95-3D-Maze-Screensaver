# Build ssmaze.scr (Release | Win32, static /MT) with VS 2022 Build Tools.
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
if (-not $Root) { $Root = (Resolve-Path "$PSScriptRoot\..").Path }

$vcvars = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars32.bat'
if (-not (Test-Path $vcvars)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $install = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $cand = Join-Path $install 'VC\Auxiliary\Build\vcvars32.bat'
    if (Test-Path $cand) { $vcvars = $cand } else { throw "vcvars32.bat not found" }
}

$msbuildArgs = @(
    'winnt4sdk-screensavers.sln',
    '/t:GLAUX;SSCOMMON;MAZE',
    '/p:Configuration=Release',
    '/p:Platform=Win32',
    '/p:PlatformToolset=v143',
    '/p:RuntimeLibrary=MultiThreaded',
    '/p:WindowsTargetPlatformVersion=10.0',
    '/p:CharacterSet=MultiByte',
    '/m'
)

$cmd = '"' + $vcvars + '" && cd /d "' + $Root + '" && msbuild ' + ($msbuildArgs -join ' ')
Write-Host $cmd
cmd.exe /c $cmd
if ($LASTEXITCODE -ne 0) { throw "MSBuild failed: $LASTEXITCODE" }

$outDir = Join-Path $Root 'output\x86\Release'
$alt = Join-Path $Root 'output\Win32\Release'
$scr = $null
foreach ($d in @($outDir, $alt, (Join-Path $Root 'SCRSAVE\MAZE\Release'), (Join-Path $Root 'release-bin'))) {
    $c = Join-Path $d 'ssmaze.scr'
    if (Test-Path $c) { $scr = $c; break }
    $c2 = Join-Path $d 'MAZE.scr'
    if (Test-Path $c2) { $scr = $c2; break }
}
if (-not $scr) {
    $found = Get-ChildItem $Root -Recurse -Filter '*.scr' -ErrorAction SilentlyContinue | Select-Object -First 5
    $found | ForEach-Object { Write-Host $_.FullName }
    throw 'ssmaze.scr not found after build'
}

$destDir = Join-Path $Root 'release-bin'
New-Item -ItemType Directory -Force -Path $destDir | Out-Null
$dest = Join-Path $destDir 'ssmaze.scr'
if ((Resolve-Path $scr).Path -ne [IO.Path]::GetFullPath($dest)) { Copy-Item -Force $scr $dest }
Write-Host "Built $dest"
Get-Item $dest | Format-List FullName, Length, LastWriteTime
Get-FileHash $dest -Algorithm SHA256 | Format-List
