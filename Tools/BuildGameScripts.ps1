[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$Project,
    [string]$OutputFile,
    [string]$DiagnosticsFile
)

$ErrorActionPreference = 'Stop'
$CompilerVersion = '5.9.3'
$CompileDirectory = 'Saved/ScriptBuild'

try {
    $ProjectFile = Get-Item -LiteralPath $Project
    if ($ProjectFile.PSIsContainer -or $ProjectFile.Extension -ne '.gyproject') {
        throw 'Select an existing .gyproject file.'
    }
    $ProjectRoot = $ProjectFile.Directory.FullName
    if (-not (Test-Path -LiteralPath (Join-Path $ProjectRoot 'tsconfig.json') -PathType Leaf)) {
        throw 'The project does not contain tsconfig.json.'
    }

    $Npm = Get-Command npm.cmd -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $Npm) { throw 'Install Node.js with npm to compile the project TypeScript.' }
    if (-not $OutputFile) { $OutputFile = Join-Path $ProjectRoot "$CompileDirectory/Game.js" }
    $OutputFile = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFile)
    if ([IO.Path]::GetExtension($OutputFile) -ne '.js') { throw 'The game script output must be a .js file.' }

    $Token = [Guid]::NewGuid().ToString('N')
    $RelativeBuild = "$CompileDirectory/$Token.js"
    $Compiled = Join-Path $ProjectRoot $RelativeBuild
    $Publish = "$OutputFile.$Token.partial"
    try {
        $null = [IO.Directory]::CreateDirectory((Join-Path $ProjectRoot $CompileDirectory))
        Push-Location -LiteralPath $ProjectRoot
        try {
            # The command arguments are fixed or generated; the project path is only the working directory.
            $ErrorActionPreference = 'Continue'
            $CompilerOutput = & $Npm.Source exec --yes --prefer-offline --ignore-scripts "--package=typescript@$CompilerVersion" -- `
                tsc --project tsconfig.json --target ES5 --module none --noEmitOnError --sourceMap false `
                --inlineSourceMap false --declaration false --outFile $RelativeBuild --pretty false 2>&1
            $CompilerExit = $LASTEXITCODE
        } finally {
            $ErrorActionPreference = 'Stop'
            Pop-Location
        }
        $CompilerMessage = ($CompilerOutput | Out-String).Trim()
        if ($CompilerExit -ne 0) {
            throw "TypeScript compilation failed (exit $CompilerExit).`n$CompilerMessage"
        }
        if (-not (Test-Path -LiteralPath $Compiled -PathType Leaf)) {
            throw 'TypeScript did not emit the game script. Check tsconfig.json for noEmit or an empty source list.'
        }
        # Keep the published bundle within the engine script loader's supported format.
        $Size = (Get-Item -LiteralPath $Compiled).Length
        if ($Size -eq 0 -or $Size -gt 4MB) {
            throw 'The compiled game script must be nonempty and no larger than 4 MiB.'
        }
        if ([Array]::IndexOf([IO.File]::ReadAllBytes($Compiled), [byte]0) -ge 0) {
            throw 'The compiled game script contains a NUL byte.'
        }
        if ($CompilerMessage) { Write-Host $CompilerMessage }

        $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($OutputFile))
        [IO.File]::Copy($Compiled, $Publish)
        if ([IO.File]::Exists($OutputFile)) {
            [IO.File]::Replace($Publish, $OutputFile, [NullString]::Value)
        } else {
            [IO.File]::Move($Publish, $OutputFile)
        }
    } finally {
        foreach ($TemporaryFile in @($Compiled, $Publish)) {
            if (Test-Path -LiteralPath $TemporaryFile -PathType Leaf) { Remove-Item -LiteralPath $TemporaryFile }
        }
    }
    Write-Output $OutputFile
} catch {
    if ($DiagnosticsFile) {
        $DiagnosticsPath = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($DiagnosticsFile)
        $DiagnosticsBytes = [Text.Encoding]::UTF8.GetBytes($_.Exception.Message + "`n")
        $DiagnosticsStream = [IO.File]::Open($DiagnosticsPath, [IO.FileMode]::CreateNew)
        try { $DiagnosticsStream.Write($DiagnosticsBytes, 0, $DiagnosticsBytes.Length) } finally { $DiagnosticsStream.Dispose() }
    }
    throw
}
