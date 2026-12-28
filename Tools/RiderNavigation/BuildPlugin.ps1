[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$RiderHome
)

$ErrorActionPreference = 'Stop'
$RiderHome = (Resolve-Path -LiteralPath $RiderHome).ProviderPath
$Product = Get-Content -LiteralPath (Join-Path $RiderHome 'product-info.json') -Raw | ConvertFrom-Json
if ($Product.productCode -ne 'RD' -or $Product.buildNumber -notlike '253.*') {
    throw 'Use a Rider 2025.3 installation to build the navigation plugin.'
}

$Compiler = Join-Path $RiderHome 'jbr/bin/javac.exe'
$PlatformLibraries = Join-Path $RiderHome 'lib/*'
$SourcePaths = @(Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'src/main/java') -Filter '*.java' -File -Recurse |
    ForEach-Object FullName)
$Descriptor = Join-Path $PSScriptRoot 'src/main/resources/META-INF/plugin.xml'
$Repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).ProviderPath
$OutputDirectory = Join-Path $Repository 'Saved/RiderNavigation'
$OutputFile = Join-Path $OutputDirectory 'GYEngineRiderNavigation.jar'
$Token = [Guid]::NewGuid().ToString('N')
$Staging = Join-Path $OutputDirectory "classes-$Token"
$TemporaryJar = Join-Path $OutputDirectory "plugin-$Token.tmp"

Add-Type -AssemblyName System.IO.Compression.FileSystem
[void][IO.Directory]::CreateDirectory((Join-Path $Staging 'META-INF'))
try {
    & $Compiler --release 21 -encoding UTF-8 -proc:none -classpath $PlatformLibraries -d $Staging @SourcePaths
    if ($LASTEXITCODE -ne 0) { throw "Could not compile the Rider plugin (javac exit $LASTEXITCODE)." }
    Copy-Item -LiteralPath $Descriptor -Destination (Join-Path $Staging 'META-INF/plugin.xml')
    [IO.Compression.ZipFile]::CreateFromDirectory($Staging, $TemporaryJar)
    if ([IO.File]::Exists($OutputFile)) {
        [IO.File]::Replace($TemporaryJar, $OutputFile, [NullString]::Value)
    } else {
        [IO.File]::Move($TemporaryJar, $OutputFile)
    }
    Write-Output $OutputFile
} finally {
    [IO.File]::Delete($TemporaryJar)
    $ResolvedStaging = (Resolve-Path -LiteralPath $Staging).ProviderPath
    $ResolvedOutput = (Resolve-Path -LiteralPath $OutputDirectory).ProviderPath
    if ([IO.Path]::GetDirectoryName($ResolvedStaging) -eq $ResolvedOutput -and
        [IO.Path]::GetFileName($ResolvedStaging) -eq "classes-$Token") {
        [IO.Directory]::Delete($ResolvedStaging, $true)
    }
}
