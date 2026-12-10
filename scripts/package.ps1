param(
    [string]$VcpkgRoot = 'D:\vcpkg',
    [string]$CompilerRoot = 'C:\msys64\ucrt64'
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'build.ps1') -Configuration Release -Test -VcpkgRoot $VcpkgRoot -CompilerRoot $CompilerRoot

$project = (Resolve-Path (Split-Path $PSScriptRoot -Parent)).Path
$bin = Join-Path $project 'build\Release\bin'
$dependencyRoot = Join-Path $project 'vcpkg_installed\x64-mingw-dynamic'
$release = Join-Path $project 'release'
$name = 'ZombieGame-demo-win64'
$package = Join-Path $release $name
$archive = Join-Path $release "$name.zip"
$stage = Join-Path $release ([guid]::NewGuid().ToString('N'))
$stagedPackage = Join-Path $stage $name
$stagedArchive = Join-Path $stage "$name.zip"

function Remove-PackageDirectory([string]$Path, [string]$Parent) {
    if (!(Test-Path -LiteralPath $Path)) { return }
    $directory = Get-Item -LiteralPath $Path -Force
    if (!$directory.PSIsContainer -or $directory.Parent.FullName -ne $Parent -or
        ($directory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected package directory: $Path"
    }
    Remove-Item -LiteralPath $directory.FullName -Recurse -Force
}

$null = New-Item -ItemType Directory -Path $release -Force
$releaseDirectory = Get-Item -LiteralPath $release -Force
if ($releaseDirectory.Parent.FullName -ne $project -or
    ($releaseDirectory.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw "Unexpected release directory: $release"
}

try {
    $licenses = Join-Path $stagedPackage 'licenses'
    $null = New-Item -ItemType Directory -Path $licenses
    Copy-Item -LiteralPath (Join-Path $bin 'ZombieGame.exe'), (Join-Path $project 'README.md') -Destination $stagedPackage
    Copy-Item -LiteralPath (Join-Path $bin 'assets') -Destination $stagedPackage -Recurse

    $dependencyDlls = @{
        'SDL3.dll' = 'sdl3'
        'SDL3_image.dll' = 'sdl3-image'
        'SDL3_ttf.dll' = 'sdl3-ttf'
        'libfreetype.dll' = 'freetype'
        'libpng16.dll' = 'libpng'
        'libz.dll' = 'zlib'
        'libbz2.dll' = 'bzip2'
        'libbrotlicommon.dll' = 'brotli'
        'libbrotlidec.dll' = 'brotli'
    }
    foreach ($dll in $dependencyDlls.Keys) {
        Copy-Item -LiteralPath (Join-Path $bin $dll) -Destination $stagedPackage
    }
    foreach ($port in ($dependencyDlls.Values | Sort-Object -Unique)) {
        Copy-Item -LiteralPath (Join-Path $dependencyRoot "share\$port\copyright") -Destination (Join-Path $licenses "$port.txt")
    }
    foreach ($dll in 'libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll') {
        Copy-Item -LiteralPath (Join-Path $CompilerRoot "bin\$dll") -Destination $stagedPackage
    }
    foreach ($component in 'gcc', 'libwinpthread') {
        Copy-Item -LiteralPath (Join-Path $CompilerRoot "share\licenses\$component") -Destination $licenses -Recurse
    }

    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::CreateFromDirectory($stagedPackage, $stagedArchive, [IO.Compression.CompressionLevel]::Optimal, $true)
    Remove-PackageDirectory $package $releaseDirectory.FullName
    Move-Item -LiteralPath $stagedPackage -Destination $package
    Move-Item -LiteralPath $stagedArchive -Destination $archive -Force
    Write-Host "Release folder: $package"
    Write-Host "Release ZIP:    $archive"
} finally {
    Remove-PackageDirectory $stage $releaseDirectory.FullName
}
