param([Parameter(Mandatory)][string]$RunFolder,[Parameter(Mandatory)][string]$SettingsFile)
$ErrorActionPreference='Stop'
. "$PSScriptRoot\binding-profile.ps1"
$config=Join-Path $RunFolder 'movie-configuration.json'
$manifest=Get-Content -LiteralPath (Join-Path $RunFolder 'manifest.json') -Raw|ConvertFrom-Json
if((Get-FileHash -LiteralPath $config).Hash -ne $manifest.MovieConfigurationSHA256){throw 'Configuration hash mismatch'}
$profile=Get-BindingProfile (Resolve-Path -LiteralPath $SettingsFile).ProviderPath
if($profile.Settings -ne (Get-Content -LiteralPath $config -Raw|ConvertFrom-Json).UserSettings.'gta_vc.set'){throw 'These settings do not match the original recording.'}
$profile|ConvertTo-Json|Out-File -LiteralPath (Join-Path $RunFolder 'binding-profile.json') -NoClobber -Encoding ascii
