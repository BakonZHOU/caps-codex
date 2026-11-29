$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$version = (Get-Content -LiteralPath "$root/plugin/.codex-plugin/plugin.json" -Raw | ConvertFrom-Json).version
$output = Join-Path $root "dist/CapsCodex-$version-win-x64.zip"
New-Item -ItemType Directory -Path "$root/dist" -Force | Out-Null
Add-Type -AssemblyName System.IO.Compression
$stream = [IO.File]::Open($output, [IO.FileMode]::Create)
try {
    $zip = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
    try {
        $files = @('Install.ps1', 'Uninstall.ps1', 'README.md', 'LICENSE', 'verification.md', '.agents/plugins/marketplace.json')
        $files += Get-ChildItem -LiteralPath "$root/plugin", "$root/docs" -Recurse -File -Force | ForEach-Object { [IO.Path]::GetRelativePath($root, $_.FullName) }
        foreach ($relative in $files) {
            $entry = $zip.CreateEntry($relative.Replace('\', '/'))
            $destination = $entry.Open()
            $source = [IO.File]::OpenRead((Join-Path $root $relative))
            try { $source.CopyTo($destination) } finally { $source.Dispose(); $destination.Dispose() }
        }
    } finally { $zip.Dispose() }
} finally { $stream.Dispose() }
Write-Output $output
