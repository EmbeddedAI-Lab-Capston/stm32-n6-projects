# Standalone UART logger: COM9 @ 209700 -> uart.log (append mode)
param([string]$LogFile = "d:\kodlama\Stm32Workplace\N6_EXPERIMENTAL_TEST\uart.log")
Remove-Item $LogFile -Force -ErrorAction SilentlyContinue
$port = New-Object System.IO.Ports.SerialPort 'COM9',209700,'None',8,'One'
$port.ReadTimeout = 500
$port.Open()
Add-Content -Path $LogFile -Value "[LOGGER START $(Get-Date -Format 'HH:mm:ss')]"
try {
    while ($true) {
        try {
            $line = $port.ReadLine()
            Add-Content -Path $LogFile -Value $line
        } catch {
            Start-Sleep -Milliseconds 50
        }
    }
} finally {
    $port.Close()
    Add-Content -Path $LogFile -Value "[LOGGER END $(Get-Date -Format 'HH:mm:ss')]"
}
