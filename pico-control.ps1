param([switch]$Bootsel)
$ErrorActionPreference = 'Stop'
$ports = @(Get-CimInstance Win32_SerialPort | Where-Object {
    $_.PNPDeviceID -like 'USB\VID_2209&PID_0121&MI_01\*'
})
if ($ports.Count -ne 1) { throw "Expected one Pico DVD serial interface, found $($ports.Count)." }
$port = [System.IO.Ports.SerialPort]::new($ports[0].DeviceID, 115200)
$resetRequested = $false
try {
    $port.ReadTimeout = 3000
    $port.DtrEnable = $true
    $port.Open()
    $status = $port.ReadLine().Trim()
    if (!$status.StartsWith('PICO DVD ')) { throw 'Unexpected serial response.' }
    Write-Output $status
    if ($Bootsel) {
        # Changing the line coding invokes the SDK reset callback.
        $resetRequested = $true
        $port.BaudRate = 1200
    }
} catch {
    if (!$resetRequested -or $_.Exception.GetBaseException() -isnot [System.IO.IOException]) { throw }
} finally {
    try { $port.Dispose() } catch {
        if (!$resetRequested -or $_.Exception.GetBaseException() -isnot [System.IO.IOException]) { throw }
    }
}
