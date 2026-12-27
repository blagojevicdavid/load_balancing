"""Sistemski testovi: pokrece prave LB/UR/WR procese i provjerava rezultat.

  python scenariji.py                 svi kratki scenariji (oko minut)
  python scenariji.py mali_osnovni    samo navedeni
  python scenariji.py veliki          veliki test, 10.000 zahtjeva (oko minut i po)

Scenariji idu jedan za drugim jer LB ima fiksne portove 5059 i 5060.
Ispis LB-a i lb_log.csv ostaju u rezultati/<scenario>/. Bez vanjskih biblioteka.
"""
import csv, ctypes, os, re, socket, struct, subprocess, sys, time
from ctypes import wintypes

OVDJE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.join(OVDJE, "..", "bin", os.environ.get("KONF", "Debug"))
REZ = os.path.join(OVDJE, "rezultati")
k32 = ctypes.WinDLL("kernel32", use_last_error=True)


class Pad(Exception):
    pass


def provjeri(uslov, opis):
    print(f"   [{'OK' if uslov else 'PAD'}] {opis}", flush=True)
    if not uslov:
        raise Pad(opis)


def cekaj(uslov, rok, opis):
    kraj = time.time() + rok
    while time.time() < kraj:
        if uslov():
            return
        time.sleep(0.05)
    raise Pad(f"isteklo {rok} s: {opis}")


def wr_procesi():
    izlaz = subprocess.run(["tasklist", "/fi", "imagename eq WR.exe", "/fo", "csv", "/nh"],
                           capture_output=True, text=True, errors="replace").stdout
    return [int(r[1]) for r in csv.reader(izlaz.splitlines()) if len(r) > 1 and r[0] == "WR.exe"]


class LB:
    """LB u sopstvenoj (skrivenoj) konzoli, da bi mu se mogao poslati pravi Ctrl+C."""

    def __init__(self, ime, *arg):
        self.dir = os.path.join(REZ, ime)
        os.makedirs(self.dir, exist_ok=True)
        self.izlaz = open(os.path.join(self.dir, "lb_ispis.txt"), "w")
        si = subprocess.STARTUPINFO()
        si.dwFlags, si.wShowWindow = subprocess.STARTF_USESHOWWINDOW, 0
        self.p = subprocess.Popen([os.path.join(BIN, "LB.exe"), *map(str, arg)], cwd=self.dir,
                                  stdout=self.izlaz, stderr=self.izlaz, startupinfo=si,
                                  creationflags=subprocess.CREATE_NEW_CONSOLE)
        print(f"   LB.exe {' '.join(map(str, arg))}")

    def __enter__(self):
        cekaj(lambda: "povezan (PID" in self.ispis() or self.p.poll() is not None, 10, "prvi WR")
        if self.p.poll() is not None:
            raise Pad("LB se nije pokrenuo: " + self.ispis())
        return self

    def __exit__(self, tip, *_):
        if self.p.poll() is None and tip is not None:
            self.p.kill()               # samo nas proces, poslije neuspjelog testa
        self.izlaz.close()

    def ispis(self):
        with open(os.path.join(self.dir, "lb_ispis.txt"), errors="replace") as f:
            return f.read()

    def log(self):
        with open(os.path.join(self.dir, "lb_log.csv")) as f:
            redovi = [r for r in csv.DictReader(f) if r["obradjeno"]]
        return [{k: float(v) for k, v in r.items()} for r in redovi]

    def handleova(self):
        n = wintypes.DWORD()
        k32.GetProcessHandleCount(wintypes.HANDLE(int(self.p._handle)), ctypes.byref(n))
        return n.value

    def ugasi(self, rok=15):
        t = time.time()
        subprocess.run([sys.executable, os.path.abspath(__file__), "--ctrlc", str(self.p.pid)])
        try:
            self.p.wait(rok)
        except subprocess.TimeoutExpired:
            raise Pad(f"LB nije zavrsio {rok} s poslije Ctrl+C (deadlock?)")
        s = self.ispis()
        provjeri(self.p.returncode == 0, f"Ctrl+C: LB zavrsio za {time.time() - t:.1f} s, kod 0")
        if "Debug" in BIN:
            provjeri("curenje memorije: nema" in s, "nema curenja memorije")
        provjeri(wr_procesi() == [], "nema zaostalih WR procesa")
        m = re.search(r"primljeno=(\d+), obradjeno=(\d+), izgubljeno=(\d+), ostalo u Q=(\d+)", s)
        print("   " + m.group(0))
        return tuple(map(int, m.groups()))


