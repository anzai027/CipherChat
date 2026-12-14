param([string]$Folder, [int]$Count)
$ErrorActionPreference='Stop'
$path=Join-Path $Folder 'resources.csv'
if(Test-Path $path){throw 'Existing report'}
for($i=0;$i -lt 1200;$i++){
    $processes=@(Get-CimInstance Win32_PerfFormattedData_PerfProc_Process -Filter "Name LIKE 'group_capacity%' OR Name LIKE 'cipherchat%' OR Name LIKE 'account_load%'")
    $disk=Get-CimInstance Win32_PerfFormattedData_PerfDisk_PhysicalDisk -Filter "Name='_Total'"
    $memory=Get-CimInstance Win32_OperatingSystem
    [pscustomobject]@{
        time=(Get-Date -Format o)
        freeKiB=$memory.FreePhysicalMemory
        totalKiB=$memory.TotalVisibleMemorySize
        diskRead=$disk.DiskReadBytesPersec
        diskWrite=$disk.DiskWriteBytesPersec
        processes=($processes.Name -join ',')
        ids=($processes.IDProcess -join ',')
        cpu=($processes.PercentProcessorTime -join ',')
        rss=($processes.WorkingSet -join ',')
        write=($processes.IOWriteBytesPersec -join ',')
    }|Export-Csv $path -Append -NoTypeInformation
    $summary=Join-Path $Folder 'summary.jsonl'
    if((Test-Path $summary) -and @(Get-Content $summary).Count -ge $Count){break}
    if((Test-Path $summary) -and (Get-Content $summary -Tail 1|ConvertFrom-Json).code -ne 0){break}
    Start-Sleep -Seconds 15
}
