[CmdletBinding()]
param(
    [Parameter(Mandatory)] [ValidateNotNullOrEmpty()] [string]$Level,
    [string]$AssetManifest,
    [string]$OutputDirectory,
    [string]$ResultFile
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'PackageWindows.ps1') -GameLevel $Level -AssetManifest $AssetManifest -OutputDirectory $OutputDirectory -ResultFile $ResultFile
