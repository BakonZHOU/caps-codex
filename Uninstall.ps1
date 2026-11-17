$ErrorActionPreference = 'Stop'
$codex = Get-Command codex -ErrorAction Stop
& $codex.Source plugin remove caps-codex@caps-codex-local
if ($LASTEXITCODE -ne 0) { throw 'Codex could not remove CapsCodex.' }
& $codex.Source plugin marketplace remove caps-codex-local
if ($LASTEXITCODE -ne 0) { Write-Warning 'Plugin removed. The marketplace source may already be absent.' }
Write-Output 'CapsCodex removed. Close its active Codex connections/restart Codex to stop a previously loaded instance.'
Write-Output 'Downloaded files were preserved; the plugin did not create log files or a Windows startup entry.'
