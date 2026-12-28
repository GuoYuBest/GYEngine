[CmdletBinding()]
param(
    [string]$OutputDirectory,
    [string]$GameLevel,
    [string]$AssetManifest,
    [string]$ResultFile
)

$ErrorActionPreference = 'Stop'
$Repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $Repository 'Saved/Packages'
}

function Get-ProjectAssetPath([string]$Name, [string]$RootName) {
    $Name = $Name.Replace('\', '/')
    $Parts = $Name -split '/'
    if (($RootName -and -not $Name.StartsWith("$RootName/", [StringComparison]::OrdinalIgnoreCase)) -or
        $Name -match '[:\x00-\x1f]' -or $Parts -contains '..' -or $Parts -contains '.' -or $Parts -contains '') {
        throw "Expected a project-relative asset file. Received '$Name'."
    }
    $Root = if ($RootName) { Join-Path $Repository $RootName } else { $Repository }
    $File = Get-Item -LiteralPath (Join-Path $Repository $Name)
    if ($File.PSIsContainer -or ($File.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        -not $File.FullName.StartsWith($Root + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Packaging requires a regular file. Received '$Name'."
    }
    for ($Directory = $File.Directory; $Directory; $Directory = $Directory.Parent) {
        if ($Directory.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Package path uses a symbolic link or junction: $Name"
        }
        if ($Directory.FullName -eq $Root) { break }
    }
    return $File.FullName.Substring($Repository.Length + 1).Replace('\', '/')
}

function Get-BuildProperties([string[]]$Options) {
    $Info = & $MSBuild $EngineProject -nologo @Options '-getProperty:GYBinariesDir,VCInstallDir,PlatformToolset'
    if ($LASTEXITCODE -ne 0) {
        throw 'Could not evaluate the Release project. MSBuild 17.8 or later is required.'
    }
    return (($Info -join "`n") | ConvertFrom-Json).Properties
}

function Invoke-PackageBuild([string[]]$Options) {
    & $MSBuild (Join-Path $Repository 'GYEngine.sln') -m -nologo @Options -verbosity:minimal | Out-Host
    if ($LASTEXITCODE -ne 0) {
        throw "Release build failed (MSBuild exit code $LASTEXITCODE)."
    }
}

$GameAssetPath = $null
$ExplicitAssets = @()
if ($GameLevel) {
    $LevelFile = Get-Item -LiteralPath $GameLevel
    $ContentPrefix = (Join-Path $Repository 'Content') + [IO.Path]::DirectorySeparatorChar
    if ($LevelFile.PSIsContainer -or $LevelFile.Extension -ne '.gylevel' -or
        -not $LevelFile.FullName.StartsWith($ContentPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Select a saved .gylevel file inside this project Content directory.'
    }
    $GameAssetPath = Get-ProjectAssetPath ('Content/' + $LevelFile.FullName.Substring($ContentPrefix.Length)) 'Content'
    if ($ResultFile -and (Test-Path -LiteralPath $ResultFile)) {
        throw 'The packaging result file already exists.'
    }
    if ($AssetManifest) {
        $ExplicitAssets = @(Get-Content -LiteralPath $AssetManifest -Encoding UTF8 | ForEach-Object {
            $Line = $_.Trim()
            if ($Line -and -not $Line.StartsWith('#')) { Get-ProjectAssetPath $Line 'Content' }
        })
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

$ReleaseOptions = @('-p:Configuration=Release;Platform=x64')
$BuildOptions = $ReleaseOptions
if ($GameAssetPath) {
    $BuildOptions += '-p:GYPackageGame=true'
}
$EngineProject = Join-Path $Repository 'Source/GYEngine/GYEngine.vcxproj'
$Properties = Get-BuildProperties $BuildOptions
$RedistVersionFile = Join-Path $Properties.VCInstallDir 'Auxiliary/Build/Microsoft.VCRedistVersion.default.txt'
$RedistVersion = (Get-Content -LiteralPath $RedistVersionFile -Raw).Trim()
$CrtFolder = 'Redist/MSVC/{0}/x64/Microsoft.VC{1}.CRT' -f $RedistVersion, $Properties.PlatformToolset.TrimStart('v')
$CrtFiles = @(Get-ChildItem -LiteralPath (Join-Path $Properties.VCInstallDir $CrtFolder) -Filter '*.dll' -File)
if (-not $CrtFiles.Count) {
    throw 'No x64 C++ redistributable DLLs were found in this Visual Studio installation.'
}

if ($GameAssetPath) {
    $CookOptions = $ReleaseOptions + '-p:GYPackageCook=true'
    $CookProperties = Get-BuildProperties $CookOptions
    Invoke-PackageBuild $CookOptions
    $Cooker = Join-Path $CookProperties.GYBinariesDir 'GYEngine.exe'
    $Assets = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($Path in $ExplicitAssets) { $null = $Assets.Add($Path) }
    $Levels = @($GameAssetPath) + @($ExplicitAssets | Where-Object { $_ -like '*.gylevel' -and $_ -ne $GameAssetPath })
    foreach ($Level in $Levels | Sort-Object -Unique) {
        $Receipt = Join-Path ([IO.Path]::GetTempPath()) ('GYGameAssets-' + [Guid]::NewGuid().ToString('N') + '.txt')
        $Diagnostics = "$Receipt.err"
        try {
            $LevelPath = Join-Path $Repository $Level
            $Process = Start-Process -FilePath $Cooker -ArgumentList ('--list-game-dependencies "{0}" "{1}"' -f $LevelPath, $Receipt) `
                -WorkingDirectory $Repository -RedirectStandardError $Diagnostics -WindowStyle Hidden -Wait -PassThru
            if ($Process.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $Receipt -PathType Leaf)) {
                $Reason = Get-Content -LiteralPath $Diagnostics -Raw -Encoding UTF8
                throw "Cannot collect dependencies for $Level. $Reason"
            }
            foreach ($Name in Get-Content -LiteralPath $Receipt -Encoding UTF8) {
                if ($Name -like 'Content/*') {
                    $null = $Assets.Add((Get-ProjectAssetPath $Name 'Content'))
                } elseif ($Name -match '\.(dds|inl)$') {
                    # Authored indoor bakes can reference files anywhere inside the project.
                    $null = $Assets.Add((Get-ProjectAssetPath $Name))
                } else {
                    throw "Unexpected exported dependency: $Name"
                }
            }
            if (-not $Assets.Contains($Level)) { throw "Dependency export omitted $Level." }
        } finally {
            foreach ($TemporaryFile in @($Receipt, $Diagnostics)) {
                if (Test-Path -LiteralPath $TemporaryFile) { Remove-Item -LiteralPath $TemporaryFile }
            }
        }
    }

    $ShaderQueue = [Collections.Generic.Queue[string]]::new()
    foreach ($Root in Get-Content -LiteralPath (Join-Path $PSScriptRoot 'GameShaderRoots.txt')) { $ShaderQueue.Enqueue($Root) }
    while ($ShaderQueue.Count) {
        $Shader = Get-ProjectAssetPath ($ShaderQueue.Dequeue()) 'Shaders'
        if ($Assets.Add($Shader)) {
            $ShaderDirectory = $Shader.Substring(0, $Shader.LastIndexOf('/'))
            foreach ($Match in Select-String -LiteralPath (Join-Path $Repository $Shader) -Pattern '^\s*#\s*include\s+"([^"]+)"') {
                $ShaderQueue.Enqueue($ShaderDirectory + '/' + $Match.Matches[0].Groups[1].Value)
            }
        }
    }
} else {
    $Git = (Get-Command git -CommandType Application | Select-Object -First 1).Source
    $PreviousEncoding = [Console]::OutputEncoding
    try {
        [Console]::OutputEncoding = [Text.UTF8Encoding]::new($false)
        $Assets = & $Git -C $Repository -c core.quotepath=false ls-files -- Content Shaders
        if ($LASTEXITCODE -ne 0 -or -not $Assets) {
            throw 'Could not list the tracked Content and Shaders files.'
        }
    } finally {
        [Console]::OutputEncoding = $PreviousEncoding
    }
}

Invoke-PackageBuild $BuildOptions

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
        foreach ($Name in $Assets | Sort-Object) {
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
            $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, (Join-Path $PSScriptRoot 'PackageNotices.txt'), 'EditorNotices.txt')
        }
        $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, (Join-Path $PSScriptRoot 'PackageRuntimeNotices.txt'), 'ThirdPartyNotices.txt')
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
