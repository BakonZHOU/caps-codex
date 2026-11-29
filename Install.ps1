param([switch]$InstallHere)
$ErrorActionPreference = 'Stop'
$codex = Get-Command codex -ErrorAction Stop
$version = '0.3.2'
$target = if ($InstallHere) { $PSScriptRoot } else { Join-Path $env:LOCALAPPDATA "CapsCodex/marketplaces/$version" }
if ([IO.Path]::GetFullPath($target) -ne [IO.Path]::GetFullPath($PSScriptRoot)) {
    New-Item -ItemType Directory -Path $target -Force | Out-Null
    $catalog = Join-Path $target '.agents/plugins'
    New-Item -ItemType Directory -Path $catalog -Force | Out-Null
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot '.agents/plugins/marketplace.json') -Destination (Join-Path $catalog 'marketplace.json') -Force
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'plugin') -Destination $target -Recurse -Force
}
& $codex.Source plugin marketplace add $target
if ($LASTEXITCODE -ne 0) { throw 'Codex could not add the local plugin marketplace.' }
& $codex.Source plugin add caps-codex@caps-codex-local
if ($LASTEXITCODE -ne 0) { throw 'Codex could not install the plugin.' }
Write-Output 'Installed CapsCodex. No startup task, service, or tray application was created.'
Write-Output 'Restart Codex, then review the 8 CapsCodex hooks in Settings > Hooks (CLI: /hooks).'
Write-Output 'The native controller starts when Codex connects the enabled local MCP plugin and exits when its connections close.'
