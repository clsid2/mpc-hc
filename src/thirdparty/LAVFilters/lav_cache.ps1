# (C) 2026 see Authors.txt
#
# This file is part of MPC-HC.
#
# MPC-HC is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# MPC-HC is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

# Cache of LAV Filters build outputs for build_lavfilters.bat, used when MPCHC_LAV_CACHE names a folder.
#
# An entry holds the files the build copies into bin\mpc-hc_<arch>[_Debug]\LAVFilters[64], under a key
# made from everything that decides them: mpc-hc's files under src\thirdparty\LAVFilters as committed
# and any uncommitted change to them, the LAV Filters checkout and its submodules with any uncommitted
# change (the local qsdecoder patch included), and the compiler, linker, assembler and SDK versions.
#
#   -Mode Restore  prints "hit <key>" after copying an entry into -Dest, or "miss <key>"
#   -Mode Store    stores the build's outputs from -Dest under -Key, if the key is still the same
# Prints nothing when the key cannot be computed; the build then runs without the cache.
param(
    [Parameter(Mandatory)] [ValidateSet('Restore', 'Store')] [string] $Mode,
    [Parameter(Mandatory)] [string] $Cache,
    [Parameter(Mandatory)] [string] $Arch,
    [Parameter(Mandatory)] [string] $Config,
    [Parameter(Mandatory)] [string] $Toolchain,
    [Parameter(Mandatory)] [string] $Dest,
    [string] $Src,          # Store: src\bin_<plat>[d], where LAVFilters.sln leaves its outputs
    [string] $FFmpegBuild,  # Store, GCC: the ffmpeg build folder, whose lib*\*-lav-*.dll cv2pdb converted into -Dest
    [string] $Key           # Store: the key Restore printed
)
$ErrorActionPreference = 'Stop'
$lavDir = $PSScriptRoot

