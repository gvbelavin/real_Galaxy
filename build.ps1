param(
    [switch]$Run
)

$ErrorActionPreference = "Stop"
$ProjectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$WorkspaceRoot = Split-Path -Parent $ProjectRoot
$BuildDir = Join-Path $ProjectRoot "build"
$Executable = Join-Path $BuildDir "RealGalaxyClarity.exe"

$Candidates = @(
    (Join-Path $ProjectRoot ".tools\zig-windows-x86_64-0.13.0\zig.exe"),
    (Join-Path $WorkspaceRoot "Real_water\.tools\zig-windows-x86_64-0.13.0\zig.exe")
)
$Zig = $Candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $Zig) {
    $SystemZig = Get-Command zig -ErrorAction SilentlyContinue
    if ($SystemZig) { $Zig = $SystemZig.Source }
}
if (-not $Zig) {
    throw "Zig 0.13.0 was not found. Install it or place it in Real_galaxy\.tools."
}

New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
$Sources = @("main.cpp", "galaxy_gl.cpp", "galaxy.cpp", "multigrid.cpp", "galaxy_renderer.cpp") |
    ForEach-Object { Join-Path $ProjectRoot "src\$_" }
$IncludeDir = Join-Path $ProjectRoot "src"
$Arguments = @(
    "c++", "-std=c++17", "-O3", "-DNDEBUG", "-DUNICODE", "-D_UNICODE", "-DNOMINMAX",
    "-I$IncludeDir"
) + $Sources + @(
    "-o", $Executable, "-Wl,--subsystem,windows",
    "-luser32", "-lgdi32", "-lshell32", "-lopengl32"
)

& $Zig @Arguments
if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE." }
Write-Host "Built: $Executable"

if ($Run) {
    Push-Location $WorkspaceRoot
    try {
        & $Executable
        if ($LASTEXITCODE -ne 0) { throw "RealGalaxy exited with code $LASTEXITCODE." }
    }
    finally {
        Pop-Location
    }
}
