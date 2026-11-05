#Click Start, type PowerShell, and open Windows PowerShell.
#Go to the project folder. Use quotes because the path has spaces:
#
#Start the logger. The .\ before the script name is required. Without it, PowerShell does not run a script from the current folder:
#
#A new console window titled with the logger should open. In that window, type :log on to start the log file.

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
    