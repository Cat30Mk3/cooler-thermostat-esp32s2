param(
    [string]$Port = "COM7"
)

$project = Split-Path -Parent $PSScriptRoot
$python = Join-Path $env:USERPROFILE ".platformio\penv\Scripts\python.exe"

if (-not (Test-Path -LiteralPath $python)) {
    Write-Error "PlatformIO Python not found: $python"
    exit 1
}

Start-Process -FilePath $python -ArgumentList @("tools\serial_log.py", "--port", $Port) -WorkingDirectory $project
Write-Output "Serial logger started in a new window on $Port."
