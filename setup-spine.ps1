$ErrorActionPreference = "Stop"
$revision = "a58210a5f2e4230ddf3a4286b3161d23ba773af0"
$plugin = Join-Path $PSScriptRoot "Plugins/SpinePlugin"
if (Test-Path "$plugin/SpinePlugin.uplugin") {
    if (!(Test-Path "$plugin/Source/SpinePlugin/Public/spine-cpp/include/spine/spine.h")) {
        throw "Incomplete SpinePlugin at $plugin"
    }
    return
}
if (Test-Path $plugin) { throw "Check existing directory $plugin before installing SpinePlugin." }

$source = Join-Path $PSScriptRoot "Intermediate/Spine-$revision"
function Invoke-SpineGit {
    git -C $source @args
    if ($LASTEXITCODE -ne 0) { throw "Spine checkout failed" }
}
New-Item -ItemType Directory -Path $source -Force | Out-Null
Invoke-SpineGit init -q
Invoke-SpineGit sparse-checkout set spine-ue/Plugins spine-cpp/include spine-cpp/src
Invoke-SpineGit fetch --filter=blob:none --depth=1 https://github.com/EsotericSoftware/spine-runtimes.git $revision
Invoke-SpineGit checkout --detach $revision
$staged = "$source/spine-ue/Plugins/SpinePlugin"
$cpp = "$staged/Source/SpinePlugin/Public/spine-cpp"
New-Item -ItemType Directory -Path $cpp -Force | Out-Null
Copy-Item "$source/spine-cpp/include","$source/spine-cpp/src" $cpp -Recurse -Force
Copy-Item "$source/spine-ue/LICENSE" $staged -Force
New-Item -ItemType Directory -Path "$PSScriptRoot/Plugins" -Force | Out-Null
Copy-Item $staged $plugin -Recurse
