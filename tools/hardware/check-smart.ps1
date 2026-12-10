# Read-only SMART/health inventory. Run elevated for the most complete Windows data.
[CmdletBinding()]
param([string]$OutputPath = "smart-report.json")
$ErrorActionPreference = 'Stop'
$report = [ordered]@{
  generated_utc = (Get-Date).ToUniversalTime().ToString('o')
  computer = $env:COMPUTERNAME
  physical_disks = @()
  smartctl_available = $false
  notes = @()
}

$smartctl = Get-Command smartctl.exe -ErrorAction SilentlyContinue
if ($smartctl) { $report.smartctl_available = $true }
try {
  $disks = Get-PhysicalDisk -ErrorAction Stop
  foreach ($disk in $disks) {
    $entry = [ordered]@{
      friendly_name = $disk.FriendlyName
      serial_number = $disk.SerialNumber
      media_type = [string]$disk.MediaType
      bus_type = [string]$disk.BusType
      size_bytes = [uint64]$disk.Size
      health_status = [string]$disk.HealthStatus
      operational_status = @($disk.OperationalStatus | ForEach-Object { [string]$_ })
      reliability = $null
      smartctl = $null
    }
    try {
      $reliability = $disk | Get-StorageReliabilityCounter -ErrorAction Stop
      $entry.reliability = [ordered]@{
        temperature_c = $reliability.Temperature
        wear_percent = $reliability.Wear
        read_errors_uncorrected = $reliability.ReadErrorsUncorrected
        write_errors_uncorrected = $reliability.WriteErrorsUncorrected
        power_on_hours = $reliability.PowerOnHours
      }
    } catch { $report.notes += "Reliability counters unavailable for $($disk.FriendlyName): $($_.Exception.Message)" }
    if ($smartctl) {
      $entry.smartctl_scan = @(& $smartctl.Source --scan-open 2>$null)
      if ($LASTEXITCODE -ne 0) {
        $report.notes += "smartctl --scan-open failed for this host"
      }
    }
    $report.physical_disks += $entry
  }
} catch {
  $report.notes += "Get-PhysicalDisk failed: $($_.Exception.Message)"
}
if (-not $report.physical_disks.Count) { $report.notes += 'No physical disk data returned. This is not a successful SMART validation.' }
$json = $report | ConvertTo-Json -Depth 12
$json | Set-Content -LiteralPath $OutputPath -Encoding utf8
Write-Output $json