function Get-CacheKey {
    $git = 'git'
    if ($env:MPCHC_GIT -and (Test-Path (Join-Path $env:MPCHC_GIT 'cmd\git.exe'))) { $git = Join-Path $env:MPCHC_GIT 'cmd\git.exe' }
    function Invoke-Git([string] $Dir) {
        $out = & $git -C $Dir @args 2>$null
        if ($LASTEXITCODE -ne 0) { throw "git $args failed in $Dir" }
        ($out | Out-String).TrimEnd()
    }
    $sha = [System.Security.Cryptography.SHA256]::Create()
    function Get-Hash([string] $Text) {
        -join ($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($Text)) | ForEach-Object { $_.ToString('x2') })
    }
    function Get-FirstLine([string] $Exe, [string[]] $ExeArgs) {
        $cmd = Get-Command $Exe -CommandType Application | Select-Object -First 1
        (& $cmd.Source @ExeArgs 2>&1 | Out-String) -split "`r?`n" | Where-Object { $_ } | Select-Object -First 1
    }
    # A Visual Studio update can replace a compiler and linker inside a toolset folder of the same name,
    # and not every LAV project uses the VCToolsVersion toolset (IntelQuickSyncDecoder is on v143), so
    # key on the file versions in every installed toolset as well.
    $msvcRoot = Split-Path -Parent ($env:VCToolsInstallDir.TrimEnd('\'))
    if (-not (Test-Path -LiteralPath $msvcRoot)) { throw "no MSVC tools folder for '$env:VCToolsInstallDir'" }
    $msvcFiles = @(foreach ($n in 'cl.exe', 'c1.dll', 'c1xx.dll', 'c2.dll', 'link.exe') { Get-ChildItem -Path (Join-Path $msvcRoot "*\bin\Host*\*\$n") -File })
    if ($msvcFiles.Count -eq 0) { throw "no MSVC compiler found under '$msvcRoot'" }
    $msvcFiles = ($msvcFiles | Sort-Object FullName | ForEach-Object { $_.FullName.Substring($msvcRoot.Length) + ' ' + $_.VersionInfo.FileVersion }) -join "`n"
    $src = Join-Path $lavDir 'src'
    $lines = @(
        'lav-cache 1'
        "target $Arch $Config $Toolchain"
        'mpc-hc tree ' + (Invoke-Git $lavDir rev-parse 'HEAD:./')
        'mpc-hc diff ' + (Get-Hash (Invoke-Git $lavDir diff HEAD --binary --ignore-submodules=all -- .))
        'zlib tree ' + (Invoke-Git $lavDir rev-parse 'HEAD:../zlib')
        'zlib diff ' + (Get-Hash (Invoke-Git $lavDir diff HEAD --binary -- ../zlib))
        'lav commit ' + (Invoke-Git $src rev-parse HEAD)
        'lav submodules ' + (Get-Hash (Invoke-Git $src submodule status --recursive))
        'lav diff ' + (Get-Hash (Invoke-Git $src diff HEAD --binary --ignore-submodules=all))
        'lav submodule diff ' + (Get-Hash (Invoke-Git $src submodule foreach --recursive --quiet 'git diff HEAD --binary'))
        'msvc ' + $env:VCToolsVersion + ' sdk ' + $env:WindowsSDKVersion
        'msvc files ' + (Get-Hash $msvcFiles)
        'nasm ' + (Get-FirstLine 'nasm' @('-v'))
    )
    if ($Toolchain -eq 'GCC') {
        $lines += 'gcc ' + (Get-FirstLine 'gcc' @('--version'))
        $lines += 'ld ' + (Get-FirstLine 'ld' @('--version'))
    }
    $manifest = ($lines -join "`r`n") + "`r`n"
    [pscustomobject]@{ Key = "$Arch-$Config-$Toolchain-" + (Get-Hash $manifest).Substring(0, 24); Manifest = $manifest }
}

# copy, skipping a file whose size and time already match (CopyFile keeps the time)
function Copy-Files([string] $From, [string] $To, [string[]] $Names) {
    if (-not (Test-Path $To)) { New-Item -ItemType Directory $To | Out-Null }
    foreach ($n in $Names) {
        $a = Get-Item -LiteralPath (Join-Path $From $n)
        $b = Join-Path $To $n
        if ((Test-Path -LiteralPath $b) -and ($i = Get-Item -LiteralPath $b) -and $i.Length -eq $a.Length -and $i.LastWriteTimeUtc -eq $a.LastWriteTimeUtc) { continue }
        [System.IO.File]::Copy($a.FullName, $b, $true)
    }
}

try {
    $k = Get-CacheKey
    $entry = Join-Path $Cache $k.Key
    if ($Mode -eq 'Restore') {
        $list = Join-Path $entry 'files.txt'
        if (-not (Test-Path -LiteralPath $list)) { "miss $($k.Key)"; exit 0 }
        Copy-Files (Join-Path $entry 'files') $Dest (Get-Content -LiteralPath $list)
        "hit $($k.Key)"
        exit 0
    }

    # Store: exactly the files build_lavfilters.bat and build_ffmpeg.sh put into -Dest
    if ($k.Key -ne $Key) { [Console]::Error.WriteLine('LAV Filters cache: inputs changed during the build, not stored'); exit 0 }
    if (Test-Path -LiteralPath (Join-Path $entry 'files.txt')) { exit 0 }
    $names = @(Get-ChildItem -LiteralPath $Src -File | Where-Object { $_.Extension -in '.dll', '.ax', '.manifest' -or ($Config -eq 'Debug' -and $_.Extension -eq '.pdb') } | ForEach-Object Name)
    if ($Config -ne 'Debug') {
        $names += 'IntelQuickSyncDecoder.pdb', 'LAVAudio.pdb', 'LAVSplitter.pdb', 'LAVVideo.pdb', 'libbluray.pdb'
        $names += @(Get-ChildItem -LiteralPath $Src -File -Filter '*-lav-*.pdb' | ForEach-Object Name)
    }
    if ($Toolchain -eq 'GCC') {
        foreach ($d in Get-ChildItem -Path (Join-Path $FFmpegBuild 'lib*\*-lav-*.dll') -File) {
            $names += $d.Name
            if ($Config -ne 'Debug') { $names += $d.BaseName + '.pdb' }
        }
    }
    $names = @($names | Sort-Object -Unique)
    $missing = @($names | Where-Object { -not (Test-Path -LiteralPath (Join-Path $Dest $_)) })
    if ($missing) { [Console]::Error.WriteLine("LAV Filters cache: not stored, missing $($missing -join ', ')"); exit 0 }
    $tmp = "$entry.tmp$PID"
    Copy-Files $Dest (Join-Path $tmp 'files') $names
    [System.IO.File]::WriteAllText((Join-Path $tmp 'key.txt'), $k.Manifest)
    $names | Set-Content -LiteralPath (Join-Path $tmp 'files.txt')
    try { Rename-Item -LiteralPath $tmp -NewName (Split-Path $entry -Leaf) } catch { Remove-Item -LiteralPath $tmp -Recurse -Force }
    "stored $($k.Key)"
} catch {
    [Console]::Error.WriteLine("LAV Filters cache not used: $($_.Exception.Message)")
}
exit 0
