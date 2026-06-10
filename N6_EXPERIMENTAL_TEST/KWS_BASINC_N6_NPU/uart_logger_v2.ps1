# V2 UART logger: StreamWriter + ReadExisting (byte-based, daha az packet loss)
# Kullanım: powershell -File uart_logger_v2.ps1 -LogFile <path>
param([string]$LogFile = "uart.log")
Remove-Item $LogFile -Force -ErrorAction SilentlyContinue
$port = New-Object System.IO.Ports.SerialPort 'COM9',209700,'None',8,'One'
$port.ReadTimeout = 100
$port.Open()
$writer = New-Object System.IO.StreamWriter($LogFile)
$writer.AutoFlush = $true
$writer.WriteLine("[LOGGER START $(Get-Date -Format 'HH:mm:ss')]")
try {
    while ($true) {
        if ($port.BytesToRead -gt 0) {
            $data = $port.ReadExisting()
            if ($data.Length -gt 0) { $writer.Write($data) }
        } else {
            Start-Sleep -Milliseconds 20
        }
    }
} finally {
    $writer.Close()
    $port.Close()
}