def ur(*arg):
    return subprocess.Popen([os.path.join(BIN, "UR.exe"), "127.0.0.1", *map(str, arg)],
                            stdout=subprocess.PIPE, text=True)


def ur_ok(p, rok=60):
    izlaz = p.communicate(timeout=rok)[0].strip()
    print("   " + izlaz.replace("\n", "\n   "))
    provjeri(p.returncode == 0, "UR: svi odgovori ispravni")


def broj_wr_stalan(lb, n):
    provjeri({r["wr_ukupno"] for r in lb.log()} == {n}, f"broj WR je cijelo vrijeme {n}")


def klijent():
    s = socket.create_connection(("127.0.0.1", 5059), 5)
    s.settimeout(10)
    return s


def zahtjev(w, h):
    return struct.pack("!ii", w, h)


def primi(s, n):
    b = b""
    while len(b) < n:
        d = s.recv(n - len(b))
        if not d:
            raise Pad("veza zatvorena prije kraja odgovora")
        b += d
    return b


def odgovor(s):
    w, h = struct.unpack("!ii", primi(s, 8))
    slika = primi(s, w * h)
    if max(slika) > 9:
        raise Pad("piksel van opsega")
    return w, h


def zatvorena(s):
    try:
        return s.recv(1) == b""
    except ConnectionError:
        return True


# ---------------------------------------------------------------- scenariji

def mali_osnovni():
    with LB("mali_osnovni") as lb:
        ur_ok(ur(20, 100, 80, "--razmak-ms", 200))
        broj_wr_stalan(lb, 1)
        provjeri(max(r["q_pct"] for r in lb.log()) < 30, "Q je ispod 30%")
        provjeri(lb.ugasi() == (20, 20, 0, 0), "primljeno == obradjeno == 20")


def mali_slucajne_dimenzije():
    with LB("mali_slucajne_dimenzije") as lb:
        ur_ok(ur(50, 0, 0, "--razmak-ms", 150))
        broj_wr_stalan(lb, 1)
        provjeri(lb.ugasi() == (50, 50, 0, 0), "primljeno == obradjeno == 50")


def mali_dva_korisnika():
    with LB("mali_dva_korisnika") as lb:
        a = ur(25, 120, 30, "--razmak-ms", 300)
        b = ur(25, 40, 170, "--razmak-ms", 300)
        ur_ok(a)
        ur_ok(b)
        broj_wr_stalan(lb, 1)
        provjeri(lb.ugasi() == (50, 50, 0, 0), "primljeno == obradjeno == 50")


def cetiri_radnika():
    with LB("cetiri_radnika", "--wr", 4, "--interval", 600000) as lb:
        a, b = ur(100, 0, 0), ur(100, 300, 200)
        ur_ok(a)
        ur_ok(b)
        provjeri(lb.ugasi() == (200, 200, 0, 0), "primljeno == obradjeno == 200")
        po = [int(x) for x in re.findall(r"ugasen, obradio (\d+)", lb.ispis())]
        provjeri(len(po) == 4 and min(po) > 0, f"radila su sva 4 radnika: {po}")


