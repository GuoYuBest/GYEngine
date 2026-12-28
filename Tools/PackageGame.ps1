[CmdletBinding()]
param(
    [Parameter(Mandatory)] [ValidateNotNullOrEmpty()] [string]$Level,
    [string]$OutputDirectory,
    [string]$ResultFile
)

$ErrorActionPreference = 'Stop'
& (Join-Path $PSScriptRoot 'PackageWindows.ps1') -GameLevel $Level -OutputDirectory $OutputDirectory -ResultFile $ResultFile
