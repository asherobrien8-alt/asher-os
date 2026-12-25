"""Finds the ESP32, puts the headphone button test on it and shows what it says.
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
found = ports()
if not found:
    for p in list_ports.comports(): say('  other port:', p.device, p.description)
    q = subprocess.run(['powershell', '-NoProfile', '-Command', "Get-CimInstance Win32_PnPEntity | Where-Object { $_.ConfigManagerErrorCode -ne 0 -or $_.Name -match 'CP210|CH340|CH910|UART' } | ForEach-Object { $_.Name + ' | ' + $_.DeviceID + ' | code ' + $_.ConfigManagerErrorCode }"], capture_output=True, text=True)
    say(q.stdout.strip())
    stop("The PC doesn't see the ESP32. Try another USB cable (one that carries data), then run this again.")
if len(found) > 1: say('More than one board:', ', '.join(p.device for p in found), '- using the first')
port = found[0].device
say('ESP32 is on', port, '-', found[0].description)

def flash(baud):
    p = subprocess.Popen([sys.executable, '-m', 'esptool', '--chip', 'esp32', '--port', port, '--baud', str(baud), 'write_flash', '0x0', os.path.join(HERE, 'button_test.bin')],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace', env=dict(os.environ, PYTHONIOENCODING='utf-8'))
    for l in p.stdout:
        if l.strip(): say('  ' + l.rstrip())
    return p.wait() == 0
say('Putting the test on the board. If it sits on "Connecting...", hold the BOOT button on the board.')
if not flash(460800) and not flash(115200): stop("Couldn't put the test on the board.")

say('')
say('ON THE BOARD. Now put your headphones in PAIRING mode, right next to it.')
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