def pragovi():
    """Tri WR i tri UR istim tempom, uz pocetnih 10 zahtjeva u redu: Q ostaje oko 50%."""
    with LB("pragovi", "--wr", 3, "--ne-salji") as lb:
        pocetni = ur(13, 50, 50, "--bez-odgovora")
        svi = [ur(120, 50, 50, "--bez-odgovora", "--razmak-ms", 100) for _ in range(3)]
        for p in [pocetni] + svi:
            p.communicate(timeout=60)
        red = [r for r in lb.log() if 0 < r["primljeno"] < 373]
        q = [r["q_pct"] for r in red]
        provjeri(len(q) >= 8 and min(q) >= 30 and max(q) <= 80,
                 f"Q je u [30, 80]% tokom slanja: {min(q):.0f}-{max(q):.0f}%, {len(q)} mjerenja")
        provjeri({r["wr_ukupno"] for r in red} == {3}, "broj WR se nije mijenjao (3)")
        cekaj(lambda: lb.log()[-1]["wr_ukupno"] == 1, 20, "povratak na 1 WR")
        provjeri(lb.ugasi() == (373, 373, 0, 0), "primljeno == obradjeno == 373")


def los_ulaz():
    with LB("los_ulaz") as lb:
        for w, h in ((0, 10), (10, -5), (1001, 10), (2**31 - 1, 2**31 - 1)):
            s = klijent()
            s.sendall(zahtjev(w, h))
            provjeri(zatvorena(s), f"dimenzije {w}x{h}: veza zatvorena")
            s.close()
        s = klijent()
        s.sendall(zahtjev(1, 1) + zahtjev(1000, 1000))
        provjeri({odgovor(s), odgovor(s)} == {(1, 1), (1000, 1000)}, "granice 1x1 i 1000x1000 rade")
        s.close()

        s = klijent()                                   # naglo zatvaranje (RST) usred posla
        s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("hh", 1, 0))
        s.sendall(zahtjev(200, 200) * 5 + b"\0\0\0")
        time.sleep(0.2)
        s.close()

        pola = klijent()                                # pola poruke, pa cutanje
        pola.sendall(b"\0\0\0")
        lazni = socket.create_connection(("127.0.0.1", 5060), 5)
        lazni.settimeout(10)                            # radnik kojeg LB nije pokrenuo
        lazni.sendall(struct.pack("!biii", 4, 4, 0, 0))
        provjeri(zatvorena(lazni), "nepoznat radnik odbijen")
        ur_ok(ur(10, 100, 100, "--razmak-ms", 120))
        provjeri(zatvorena(pola), "nedovrsena poruka: veza zatvorena")

        drugi = subprocess.run([os.path.join(BIN, "LB.exe")], capture_output=True, text=True)
        provjeri(drugi.returncode == 1 and "nije dostupan" in drugi.stdout, "druga instanca LB-a odbijena")
        prim, obr, izg, _ = lb.ugasi()
        provjeri(prim == obr and izg == 0, "primljeno == obradjeno")


def korisnik_ne_cita():
    """Korisnik ne cita svoje slike. Drugog korisnika opsluzuje drugi radnik, bez zastoja."""
    with LB("korisnik_ne_cita", "--obrada", 10, "--wr", 2, "--interval", 600000) as lb:
        cekaj(lambda: lb.ispis().count("povezan (PID") == 2, 5, "dva radnika")
        s = socket.socket()
        s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)     # prije connect, da slika ne stane u bafer
        s.connect(("127.0.0.1", 5059))
        # Prvu sliku Windows primi u bafer, a slanje druge blokira: zauzet je jedan radnik.
        s.sendall(zahtjev(1000, 1000) * 2)
        time.sleep(0.6)
        drugi, t = klijent(), time.time()
        drugi.sendall(zahtjev(50, 50))
        provjeri(odgovor(drugi) == (50, 50), "drugi korisnik dobio sliku")
        t = time.time() - t
        drugi.close()
        provjeri(t < 1, f"cekao je {t:.2f} s")
        provjeri("nije uspjelo" not in lb.ispis(), "za to vrijeme prvi i dalje zadrzava svog radnika")
        cekaj(lambda: "slanje korisniku nije uspjelo" in lb.ispis(), 10, "prekid korisnika")
        ur_ok(ur(10, 50, 50))
        s.close()
        prim, obr, izg, _ = lb.ugasi()
        provjeri(prim == obr and izg == 0, "primljeno == obradjeno")


