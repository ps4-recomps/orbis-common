# SPDX-License-Identifier: GPL-2.0-or-later
# Reusable MSYS2 CLANG64 runtime DLL closure copier for Windows x64 builds.
# Usage:
#   . third_party\orbis-common\tools\win_dll_closure.ps1
#   Copy-OrbisDllClosure -Targets @($ProbeExe, $GpuDll, $LauncherExe) -DestDir $OutDir -ClangBin 'C:\msys64\clang64\bin' -ObjdumpExe 'C:\msys64\clang64\bin\llvm-objdump.exe'

function Copy-OrbisDllClosure {
    param(
        [Parameter(Mandatory = $true)][string[]]$Targets,
        [Parameter(Mandatory = $true)][string]$DestDir,
        [Parameter(Mandatory = $true)][string]$ClangBin,
        [Parameter(Mandatory = $true)][string]$ObjdumpExe
    )

    $visited = @{}
    $queue = New-Object System.Collections.Generic.Queue[string]
    foreach ($t in $Targets) {
        if (Test-Path -LiteralPath $t) {
            $queue.Enqueue((Resolve-Path -LiteralPath $t).Path)
        }
    }

    $copied = 0
    while ($queue.Count -gt 0) {
        $cur = $queue.Dequeue()
        if ($visited.ContainsKey($cur)) { continue }
        $visited[$cur] = $true

        $lines = & $ObjdumpExe -p $cur 2>$null
        foreach ($line in $lines) {
            if ($line -match 'DLL Name:\s+(\S+)') {
                $dll = $Matches[1]
                $src = Join-Path $ClangBin $dll
                if (-not (Test-Path -LiteralPath $src)) { continue }
                $dst = Join-Path $DestDir $dll
                if (-not (Test-Path -LiteralPath $dst) -or
                    (Get-Item -LiteralPath $src).LastWriteTimeUtc -gt (Get-Item -LiteralPath $dst).LastWriteTimeUtc) {
                    Copy-Item -LiteralPath $src -Destination $dst -Force
                    $copied++
                }
                if (-not $visited.ContainsKey($src)) {
                    $queue.Enqueue($src)
                }
            }
        }
    }

    $total = (Get-ChildItem -LiteralPath $DestDir -Filter '*.dll' -ErrorAction SilentlyContinue).Count
    Write-Host "  Runtime DLL closure: $total MSYS2 DLLs ($copied updated) in $DestDir"
}
