# Installs the USB driver for the ESP32 board's CP2102 chip.
# First from Windows Update; if it isn't there, from the chip maker's own site (silabs.com).
$ErrorActionPreference = 'Stop'
$log = Join-Path $PSScriptRoot 'driver_log.txt'
function Say($t) { Write-Host $t; Add-Content -LiteralPath $log -Value $t }
Set-Content -LiteralPath $log -Value (Get-Date)
function Ready { [bool](Get-CimInstance Win32_PnPEntity | Where-Object { $_.DeviceID -like 'USB\VID_10C4*' -and $_.ConfigManagerErrorCode -eq 0 }) }
try {
  Say 'Looking for the driver on Windows Update (can take a minute or two)...'
  $s = New-Object -ComObject Microsoft.Update.Session
  $q = $s.CreateUpdateSearcher(); $q.ServerSelection = 2
  $r = $q.Search("IsInstalled=0 and Type='Driver'")
  $c = New-Object -ComObject Microsoft.Update.UpdateColl
  foreach ($u in $r.Updates) {
    Say ('  offered: ' + $u.Title)
    if (($u.DriverHardwareID -like '*VID_10C4*') -and $c.Count -eq 0) { if (-not $u.EulaAccepted) { continue }; [void]$c.Add($u) }
  }
  if ($c.Count) {
    Say ('Installing: ' + $c.Item(0).Title)
    $d = $s.CreateUpdateDownloader(); $d.Updates = $c; [void]$d.Download()
    $i = $s.CreateUpdateInstaller(); $i.Updates = $c; Say ('Result: ' + $i.Install().ResultCode)
  }
} catch { Say ('Windows Update: ' + $_.Exception.Message) }
if (-not (Ready)) {
  try {
    Say 'Getting it from silabs.com instead...'
    [Net.ServicePointManager]::SecurityProtocol = 'Tls12'
    $t = Join-Path $env:TEMP ('cp210x_' + [guid]::NewGuid().ToString('N')); [void](New-Item -ItemType Directory $t)
    Invoke-WebRequest -UseBasicParsing 'https://www.silabs.com/documents/public/software/CP210x_Universal_Windows_Driver.zip' -OutFile "$t\d.zip"
    Expand-Archive -LiteralPath "$t\d.zip" -DestinationPath "$t\d"
    $inf = Get-ChildItem "$t\d" -Recurse -Filter silabser.inf | Select-Object -First 1
    $sig = Get-AuthenticodeSignature (Get-ChildItem $inf.DirectoryName -Filter silabser.cat).FullName
    Say ('Signature: ' + $sig.Status + ' - ' + $sig.SignerCertificate.Subject)
    if ($sig.Status -ne 'Valid') { throw 'the driver is not properly signed, not installing it' }
    & pnputil.exe /add-driver $inf.FullName /install | ForEach-Object { Say ('  ' + $_) }
  } catch { Say ('silabs.com: ' + $_.Exception.Message) }
}
Start-Sleep 3
if (Ready) { Say 'DRIVER OK' } else { Say 'DRIVER NOT INSTALLED' }