def ubij_wr(lb, redni):
    cekaj(lambda: lb.ispis().count("povezan (PID") > redni, 10, "sljedeci WR")
    time.sleep(0.15)                                    # stigne da uzme posao
    pid = int(re.findall(r"povezan \(PID (\d+)", lb.ispis())[redni])
    subprocess.run(["taskkill", "/f", "/pid", str(pid)], capture_output=True)


def pad_radnika():
    """Jedini radnik padne usred posla: zahtjev preuzima novi, nista se ne gubi."""
    with LB("pad_radnika", "--obrada", 500) as lb:
        s = klijent()
        s.sendall(zahtjev(30, 40) + zahtjev(31, 41) + zahtjev(32, 42))
        ubij_wr(lb, 0)
        dobijeno = [odgovor(s) for _ in range(3)]
        provjeri(dobijeno == [(30, 40), (31, 41), (32, 42)], "sva tri odgovora stigla, istim redom")
        provjeri(len(re.findall(r"reqId=\d+ vracen u red", lb.ispis())) == 1, "zahtjev palog radnika vracen u red")
        s.close()
        provjeri(lb.ugasi() == (3, 3, 0, 0), "primljeno == obradjeno, nista izgubljeno")


def zahtjev_obara_radnike():
    """Tri radnika padnu na istom zahtjevu: odbacuje se, a korisniku se zatvara veza."""
    with LB("zahtjev_obara_radnike", "--obrada", 1500, "--interval", 200) as lb:
        s = klijent()
        s.sendall(zahtjev(10, 10))
        for i in range(3):
            ubij_wr(lb, i)
        provjeri(zatvorena(s), "korisniku je zatvorena veza, ne ceka zauvijek")
        s.close()
        provjeri("odbacen poslije 3 pokusaja" in lb.ispis(), "odbacivanje je zapisano")
        ur_ok(ur(1, 20, 20))
        provjeri(lb.ugasi() == (2, 1, 1, 0), "obradjeno + izgubljeno == primljeno")


def gasenje_dovrsava():
    """Ctrl+C dok je Q pun, a TU blokirana u kb_push: primljeni zahtjevi se dovrse."""
    with LB("gasenje_dovrsava", "--obrada", 400, "--ne-salji", "--interval", 200) as lb:
        ur(1000, 300, 300, "--bez-odgovora").communicate(timeout=20)
        cekaj(lambda: lb.log()[-1]["wr_ukupno"] >= 8, 20, "rast broja WR")
        provjeri(lb.log()[-1]["q_pct"] > 80, "Q je pun u trenutku gasenja")
        prim, obr, izg, uq = lb.ugasi()
        provjeri(prim == obr and prim > 20 and izg == uq == 0, "svi primljeni zahtjevi su dovrseni")


def gasenje_odmah():
    """Drugi Ctrl+C prekida dovrsavanje."""
    with LB("gasenje_odmah", "--obrada", 2000, "--ne-salji") as lb:
        ur(50, 100, 100, "--bez-odgovora").communicate(timeout=20)
        time.sleep(0.5)
        subprocess.run([sys.executable, os.path.abspath(__file__), "--ctrlc", str(lb.p.pid)])
        cekaj(lambda: "dovrsavam" in lb.ispis(), 3, "pocetak dovrsavanja")
        provjeri(lb.p.poll() is None, "poslije prvog Ctrl+C LB dovrsava posao")
        prim, obr, izg, uq = lb.ugasi(rok=5)
        provjeri(uq > 0 and prim == obr + izg + uq, "prekinuto odmah, svi zahtjevi evidentirani")


