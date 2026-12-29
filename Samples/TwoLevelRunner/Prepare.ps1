[CmdletBinding()]
param([string]$Editor)

$ErrorActionPreference = 'Stop'
$Repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
if (!$Editor) {
    $Editor = Join-Path $Repository 'Binaries/Win64/GYEngine.exe'
}
$EditorFile = Get-Item -LiteralPath $Editor -ErrorAction SilentlyContinue
if (!$EditorFile -or $EditorFile.PSIsContainer -or $EditorFile.Extension -ne '.exe') {
    throw 'Build GYEngine with Debug x64 first or pass an existing editor executable with -Editor.'
}

$Project = Join-Path $PSScriptRoot 'TwoLevelRunner.gyproject'
if (!(Test-Path -LiteralPath $Project)) {
    $EditorPath = $EditorFile.FullName.Replace('\', '/')
    $Description = "GYPROJECT 1`n`"Content/Levels/AutoRun.gylevel`"`n`"$EditorPath`"`n"
    $Bytes = [Text.UTF8Encoding]::new($false).GetBytes($Description)
    $File = [IO.File]::Open($Project, [IO.FileMode]::CreateNew)
    try {
        $File.Write($Bytes, 0, $Bytes.Length)
    } finally {
        $File.Dispose()
    }
}

Copy-Item -LiteralPath (Join-Path $Repository 'Tools/TypeScript/engine.d.ts') `
    -Destination (Join-Path $PSScriptRoot 'Scripts/engine.d.ts') -Force
Write-Output $Project
