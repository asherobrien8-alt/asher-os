"""Finds the ESP32, puts the iPod link program on it and shows what it says.
Everything is also written to log.txt."""
import os, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
LOG = open(os.path.join(HERE, 'log.txt'), 'w', encoding='utf-8')
def say(*a):
    t = ' '.join(str(x) for x in a)
    print(t, flush=True); LOG.write(time.strftime('%H:%M:%S ') + t + '\n'); LOG.flush()
def stop(t): say(t); say('STOPPED'); sys.exit(1)

say('Python', sys.version.split()[0])
try:
    import serial, esptool
except ImportError:
    say('Getting the official ESP32 tool (esptool) - about a minute...')
    r = subprocess.run([sys.executable, '-m', 'pip', 'install', '--user', '-q', 'esptool', 'pyserial'], capture_output=True, text=True)
    if r.returncode: stop("Couldn't get esptool:\n" + (r.stderr or r.stdout)[-900:])
    import site, importlib
    if site.getusersitepackages() not in sys.path: sys.path.append(site.getusersitepackages())
    importlib.invalidate_caches()
    import serial
from serial.tools import list_ports

KNOWN = {0x10C4, 0x1A86, 0x0403, 0x303A, 0x067B}          # the USB chips ESP32 boards use
def ports(): return [p for p in list_ports.comports() if p.vid in KNOWN]
def devices(where):
    q = subprocess.run(['powershell', '-NoProfile', '-Command', "Get-CimInstance Win32_PnPEntity | Where-Object { %s } | ForEach-Object { $_.Name + ' | ' + $_.DeviceID + ' | code ' + $_.ConfigManagerErrorCode }" % where], capture_output=True, text=True)
    return q.stdout.strip()
found = ports()
if not found and 'code 28' in devices("$_.DeviceID -like 'USB\\VID_10C4*'"):
    say('')
    say('Your PC sees the board but has no driver for it. Installing the driver now.')
    say('>>> WINDOWS WILL ASK FOR PERMISSION: CLICK YES. <<<')
    say('')
    ps = os.path.join(HERE, 'driver.ps1')
    subprocess.run(['powershell', '-NoProfile', '-Command', "Start-Process powershell -Verb RunAs -Wait -ArgumentList '-NoProfile -ExecutionPolicy RemoteSigned -File \"%s\"'" % ps])
    try: say(open(os.path.join(HERE, 'driver_log.txt'), encoding='utf-8', errors='replace').read())
    except OSError: say('(the driver installer was not allowed to run)')
    for _ in range(20):
        found = ports()
        if found: break
        time.sleep(1)
    if not found: stop("The driver didn't install. Tell Claude - it can read what happened from here.")
if not found:
    for p in list_ports.comports(): say('  other port:', p.device, p.description)
    say(devices("$_.ConfigManagerErrorCode -ne 0 -or $_.Name -match 'CP210|CH340|CH910|UART'"))
    stop("The PC doesn't see the ESP32. Unplug it, plug it back in, and run this again.")
if len(found) > 1: say('More than one board:', ', '.join(p.device for p in found), '- using the first')
port = found[0].device
say('ESP32 is on', port, '-', found[0].description)

told = False
while True:                                               # the window from last time may still be holding it
    try: serial.Serial(port).close(); break
    except serial.SerialException:
        if not told: say(''); say('>>> CLOSE THE OLD BLACK ESP32 WINDOW. This one carries on by itself. <<<'); told = True
        time.sleep(1)

def flash(baud):
    p = subprocess.Popen([sys.executable, '-m', 'esptool', '--chip', 'esp32', '--port', port, '--baud', str(baud), 'write_flash', '0x0', os.path.join(HERE, 'ipod_link.bin')],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', env=dict(os.environ, PYTHONIOENCODING='utf-8'))
    for l in p.stdout:
        if l.strip(): say('  ' + l.rstrip())
    return p.wait() == 0
say('Putting the new program on the board (about 30 seconds). If it sits on "Connecting...", hold the BOOT button on the board.')
if not flash(460800) and not flash(115200): stop("Couldn't put the program on the board.")

say('')
say('ON THE BOARD. Now put your headphones in PAIRING mode, right next to it.')
say('Skip = higher beep. Pause = beeps stop. Every press shows up here.')
say('(Close this window when you are finished.)')
say('')
s = serial.Serial(); s.port = port; s.baudrate = 115200; s.timeout = 1
s.dtr = False; s.rts = False; s.open()
s.rts = True; time.sleep(.1); s.rts = False               # restart it
while True:
    try: l = s.readline().decode('utf-8', 'replace').rstrip()
    except serial.SerialException: stop('The board was unplugged.')
    if l.startswith('TEST> '): say(l[6:])
    elif l: LOG.write('    ' + l + '\n'); LOG.flush()
