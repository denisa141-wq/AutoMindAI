# Проверка SMART на Windows

Запуск PowerShell от администратора: powershell -ExecutionPolicy Bypass -File tools/hardware/check-smart.ps1 -OutputPath smart-report.json.

Скрипт только читает сведения Get-PhysicalDisk и Get-StorageReliabilityCounter; при наличии smartmontools фиксирует доступность smartctl. Он не выполняет ремонт, сброс SMART или запись на диск. Отсутствие счётчиков не трактуется как исправное состояние. Для реальной приёмки нужны физические SATA и NVMe устройства, а также отчёт smartctl --scan-open для адаптеров/RAID, где Windows Storage API не раскрывает SMART.
