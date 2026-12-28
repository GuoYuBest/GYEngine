[CmdletBinding()]
param(
    [Parameter(Mandatory, ParameterSetName = 'Level')] [ValidateNotNullOrEmpty()] [string]$Level,
    [Parameter(Mandatory, ParameterSetName = 'Project')] [ValidateNotNullOrEmpty()] [string]$Project,
    [string]$AssetManifest,
    [string]$OutputDirectory,
    [string]$ResultFile
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'PackageWindows.ps1') -GameLevel $Level -Project $Project -AssetManifest $AssetManifest -OutputDirectory $OutputDirectory -ResultFile $ResultFile
