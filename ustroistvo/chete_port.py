"""Чете изхода на дисплея по USB. chete_port.py <секунди> [reset]"""
import sys, time, serial
s = serial.Serial(); s.port = "/dev/ttyACM0"; s.baudrate = 115200; s.timeout = 0.2; s.dtr = False; s.rts = False; s.open(); t = time.time()
if "reset" in sys.argv: s.rts = True; time.sleep(0.1); s.rts = False
while time.time() - t < float(sys.argv[1]):
    try: b = s.read(4096)
    except serial.SerialException:                                                                  # USB изчезва за миг при рестарт
        s.close(); time.sleep(0.3)
        while time.time() - t < float(sys.argv[1]):
            try: s.open(); break
            except Exception: time.sleep(0.2)
        continue
    if b: sys.stdout.write(b.decode(errors="replace")); sys.stdout.flush()
