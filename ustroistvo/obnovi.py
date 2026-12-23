"""Обновяване на дисплея по мрежата. obnovi.py {programa|glas|tablici} <файл> <версия> [адрес на дисплея]
Без адрес само прави пакета danni/<вид>.bgu (качва се и от страницата). Ключът: kluch.pem до този файл (или OTA_KLUCH=път); пазете го, не го качвайте в git; „obnovi.py kluch“ го създава веднъж."""
import hashlib, json, os, pathlib, struct, sys, time, urllib.error, urllib.request
from cryptography.hazmat.primitives import hashes, serialization as se
from cryptography.hazmat.primitives.asymmetric import ec, utils
K = pathlib.Path(__file__).resolve().parent; PEM = pathlib.Path(os.environ.get("OTA_KLUCH", K / "kluch.pem")); VID = {"programa": 1, "glas": 2, "tablici": 3}
def paket(vid, danni, versia, kluch):
    v = versia.encode(); assert 0 < len(v) < 32, "версията е до 31 байта"; b = struct.pack("<4sB3xI32s20x", b"BGU1", VID[vid], len(danni), v) + danni; assert len(b) == 64 + len(danni)
    r, s = utils.decode_dss_signature(kluch.sign(b, ec.ECDSA(hashes.SHA256()))); return b + r.to_bytes(32, "big") + s.to_bytes(32, "big")
def sast(a): return json.load(urllib.request.urlopen(a + "/api/sast", timeout=4))
if __name__ == "__main__":
    if sys.argv[1] == "kluch":
        if PEM.exists(): sys.exit("ключът вече съществува")
        k = ec.generate_private_key(ec.SECP256R1()); f = os.open(PEM, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600); os.write(f, k.private_bytes(se.Encoding.PEM, se.PrivateFormat.PKCS8, se.NoEncryption())); os.close(f)
        (K / "main/kluch.bin").write_bytes(k.public_key().public_bytes(se.Encoding.X962, se.PublicFormat.UncompressedPoint)); sys.exit("ключът е записан в " + str(PEM))
    vid, fajl, versia = sys.argv[1:4]; b = paket(vid, pathlib.Path(fajl).read_bytes(), versia, se.load_pem_private_key(PEM.read_bytes(), None)); o = K / f"danni/{vid}.bgu"; o.write_bytes(b); print(o, len(b))
    if len(sys.argv) > 4:
        a = sys.argv[4].rstrip("/"); a = a if a.startswith("http") else "http://" + a; t = time.time(); predi = sast(a)
        try: print(urllib.request.urlopen(urllib.request.Request(a + "/api/obnovi", b, {"Content-Type": "application/octet-stream"}), timeout=180).read().decode(), f"({time.time() - t:.0f} s)")
        except urllib.error.HTTPError as e: sys.exit("отказ: " + e.read().decode())
        t = time.time()
        while time.time() - t < 90:
            try: s = sast(a)
            except Exception: time.sleep(1); continue
            if s["rabotil"] < time.time() - t: print(f"върна се след {time.time() - t:.0f} s; преди: {predi['versia']} / {predi['model']} / {predi['tablici']}; сега: {s['versia']} / {s['model']} / {s['tablici']}; потвърдено: {s['potvyrdeno']}; {s['greshka'] or 'без грешка'}"); sys.exit(0)
            time.sleep(1)
        sys.exit("дисплеят не се върна за 90 s")
