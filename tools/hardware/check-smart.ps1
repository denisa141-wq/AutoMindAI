# Read-only SMART/health inventory. Run elevated for the most complete Windows data.
[CmdletBinding()]
param([string]$OutputPath = "smart-report.json")
$ErrorActionPreference = 'Stop'
$report = [ordered]@{
  generated_utc = (Get-Date).ToUniversalTime().ToString('o')
  computer = $env:COMPUTERNAME
  physical_disks = @()
  smartctl_available = $false
  smartctl_devices = @()
  notes = @()
}

$smartctl = Get-Command smartctl.exe -ErrorAction SilentlyContinue
if ($smartctl) {
  $report.smartctl_available = $true
  try {
    $scanText = (& $smartctl.Source --scan-open -j 2>$null | Out-String)
    $scanExitCode = $LASTEXITCODE
    if (-not [string]::IsNullOrWhiteSpace($scanText)) {
      $scan = $scanText | ConvertFrom-Json
      foreach ($device in @($scan.devices)) {
        if ([string]::IsNullOrWhiteSpace([string]$device.name)) { continue }
        $deviceArgs = @('-a', '-j', [string]$device.name)
        if (-not [string]::IsNullOrWhiteSpace([string]$device.type)) {
          $deviceArgs += @('-d', [string]$device.type)
        }
        $deviceText = (& $smartctl.Source @deviceArgs 2>$null | Out-String)
        $deviceExitCode = $LASTEXITCODE
        $deviceReport = $null
        if (-not [string]::IsNullOrWhiteSpace($deviceText)) {
          try { $deviceReport = $deviceText | ConvertFrom-Json }
          catch { $report.notes += "Could not parse smartctl JSON for $($device.name): $($_.Exception.Message)" }
        }
        $report.smartctl_devices += [ordered]@{
          name = [string]$device.name
          type = [string]$device.type
          protocol = [string]$device.protocol
          exit_status = $deviceExitCode
          smart_status_passed = if ($null -ne $deviceReport.smart_status) { $deviceReport.smart_status.passed } else { $null }
          temperature_c = if ($null -ne $deviceReport.temperature) { $deviceReport.temperature.current } elseif ($null -ne $deviceReport.nvme_smart_health_information_log) { $deviceReport.nvme_smart_health_information_log.temperature } else { $null }
          nvme_percentage_used = if ($null -ne $deviceReport.nvme_smart_health_information_log) { $deviceReport.nvme_smart_health_information_log.percentage_used } else { $null }
          power_on_hours = if ($null -ne $deviceReport.power_on_time) { $deviceReport.power_on_time.hours } else { $null }
          smartctl_json = $deviceReport
        }
      }
    } else {
      $report.notes += "smartctl --scan-open returned no JSON device list (exit $scanExitCode)."
    }
  } catch {
    $report.notes += "smartctl discovery failed: $($_.Exception.Message)"
  }
}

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
    } catch {
      $report.notes += "Reliability counters unavailable for $($disk.FriendlyName): $($_.Exception.Message)"
    }
    $report.physical_disks += $entry
  }
} catch {
  $report.notes += "Get-PhysicalDisk failed: $($_.Exception.Message)"
}
if (-not $report.physical_disks.Count -and -not $report.smartctl_devices.Count) {
  $report.notes += 'No physical disk or SMART data returned. This is not a successful SMART validation.'
}
$json = $report | ConvertTo-Json -Depth 20
$json | Set-Content -LiteralPath $OutputPath -Encoding utf8
Write-Output $json
