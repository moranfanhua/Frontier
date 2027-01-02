param(
    [ValidateSet("vscode", "vs", "rider")]
    [string]$Ide = "vscode",
    [switch]$Build,
    [string]$EngineDir = ""
)

$ErrorActionPreference = "Stop"
$ProjectRoot = $PSScriptRoot

# 1. Auto-discover .uproject
$uprojectFile = Get-ChildItem -Path $ProjectRoot -Filter "*.uproject" -File | Select-Object -First 1
if (-not $uprojectFile) {
    throw "No .uproject file found in $ProjectRoot."
}
$uprojectPath = $uprojectFile.FullName
$uprojectJson = [System.IO.File]::ReadAllText($uprojectPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
$engineAssoc  = [string]$uprojectJson.EngineAssociation
Write-Host "[Project] $($uprojectFile.Name) (EngineAssociation: $engineAssoc)" -ForegroundColor Cyan

& (Join-Path $ProjectRoot "setup-spine.ps1")

# 2. Auto-locate matching Unreal Engine installation
function Resolve-UnrealEngineDir([string]$Association) {
    # 2.1 Epic Launcher Manifests (supports custom install drives)
    $manifestDir = "C:\ProgramData\Epic\EpicGamesLauncher\Data\Manifests"
    if (Test-Path $manifestDir) {
        foreach ($item in Get-ChildItem $manifestDir -Filter "*.item" -ErrorAction SilentlyContinue) {
            try {
                $m = [System.IO.File]::ReadAllText($item.FullName, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
                if ($m.AppName -eq "UE_$Association" -and (Test-Path $m.InstallLocation)) {
                    return $m.InstallLocation
                }
            } catch {}
        }
    }

    # 2.2 LauncherInstalled.dat
    $dat = "C:\ProgramData\Epic\UnrealEngineLauncher\LauncherInstalled.dat"
    if (Test-Path $dat) {
        try {
            $j = [System.IO.File]::ReadAllText($dat, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
            $hit = $j.InstallationList | Where-Object { $_.AppName -eq "UE_$Association" } | Select-Object -First 1
            if ($hit -and (Test-Path $hit.InstallLocation)) { return $hit.InstallLocation }
        } catch {}
    }

    # 2.3 Windows Registry (installed releases & source builds)
    foreach ($reg in @(
        "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association",
        "HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine\$Association"
    )) {
        $p = Get-ItemProperty $reg -ErrorAction SilentlyContinue
        if ($p.InstalledDirectory -and (Test-Path $p.InstalledDirectory)) {
            return $p.InstalledDirectory.TrimEnd('\')
        }
    }
    $custom = Get-ItemProperty "HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds" -ErrorAction SilentlyContinue
    if ($custom -and $custom.PSObject.Properties[$Association]) {
        $dir = $custom.PSObject.Properties[$Association].Value
        if (Test-Path $dir) { return $dir.TrimEnd('\') }
    }

    return $null
}

if (-not $EngineDir) {
    $EngineDir = Resolve-UnrealEngineDir $engineAssoc
}
if (-not $EngineDir -or -not (Test-Path $EngineDir)) {
    throw "Unreal Engine $engineAssoc not found. Install it via Epic Games Launcher or pass -EngineDir."
}
Write-Host "[Engine]  $EngineDir" -ForegroundColor Cyan

# 3. Enable .githooks if present, and auto-bind clang-format if referenced
$hooksDir = Join-Path $ProjectRoot ".githooks"
if (Test-Path $hooksDir) {
    git -C $ProjectRoot config --local core.hooksPath .githooks
    $preCommit = Join-Path $hooksDir "pre-commit"
    $cfConfigKey = $null
    if (Test-Path $preCommit) {
        $m = [regex]::Match((Get-Content $preCommit -Raw), 'git config --local --get\s+([A-Za-z0-9._-]+clangFormat)')
        if ($m.Success) { $cfConfigKey = $m.Groups[1].Value }
    }

    $cf = Get-Command clang-format -ErrorAction SilentlyContinue
    if (-not $cf -and $cfConfigKey) {
        $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
        if (Test-Path $vswhere) {
            $vsPath = (& $vswhere -latest -property installationPath | Select-Object -First 1)
            if ($vsPath) {
                $candidate = Join-Path $vsPath "VC\Tools\Llvm\x64\bin\clang-format.exe"
                if (Test-Path $candidate) {
                    $cfPath = $candidate -replace '\\', '/'
                    git -C $ProjectRoot config --local $cfConfigKey $cfPath
                    Write-Host "[GitHook] Enabled .githooks and set $cfConfigKey = $cfPath" -ForegroundColor Green
                }
            }
        }
    } else {
        Write-Host "[GitHook] Enabled .githooks" -ForegroundColor Green
    }
}

# 4. Generate project files for the chosen IDE
$ubt = Join-Path $EngineDir "Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe"
if (-not (Test-Path $ubt)) { throw "UnrealBuildTool.exe not found: $ubt" }

$ubtArgs = @("-projectfiles", "-project=$uprojectPath", "-game", "-engine")
switch ($Ide) {
    "vscode" { $ubtArgs += "-vscode" }
    "rider"  { $ubtArgs += "-rider" }
    "vs"     { } # Visual Studio is the default
}

Write-Host "[UBT]     Generating $Ide project files..." -ForegroundColor Cyan
& $ubt @ubtArgs
if ($LASTEXITCODE -ne 0) { throw "Failed to generate project files (exit code $LASTEXITCODE)" }

# Auto-detect Editor target name (e.g. FrontierEditor)
$editorTargetFile = Get-ChildItem (Join-Path $ProjectRoot "Source") -Filter "*Editor.Target.cs" -ErrorAction SilentlyContinue | Select-Object -First 1
$editorTarget = if ($editorTargetFile) { $editorTargetFile.Name -replace '\.Target\.cs$', '' } else { "$($uprojectFile.BaseName)Editor" }

# 4.5 Post-process VS Code workspace: set default build task and F5 launch target
if ($Ide -eq "vscode") {
    $wsPath = Join-Path $ProjectRoot "$($uprojectFile.BaseName).code-workspace"
    if (Test-Path $wsPath) {
        $wsObj = [System.IO.File]::ReadAllText($wsPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
        $changed = $false

        $defaultBuildLabel = "$editorTarget Win64 Development Build"
        if ($wsObj.tasks -and $wsObj.tasks.tasks) {
            foreach ($t in $wsObj.tasks.tasks) {
                if ($t.label -eq $defaultBuildLabel) {
                    $t.group = [PSCustomObject]@{ kind = "build"; isDefault = $true }
                    $changed = $true
                    Write-Host "[VSCode]  Set default build task: $defaultBuildLabel" -ForegroundColor Green
                }
            }
        }

        $defaultLaunchName = "Launch $editorTarget (Development)"
        if ($wsObj.launch -and $wsObj.launch.configurations) {
            $preferred = @($wsObj.launch.configurations | Where-Object { $_.name -eq $defaultLaunchName })
            if ($preferred.Count -gt 0) {
                $others = @($wsObj.launch.configurations | Where-Object { $_.name -ne $defaultLaunchName })
                $wsObj.launch.configurations = @($preferred + $others)
                $changed = $true
                Write-Host "[VSCode]  Set default F5 launch: $defaultLaunchName" -ForegroundColor Green
            }
        }

        if ($changed) {
            $jsonOut = $wsObj | ConvertTo-Json -Depth 10
            [System.IO.File]::WriteAllText($wsPath, $jsonOut, (New-Object System.Text.UTF8Encoding($false)))
        }
    }
}

# 5. Optional: build Editor target
if ($Build) {
    if (-not $editorTargetFile) { throw "No *Editor.Target.cs found under Source/." }
    $buildBat = Join-Path $EngineDir "Engine\Build\BatchFiles\Build.bat"

    Write-Host "[Build]   Building $editorTarget (Win64 Development)..." -ForegroundColor Cyan
    & $buildBat $editorTarget Win64 Development "-Project=$uprojectPath" -WaitMutex -FromMsBuild
    if ($LASTEXITCODE -ne 0) { throw "Build failed (exit code $LASTEXITCODE)" }
}

Write-Host "`nDone!" -ForegroundColor Green
if ($Ide -eq "vscode") {
    $ws = Join-Path $ProjectRoot "$($uprojectFile.BaseName).code-workspace"
    Write-Host "Open workspace: code `"$ws`""
}