def veliki(ime="veliki", n=10000, pv=20):
    maks = 2 * pv
    with LB(ime, "--ne-salji") as lb:
        time.sleep(1)
        h0, t0 = lb.handleova(), time.time()
        izlaz = ur(n, 100, 100, "--bez-odgovora")
        najvise = 0

        def gotovo():
            nonlocal najvise
            najvise = max(najvise, len(wr_procesi()))
            time.sleep(0.3)
            z = lb.log()[-1]
            return z["obradjeno"] == n and z["wr_ukupno"] == 1
        cekaj(gotovo, 240, "kraj velikog testa")
        print("   " + izlaz.communicate()[0].strip())
        time.sleep(3)
        h1, log = lb.handleova(), lb.log()
        wr = [r["wr_ukupno"] for r in log]
        vrh = wr.index(max(wr))
        kraj_rada = next(r["t_s"] for r in log if r["obradjeno"] == n)
        na_jedan = next(r["t_s"] for r in log[vrh:] if r["wr_ukupno"] == 1)
        print(f"   maksimum {max(wr):.0f} WR u t={log[vrh]['t_s']} s, svi obradjeni do t={kraj_rada} s, "
              f"jedan WR od t={na_jedan} s, trajanje {time.time() - t0:.0f} s")
        provjeri(max(wr) == maks, f"broj WR je dostigao 2*PV = {maks}")
        provjeri(najvise <= maks, f"WR procesa u sistemu nikad vise od {maks} (izmjereno {najvise})")
        # wr_ukupno broji i proces koji upravo izlazi, pa se korak TM vidi iz wr_aktivni
        akt = [r["wr_aktivni"] for r in log]
        provjeri(all(abs(b - a) <= 1 for a, b in zip(akt, akt[1:])), "najvise jedan WR po intervalu")
        lose = []
        for a, b in zip(log, log[1:]):
            d = b["wr_aktivni"] - a["wr_aktivni"]
            if (d > 0 and b["q_pct"] <= 80) or (d < 0 and b["q_pct"] >= 30):
                lose.append(b)
        provjeri(not lose, "rast samo iznad 80%, gasenje samo ispod 30%")
        provjeri(wr[-1] == 1 and min(wr) == 1, "na kraju 1 WR, nikad 0")
        provjeri(h1 <= h0 + 5, f"nema curenja handle-ova ({h0} prije, {h1} poslije)")
        provjeri(lb.ugasi() == (n, n, 0, 0), f"primljeno == obradjeno == {n}")


KRATKI = [mali_osnovni, mali_slucajne_dimenzije, mali_dva_korisnika, cetiri_radnika, pragovi,
          los_ulaz, korisnik_ne_cita, pad_radnika, zahtjev_obara_radnike,
          gasenje_dovrsava, gasenje_odmah]


def posalji_ctrlc(pid):
    k32.FreeConsole()
    if not k32.AttachConsole(pid):
        sys.exit(1)
    k32.SetConsoleCtrlHandler(None, True)
    k32.GenerateConsoleCtrlEvent(0, 0)
    time.sleep(0.2)


def main():
    if sys.argv[1:2] == ["--ctrlc"]:
        return posalji_ctrlc(int(sys.argv[2]))
    if wr_procesi():
        sys.exit("WR.exe vec radi, prvo ugasite pokrenuti LB.")
    svi = {f.__name__: f for f in KRATKI + [veliki]}
    izbor = [svi[a] for a in sys.argv[1:]] or KRATKI
    rez = []
    for f in izbor:
        t = time.time()
        print(f"== {f.__name__}", flush=True)
        try:
            f()
            rez.append((f.__name__, "PROSAO", time.time() - t))
        except Exception as e:
            print(f"   !! {type(e).__name__}: {e}")
            rez.append((f.__name__, "PAO", time.time() - t))
    print("\nREZIME")
    for ime, r, t in rez:
        print(f"  {ime:28s} {r:7s} {t:5.1f} s")
    sys.exit(any(r != "PROSAO" for _, r, _ in rez))


if __name__ == "__main__":
    main()
