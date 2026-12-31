[CmdletBinding()]
param(
    [string]$OutputDirectory,
    [string]$GameLevel,
    [string]$Project,
    [string]$AssetManifest,
    [string]$ResultFile
)

$ErrorActionPreference = 'Stop'
$Repository = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$AssetProjectRoot = $Repository
$ProjectFile = $null
if ($Project) {
    if ($GameLevel) { throw 'Specify a project or an explicit startup level.' }
    $ProjectFile = Get-Item -LiteralPath $Project
    if ($ProjectFile.PSIsContainer -or $ProjectFile.Extension -ne '.gyproject' -or
        ($ProjectFile.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Select a regular .gyproject file.'
    }
    $AssetProjectRoot = $ProjectFile.Directory.FullName
}
$bGamePackage = [bool]($GameLevel -or $Project)
$DefaultCubeSource = $null
$DefaultCubeEntry = 'Content/EngineDefaults/x1_CubeMap.dds'
if (-not $OutputDirectory) {
    $OutputDirectory = Join-Path $AssetProjectRoot 'Saved/Packages'
}

function Get-ProjectAssetPath([string]$Name, [string]$RootName, [string]$SourceRoot = $AssetProjectRoot) {
    $Name = $Name.Replace('\', '/')
    $Parts = $Name -split '/'
    if (($RootName -and -not $Name.StartsWith("$RootName/", [StringComparison]::OrdinalIgnoreCase)) -or
        $Name -match '[:\x00-\x1f]' -or $Parts -contains '..' -or $Parts -contains '.' -or $Parts -contains '') {
        throw "Expected a project-relative asset file. Received '$Name'."
    }
    $Root = if ($RootName) { Join-Path $SourceRoot $RootName } else { $SourceRoot }
    $RootPrefix = $Root.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    $SourcePrefix = $SourceRoot.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    $File = Get-Item -LiteralPath (Join-Path $SourceRoot $Name)
    if ($File.PSIsContainer -or ($File.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        -not $File.FullName.StartsWith($RootPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Packaging requires a regular file. Received '$Name'."
    }
    for ($Directory = $File.Directory; $Directory; $Directory = $Directory.Parent) {
        if ($Directory.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Package path uses a symbolic link or junction: $Name"
        }
        if ($Directory.FullName -eq $Root) { break }
    }
    return $File.FullName.Substring($SourcePrefix.Length).Replace('\', '/')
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

function Get-LevelAssetPath([string]$LevelPath) {
    $LevelFile = Get-Item -LiteralPath $LevelPath
    $ContentPrefix = (Join-Path $AssetProjectRoot 'Content') + [IO.Path]::DirectorySeparatorChar
    if ($LevelFile.PSIsContainer -or $LevelFile.Extension -ne '.gylevel' -or
        -not $LevelFile.FullName.StartsWith($ContentPrefix, [StringComparison]::OrdinalIgnoreCase)) {
        throw 'Select a saved .gylevel file inside this project Content directory.'
    }
    return Get-ProjectAssetPath ('Content/' + $LevelFile.FullName.Substring($ContentPrefix.Length)) 'Content'
}

function Invoke-ProjectCooker([string]$Description, [scriptblock]$Arguments) {
    $Receipt = Join-Path ([IO.Path]::GetTempPath()) ('GYGameAssets-' + [Guid]::NewGuid().ToString('N') + '.txt')
    $Diagnostics = "$Receipt.err"
    try {
        $CommandLine = & $Arguments $Receipt
        $Process = Start-Process -FilePath $Cooker -ArgumentList $CommandLine -WorkingDirectory $Repository `
            -RedirectStandardError $Diagnostics -WindowStyle Hidden -Wait -PassThru
        if ($Process.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $Receipt -PathType Leaf)) {
            $Reason = Get-Content -LiteralPath $Diagnostics -Raw -Encoding UTF8
            throw "$Description failed. $Reason"
        }
        Get-Content -LiteralPath $Receipt -Encoding UTF8
    } finally {
        foreach ($TemporaryFile in @($Receipt, $Diagnostics)) {
            if (Test-Path -LiteralPath $TemporaryFile) { Remove-Item -LiteralPath $TemporaryFile }
        }
    }
}

function Add-PackageBytes($Archive, [string]$Name, [byte[]]$Bytes) {
    $Entry = $Archive.CreateEntry($Name).Open()
    try {
        $Entry.Write($Bytes, 0, $Bytes.Length)
    } finally {
        $Entry.Dispose()
    }
}

if ($bGamePackage -and $ResultFile -and (Test-Path -LiteralPath $ResultFile)) {
    throw 'The packaging result file already exists.'
}
$GameScriptBytes = $null
$GameInputBytes = $null
if ($ProjectFile -and (Test-Path -LiteralPath (Join-Path $AssetProjectRoot 'tsconfig.json'))) {
    $ScriptSnapshot = Join-Path ([IO.Path]::GetTempPath()) ('GYGameScript-' + [Guid]::NewGuid().ToString('N') + '.js')
    try {
        $null = & (Join-Path $PSScriptRoot 'BuildGameScripts.ps1') -Project $ProjectFile.FullName -OutputFile $ScriptSnapshot
        $GameScriptBytes = [IO.File]::ReadAllBytes($ScriptSnapshot)
    } finally {
        if (Test-Path -LiteralPath $ScriptSnapshot -PathType Leaf) { Remove-Item -LiteralPath $ScriptSnapshot }
    }
}
$GameAssetPath = if ($GameLevel) { Get-LevelAssetPath $GameLevel } else { $null }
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
if ($bGamePackage) {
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

$ShaderAssets = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
$GameRenderPipeline = 'forward'
if ($bGamePackage) {
    $CookOptions = $ReleaseOptions + '-p:GYPackageCook=true'
    $CookProperties = Get-BuildProperties $CookOptions
    Invoke-PackageBuild $CookOptions
    $Cooker = Join-Path $CookProperties.GYBinariesDir 'GYEngine.exe'
    $InputActionsFile = Join-Path $AssetProjectRoot 'InputActions.txt'
    if (Test-Path -LiteralPath $InputActionsFile) {
        $null = Get-ProjectAssetPath 'InputActions.txt'
        if ((Get-Item -LiteralPath $InputActionsFile).Length -gt 16KB) {
            throw 'InputActions.txt exceeds 16 KiB.'
        }
        $GameInputBytes = [IO.File]::ReadAllBytes($InputActionsFile)
        $InputSnapshot = Join-Path ([IO.Path]::GetTempPath()) ('GYInputActions-' + [Guid]::NewGuid().ToString('N') + '.txt')
        try {
            [IO.File]::WriteAllBytes($InputSnapshot, $GameInputBytes)
            $null = Invoke-ProjectCooker 'Validating project input actions' {
                param($Receipt)
                '--validate-input-actions "{0}" "{1}"' -f $InputSnapshot, $Receipt
            }
        } finally {
            if (Test-Path -LiteralPath $InputSnapshot -PathType Leaf) { Remove-Item -LiteralPath $InputSnapshot }
        }
    }
    if ($ProjectFile) {
        $Launch = @(Invoke-ProjectCooker 'Reading project startup settings' {
            param($Receipt)
            '--get-project-launch "{0}" "{1}"' -f $ProjectFile.FullName, $Receipt
        })
        if ($Launch.Count -ne 2 -or $Launch[1] -cnotin @('forward', 'deferred')) {
            throw 'Expected a project startup level and a supported render pipeline.'
        }
        $GameAssetPath = Get-LevelAssetPath $Launch[0]
        $GameRenderPipeline = $Launch[1]
    }
    $GameAssetManifest = Join-Path $AssetProjectRoot 'GameAssets.txt'
    $Manifests = @()
    if ($ProjectFile -and (Test-Path -LiteralPath $GameAssetManifest)) {
        $null = Get-ProjectAssetPath 'GameAssets.txt'
        $Manifests += $GameAssetManifest
    }
    if ($AssetManifest) {
        $Manifests += $AssetManifest
    }
    $ExplicitAssets = @($Manifests | ForEach-Object {
        Get-Content -LiteralPath $_ -Encoding UTF8 | ForEach-Object {
            $Line = $_.Trim()
            if ($Line -and -not $Line.StartsWith('#')) { Get-ProjectAssetPath $Line 'Content' }
        }
    })
    $Assets = [Collections.Generic.HashSet[string]]::new([StringComparer]::OrdinalIgnoreCase)
    foreach ($Path in $ExplicitAssets) { $null = $Assets.Add($Path) }
    $Levels = @($GameAssetPath) + @($ExplicitAssets | Where-Object { $_ -like '*.gylevel' -and $_ -ne $GameAssetPath })
    foreach ($Level in $Levels | Sort-Object -Unique) {
        $Names = Invoke-ProjectCooker "Dependency export for $Level" {
            param($Receipt)
            $Request = '--list-game-dependencies "{0}" "{1}"' -f (Join-Path $AssetProjectRoot $Level), $Receipt
            if ($ProjectFile) { $Request += ' --project "{0}"' -f $ProjectFile.FullName }
            $Request
        }
        foreach ($Name in $Names) {
            if ($Name -ceq '@EngineDefault:x1_CubeMap') {
                $DefaultCubeSource = Get-ProjectAssetPath 'Content/Texture/x1_CubeMap.dds' 'Content' $Repository
            } elseif ($Name -like 'Content/*') {
                $null = $Assets.Add((Get-ProjectAssetPath $Name 'Content'))
            } elseif ($Name -match '\.(dds|inl)$') {
                $null = $Assets.Add((Get-ProjectAssetPath $Name))
            } else {
                throw "Unexpected exported dependency: $Name"
            }
        }
        if (-not $Assets.Contains($Level)) { throw "Dependency export omitted $Level." }
    }
    if ($DefaultCubeSource) {
        foreach ($Name in $Assets) {
            if ($Name -eq $DefaultCubeEntry -or
                $DefaultCubeEntry.StartsWith("$Name/", [StringComparison]::OrdinalIgnoreCase) -or
                $Name.StartsWith("$DefaultCubeEntry/", [StringComparison]::OrdinalIgnoreCase)) {
                throw "Project dependency conflicts with the engine default cubemap: $Name"
            }
        }
    }

    $ShaderQueue = [Collections.Generic.Queue[string]]::new()
    foreach ($Root in Get-Content -LiteralPath (Join-Path $PSScriptRoot 'GameShaderRoots.txt')) { $ShaderQueue.Enqueue($Root) }
    while ($ShaderQueue.Count) {
        $Shader = Get-ProjectAssetPath ($ShaderQueue.Dequeue()) 'Shaders' $Repository
        if ($ShaderAssets.Add($Shader)) {
            if (-not $Assets.Add($Shader)) { throw "Project dependency conflicts with an engine shader: $Shader" }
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
$PackageName = if ($ProjectFile) { 'GYGame-' + $ProjectFile.BaseName } `
    elseif ($GameAssetPath) { 'GYGame-' + [IO.Path]::GetFileNameWithoutExtension($GameAssetPath) } else { 'GYEngine' }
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
            $SourceRoot = if ($ShaderAssets.Contains($Name)) { $Repository } else { $AssetProjectRoot }
            $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, (Join-Path $SourceRoot $Name), $Name)
        }
        if ($DefaultCubeSource) {
            $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, (Join-Path $Repository $DefaultCubeSource), $DefaultCubeEntry)
        }
        if ($GameAssetPath) {
            if ($null -ne $GameScriptBytes) {
                Add-PackageBytes $Archive 'Scripts/Game.js' $GameScriptBytes
            }
            if ($null -ne $GameInputBytes) {
                Add-PackageBytes $Archive 'InputActions.txt' $GameInputBytes
            }
            $StartupBytes = [Text.Encoding]::UTF8.GetBytes("$GameAssetPath`n$GameRenderPipeline`n")
            Add-PackageBytes $Archive 'GameStartup.txt' $StartupBytes
        } else {
            $EditorTools = @('Tools/BakeIndoorCorner.py', 'Tools/BuildGameScripts.ps1', 'Tools/GenerateGameSolution.ps1',
                'Tools/TypeScript/tsconfig.json', 'Tools/TypeScript/engine.d.ts', 'Tools/TypeScript/main.ts')
            foreach ($Tool in $EditorTools) {
                $null = [System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($Archive, (Join-Path $Repository $Tool), $Tool)
            }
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
