param(
    [Parameter(Mandatory=$true)][string]$SdkRoot,
    [ValidateSet('x64', 'Win32')][string]$Platform = 'x64'
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $SdkRoot).ProviderPath
$project = Join-Path $PSScriptRoot 'foo_windows_smtc.vcxproj'
& msbuild.exe $project /m "/p:Configuration=Release" "/p:Platform=$Platform" "/p:Foobar2000SdkRoot=$root"
if ($LASTEXITCODE -ne 0) { throw "MSBuild failed with exit code $LASTEXITCODE" }

$folder = Join-Path $PSScriptRoot "dist\$Platform"
$dll = Join-Path $folder 'foo_windows_smtc.dll'
$zip = Join-Path $folder 'foo_windows_smtc.zip'
$component = Join-Path $folder 'foo_windows_smtc.fb2k-component'
Compress-Archive -LiteralPath $dll -DestinationPath $zip -Force
Move-Item -LiteralPath $zip -Destination $component -Force
Write-Output $component
