[CmdletBinding()]
param(
    [string]$OutputDirectory,
    [string]$GameLevel,
    [string]$ResultFile
)

$ErrorActionPreference = 'Stop'
$Repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $Repository 'Saved/Packages'
}

$GameAssetPath = $null
if ($GameLevel) {
    $LevelFile = Get-Item -LiteralPath $GameLevel
    $ContentRoot = Get-Item -LiteralPath (Join-Path $Repository 'Content')
    $ContentPrefix = $ContentRoot.FullName + [IO.Path]::DirectorySeparatorChar
    if ($LevelFile.PSIsContainer -or $LevelFile.Extension -ne '.gylevel' -or
        -not $LevelFile.FullName.StartsWith($ContentPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Select a saved .gylevel file inside this project Content directory.'
    }
    if ($LevelFile.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw 'The startup Level cannot be a symbolic link.'
    }
    for ($Directory = $LevelFile.Directory; $Directory; $Directory = $Directory.Parent) {
        if ($Directory.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw 'The startup Level path cannot use a symbolic link or junction.'
        }
        if ($Directory.FullName -eq $ContentRoot.FullName) { break }
    }
    $GameAssetPath = 'Content/' + $LevelFile.FullName.Substring($ContentPrefix.Length).Replace('\', '/')
    if ($ResultFile -and (Test-Path -LiteralPath $ResultFile)) {
        throw 'The packaging result file already exists.'
    }
}
$VsWhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (-not (Test-Path -LiteralPath $VsWhere -PathType Leaf)) {
    throw 'Install Visual Studio or Build Tools with the C++ desktop workload.'
}

$MSBuild = & $VsWhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find 'MSBuild\Current\Bin\amd64\MSBuild.exe' | Select-Object -First 1
if ($LASTEXITCODE -ne 0 -or -not $MSBuild) {
    throw 'Could not find x64 MSBuild with the MSVC x64 toolchain.'
}

$BuildOptions = @('-p:Configuration=Release;Platform=x64')
if ($GameAssetPath) {
    $BuildOptions += '-p:GYPackageGame=true'
}
$EngineProject = Join-Path $Repository 'Source/GYEngine/GYEngine.vcxproj'
$ProjectInfo = & $MSBuild $EngineProject -nologo @BuildOptions '-getProperty:GYBinariesDir,VCInstallDir,PlatformToolset'
if ($LASTEXITCODE -ne 0) {
    throw 'Could not evaluate the Release project. MSBuild 17.8 or later is required.'
}
$Properties = (($ProjectInfo -join "`n") | ConvertFrom-Json).Properties
$RedistVersionFile = Join-Path $Properties.VCInstallDir 'Auxiliary/Build/Microsoft.VCRedistVersion.default.txt'
$RedistVersion = (Get-Content -LiteralPath $RedistVersionFile -Raw).Trim()
$CrtFolder = 'Redist/MSVC/{0}/x64/Microsoft.VC{1}.CRT' -f $RedistVersion, $Properties.PlatformToolset.TrimStart('v')
$CrtFiles = @(Get-ChildItem -LiteralPath (Join-Path $Properties.VCInstallDir $CrtFolder) -Filter '*.dll' -File)
if (-not $CrtFiles.Count) {
    throw 'No x64 C++ redistributable DLLs were found in this Visual Studio installation.'
}

$Git = (Get-Command git -CommandType Application | Select-Object -First 1).Source
$PreviousEncoding = [Console]::OutputEncoding
try {
    [Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
    $Assets = & $Git -C $Repository -c core.quotepath=false ls-files -- Content Shaders
    if ($LASTEXITCODE -ne 0 -or -not $Assets) {
        throw 'Could not list the tracked Content and Shaders files.'
    }
} finally {
    [Console]::OutputEncoding = $PreviousEncoding
}

& $MSBuild (Join-Path $Repository 'GYEngine.sln') -m -nologo @BuildOptions -verbosity:minimal | Out-Host
if ($LASTEXITCODE -ne 0) {
    throw "Release build failed (MSBuild exit code $LASTEXITCODE)."
}

Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$PackageDirectory = New-Item -ItemType Directory -Path $OutputDirectory -Force
$PackageName = if ($GameAssetPath) { 'GYGame-' + $LevelFile.BaseName } else { 'GYEngine' }
$Package = Join-Path $PackageDirectory.FullName ('{0}-Win64-{1}.zip' -f $PackageName, (Get-Date -Format 'yyyyMMdd-HHmmssfff'))
$TemporaryPackage = "$Package.$([Guid]::NewGuid().ToString('N')).partial"
try {
    $Archive = [System.IO.Compression.ZipFile]::Open($TemporaryPackage, [System.IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($Name in @('GYEngine.exe', 'GYMeshImportExportTool.dll', 'libfbxsdk.dll')) {
            $File = Join-Path $Properties.GYBinariesDir $Name
            $EntryName = if ($GameAssetPath -and $Name -eq 'GYEngine.exe') { 'GYGame.exe' } else { $Name }
            $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, $File, $EntryName)
        }
        foreach ($File in $CrtFiles) {
            $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, $File.FullName, $File.Name)
        }
        if ($GameAssetPath) {
            $Assets = @($Assets | Where-Object { $_ -notlike '*.gylevel' }) + $GameAssetPath
        }
        foreach ($Name in $Assets) {
            $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, (Join-Path $Repository $Name), $Name)
        }
        if ($GameAssetPath) {
            $Startup = $Archive.CreateEntry('GameStartup.txt').Open()
            try {
                $StartupBytes = [Text.Encoding]::UTF8.GetBytes($GameAssetPath + "`n")
                $Startup.Write($StartupBytes, 0, $StartupBytes.Length)
            } finally {
                $Startup.Dispose()
            }
        } else {
            $BakeTool = 'Tools/BakeIndoorCorner.py'
            $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, (Join-Path $Repository $BakeTool), $BakeTool)
        }
        $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, (Join-Path $PSScriptRoot 'PackageNotices.txt'), 'ThirdPartyNotices.txt')
    } finally {
        $Archive.Dispose()
    }
    Move-Item -LiteralPath $TemporaryPackage -Destination $Package
} finally {
    if (Test-Path -LiteralPath $TemporaryPackage) {
        Remove-Item -LiteralPath $TemporaryPackage
    }
}

if ($ResultFile) {
    [IO.File]::WriteAllText($ResultFile, $Package, [Text.UTF8Encoding]::new($false))
}
Write-Output $Package
