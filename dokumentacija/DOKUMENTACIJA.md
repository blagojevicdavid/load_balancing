# Load Balancing: dokumentacija projekta

Industrijski komunikacioni protokoli, projekat 12

## 1. Zadatak

Servis dinamički balansira opterećenje generatora slika. Sastoji se od tri tipa procesa:

- **User (UR)** šalje zahtjev sa dimenzijama slike i dobija nazad dimenzije i sliku.
- **Load Balancer (LB)** postoji u jednoj instanci, sluša na portu 5059, čuva zahtjeve u redu Q i raspoređuje ih radnicima.
- **Worker (WR)** generiše sliku, matricu bajtova u kojoj je svaki bajt boja piksela od 0 do 9.

Broj radnika zavisi od popunjenosti reda Q, čiji je kapacitet PV:

| Popunjenost Q | Šta LB radi u svakom intervalu |
|---|---|
| iznad 80% | pokreće jedan novi WR, do najviše 2·PV |
| od 30% do 80% | ne mijenja broj WR |
| ispod 30% | gasi jedan WR, dok ne ostane jedan |

U specifikaciji se opsezi „20% do 80% bez promjene” i „ispod 30% gašenje” preklapaju. Između 20% i 30% ovdje važi pravilo gašenja, pa se granica od 20% ne koristi.

## 2. Arhitektura

![Arhitektura servisa](slike/arhitektura.svg)

LB ima tri stalne niti i po jednu nit za svakog radnika:

| Nit | Posao | Na šta čeka |
|---|---|---|
| **TU** | prima konekcije i zahtjeve korisnika, upisuje ih u Q | `select` na soketima korisnika, slobodno mjesto u Q |
| **H** (po radniku) | uzima zahtjev iz Q, šalje `JOB` svom radniku i gotovu sliku šalje korisniku | gotov posao, zahtjev u Q |
| **TA** | prihvata radnike na portu 5060, prima slike i predaje ih niti H tog radnika | `select` na soketima radnika |
| **TM** | svaki interval mjeri popunjenost Q i pokreće ili gasi radnika | istek intervala |

Glavna nit pokreće ostale, čeka Ctrl+C i na kraju oslobađa resurse. WR ima jednu nit, a UR dvije: glavna šalje zahtjeve, a TR prima odgovore.

### Put jednog zahtjeva

![Redoslijed poruka](slike/sekvenca.svg)

1. TU primi 8 bajtova sa dimenzijama, provjeri ih, dodijeli `reqId` i upiše zahtjev u Q. Ako je Q pun, TU čeka. Korisniku se tada puni TCP bafer, pa i on uspori.
2. H slobodnog radnika uzme zahtjev iz Q i pošalje `JOB`.
3. WR generiše sliku i vrati `DONE` i sliku.
4. TA primi sliku, preda je niti H tog radnika i probudi je žetonom u `semSlobodan`.
5. H pošalje sliku korisniku na čiji kontekst pokazuje zahtjev, pa uzima sljedeći. Zato slika uvijek stiže onome ko ju je tražio, a spor korisnik ne zaustavlja TA.

Kad jedan korisnik pošalje više zahtjeva, odgovori ne moraju stizati istim redom, jer ih obrađuje više radnika.

## 3. Protokol

Koristi se TCP, jer su potrebni pouzdana isporuka i slike veće od jednog datagrama. Cijeli brojevi zauzimaju 4 bajta i putuju u mrežnom poretku (`htonl`, `ntohl`). Strukture su pakovane sa `#pragma pack(push, 1)`.

| Poruka | Polja | Veličina |
|---|---|---|
| `ZahtjevPoruka` | `sirina`, `visina` | 8 B |
| `RadnikPoruka` | `tip`, `reqId`, `sirina`, `visina` | 13 B |

| Smjer | Poruka | Značenje |
|---|---|---|
| UR → LB | `ZahtjevPoruka` | traži se slika ovih dimenzija |
| LB → UR | `ZahtjevPoruka`, pa slika | odgovor, `sirina · visina` bajtova |
| WR → LB | `MSG_HELLO`, `reqId` = PID | radnik se predstavlja poslije povezivanja |
| LB → WR | `MSG_JOB` | posao |
| WR → LB | `MSG_DONE`, pa slika | rezultat |
| LB → WR | `MSG_SHUTDOWN` | radnik treba da završi |

- **Granice poruka.** TCP je tok bajtova, pa jedan `recv` može vratiti dio poruke. `recvAll` i `sendAll` u petlji prenose tačan broj bajtova. Dužina slike se zna iz dimenzija u zaglavlju.
- **Slika** je ravan niz `unsigned char`. Piksel u redu `i` i koloni `j` je na mjestu `i * sirina + j`. Pokazivači se nikad ne šalju.
- **Dimenzije** moraju biti od 1 do 1000. Za sve ostalo LB zatvara vezu tog korisnika i nastavlja rad.

## 4. Strukture podataka

**Kružni bafer Q** (`common/kruzni_bafer`) je niz od PV zahtjeva sa indeksima `head` i `tail` i brojačem `count`. Upis i čitanje su O(1). Popunjenost je `count * 100 / PV`. Niz ima i rezervu od 2·PV mjesta za zahtjeve koji se vraćaju kad radnik padne, pa vraćanje nikad ne čeka. Zbog njih popunjenost nakratko može preći 100%.

**Hash mapa** (`common/hashmapa`) ima 64 kante, a kolizije se ulančavaju u listu. Koristi se dva puta: `korisnici` (soket → `KontekstKorisnika`) i `evidencijaWR` (soket → `Radnik`). Kad `select` javi da je soket spreman, mapa u prosjeku u O(1) daje objekat kome pripada.

**`KontekstKorisnika`** čuva soket, kritičnu sekciju za slanje i broj referenci. Konekcija drži jednu referencu, a svaki zahtjev u obradi još po jednu. Memorija i soket se oslobađaju kad brojač padne na nulu. Zato je korisnik koji ode prije kraja obrade bezbjedan slučaj: niko ne koristi oslobođenu memoriju.

**`Radnik`** čuva soket, handle procesa, stanje, posao u obradi, semafor `semSlobodan` i handle niti H.

**Lista čekanja** (u kodu `pending`) sadrži PID i handle procesa koji su pokrenuti, a još se nisu javili. Oni se računaju u broj radnika, pa granica 2·PV važi i dok se procesi pokreću.

## 5. Sinhronizacija

| Kritična sekcija | Štiti | Koriste je |
|---|---|---|
| `Q.cs` | `head`, `tail`, `count` | TU, H, TM |
| `evidencijaWR.cs` | mapu radnika, stanje i posao radnika, listu čekanja | TA, H, TM |
| `korisnici.cs` | mapu korisnika | TU |
| `ctx->cs` | slanje na soket jednog korisnika | H, TA |

| Semafor | Početno | Najviše | Broji |
|---|---|---|---|
| `semMjesta` | PV | PV | slobodna mjesta u Q |
| `semPodaci` | 0 | PV + rezerva | zahtjeve u Q |
| `semSlobodan` | 1 | 4 | žetone jednog radnika |

**Zašto nema deadlocka.** Nit nikad ne drži dvije kritične sekcije, pa ne može nastati kružno čekanje. Na semafor, mrežu ili proces se ne čeka unutar kritične sekcije. Jedini izuzetak je slanje slike pod `ctx->cs`, koje ima rok od 2 s.

**Žetoni u `semSlobodan`.** H uzima prvi žeton kad je radnik slobodan (poslije posla ga pušta TA), a zatim funkcijom `WaitForMultipleObjects` čeka na dva semafora:

- `semSlobodan`: stigao je još jedan žeton, što znači gašenje. Ima prednost.
- `semPodaci`: u redu ima posla.

Tako H čeka i na posao i na gašenje, a da ne troši procesor.

**Trka između TM i H.** TM može izabrati radnika za gašenje baš kad H uzima posao. Obje niti mijenjaju stanje pod istom kritičnom sekcijom, pa su moguća samo dva ishoda:

- H je prva: radnik je `ZAUZET` i TM ga preskače.
- TM je prva: radnik je u stanju `GASI_SE`, a H vraća žeton u `semPodaci`. Zahtjev ostaje u Q za drugog radnika.

## 6. Životni vijek radnika

![Stanja radnika](slike/stanja.svg)

**Pokretanje.** LB poziva `CreateProcess` sa opcijom `CREATE_SUSPENDED`, upiše proces u listu čekanja i tek ga onda pusti. Radnik se poveže na port 5060 i pošalje `HELLO` sa svojim PID-om. TA ga po PID-u nađe u listi, premjesti u mapu i napravi mu nit H.

**Gašenje.** TM izabere slobodnog radnika, označi ga sa `GASI_SE` i pusti žeton. H pošalje `SHUTDOWN` i završi. Radnik zatvori vezu, a TA to vidi, sačeka nit i proces i oslobodi resurse. Zauzet radnik se nikad ne gasi. Ako slobodnog nema, TM pokušava u sljedećem intervalu.

**Pad radnika.** TA vidi prekid veze, ukloni radnika i njegov zahtjev vrati na početak Q, pa ga preuzima prvi slobodan radnik. Ako je pao jedini radnik, TM u sljedećem intervalu pokreće novog. Zahtjev na kome padnu tri radnika se odbacuje i zapisuje, a korisniku se zatvara veza, da ne čeka zauvijek.

## 7. Gašenje LB-a

1. Ctrl+C budi glavnu nit, koja postavlja `gKrajPrijema`. `kb_zatvori` budi TU ako čeka mjesto u punom Q, i TU završava.
2. Već primljeni zahtjevi se dovršavaju, najduže 10 s. Drugi Ctrl+C prekida ovaj korak.
3. Postavlja se `gKraj`. Glavna nit čeka kraj TA i TM i zatvara sokete na kojima LB sluša.
4. Svakom radniku se šalje `SHUTDOWN`, zatim se čekaju njegova nit i proces.
5. Oslobađaju se zahtjevi preostali u Q, korisnici, semafori, kritične sekcije i mape.
6. Ispisuju se konačni brojači, a Debug verzija ispisuje i rezultat provjere curenja memorije.

Niti se ne prekidaju sa `TerminateThread`, nego same izlaze kad vide zastavicu.

## 8. Obrada grešaka

| Situacija | Ponašanje |
|---|---|
| dimenzije van opsega | zatvara se samo veza tog korisnika |
| korisnik pošalje pola poruke i stane | veza se zatvara poslije 5 s |
| korisnik ne čita odgovore | slanje ističe poslije 2 s i veza se zatvara |
| korisnik naglo prekine vezu | njegovi zahtjevi se obrade, a slike se odbace |
| radnik padne usred posla | zahtjev preuzima drugi radnik, najviše tri pokušaja |
| nepoznat proces na portu 5060 | odbija se, jer njegov PID nije u listi čekanja |
| pokretanje drugog LB-a | port je zauzet, drugi LB prijavi grešku i završi |
| radnik ne reaguje na gašenje | poslije 5 s se prisilno završava |

## 9. Testiranje

Automatski testovi su pokrenuti 25. 12. 2026. na Debug verziji (x64) i **svi su prošli**. Koraci za ručnu provjeru su u odjeljku 9.8.

- Računar: Intel Xeon E3-1240 v5, 8 logičkih procesora, Windows 11 Pro
- Prevodilac: MSVC iz Visual Studija 2026, `/W4`, bez upozorenja (Debug i Release)
- Podrazumijevani parametri: PV = 20, najviše 40 WR, interval 1000 ms, obrada 100 ms

### 9.1 Kako ponoviti testove

```
testovi\jedinicni.bat
python testovi\scenariji.py
python testovi\scenariji.py veliki
```

Skripta pokreće prave procese `LB.exe` i `UR.exe`, na kraju LB-u šalje Ctrl+C i provjerava ishod. Ispisi i logovi svakog testa su u folderu `testovi/rezultati/`.

U svakom sistemskom testu se poslije Ctrl+C provjerava i da je LB završio sa kodom 0, da nema curenja memorije (`_CrtDumpMemoryLeaks`) i da nije ostao nijedan `WR.exe`.

### 9.2 Jedinični testovi

| Test | Šta provjerava | Rezultat |
|---|---|---|
| `test_hashmapa` | upis, čitanje, brisanje, zamjena vrijednosti, kolizije, prazna mapa, 4 niti istovremeno | 36 provjera, 0 grešaka |
| `test_bafer` | redoslijed 100.000 elemenata, dva proizvođača (zbir 100.010.000 kao na vježbama), pun i prazan bafer, buđenje niti pri zatvaranju, vraćanje zahtjeva u pun red | 73 provjere, 0 grešaka |

### 9.3 Mali testovi

Cilj je ispravnost slika i nepromijenjen broj radnika. LB radi sa podrazumijevanim parametrima.

| Test | Korisnici | Zahtjeva | Primljeno odgovora | Grešaka | Broj WR |
|---|---|---|---|---|---|
| osnovni | 1, slike 100×80, na 200 ms | 20 | 20 | 0 | stalno 1 |
| slučajne dimenzije | 1, od 10 do 200, na 150 ms | 50 | 50 | 0 | stalno 1 |
| dva korisnika | 2, slike 120×30 i 40×170, na 300 ms | 25 + 25 | 25 + 25 | 0 | stalno 1 |

UR za svaki odgovor provjerava da su svi bajtovi od 0 do 9 i da je sliku baš tih dimenzija tražio, a još nije dobio. Korisnici u trećem testu traže različite dimenzije, pa bi zamijenjena slika bila prijavljena kao greška.

**Četiri radnika** (`--wr 4`, dva korisnika po 100 zahtjeva odjednom): svaki korisnik je dobio svojih 100 slika, a svaki radnik je obradio po 50 zahtjeva.

### 9.4 Veliki test

LB je pokrenut sa `--ne-salji`, a korisnik šalje 10.000 zahtjeva za slike 100×100 bez čekanja odgovora:

```
LB.exe --ne-salji
UR.exe 127.0.0.1 10000 100 100 --bez-odgovora
```

![Popunjenost reda i broj radnika u velikom testu](../testovi/rezultati/veliki_test.png)

| Mjera | Vrijednost |
|---|---|
| primljeno / obrađeno / izgubljeno | 10.000 / 10.000 / 0 |
| najveći broj WR | 40 (2·PV) |
| dostignuto 40 WR | 40,7 s od pokretanja LB-a |
| obrađeni svi zahtjevi | do 48,8 s |
| ostao jedan aktivan WR | 87,4 s |
| pokrenuto / ugašeno tokom testa | 39 / 39 |
| trajanje testa | 91 s |
| handle-ova u LB-u prije / poslije | 82 / 84 |
| gašenje poslije Ctrl+C | 0,3 s |
| curenje memorije | nema |

Ponašanje odgovara specifikaciji:

1. Q se odmah napuni, pa se u svakom intervalu pokreće po jedan WR.
2. Na 40 radnika rast staje, iako je Q i dalje pun. Procesa `WR.exe` u sistemu nikad nije bilo više od 40.
3. Kad se Q isprazni, u svakom intervalu se gasi po jedan WR.
4. Na kraju ostaje jedan radnik.

Kolona `wr_ukupno` u logu broji i proces koji se upravo gasi, a `wr_aktivni` ne. Na grafiku je `wr_aktivni`.

### 9.5 Test pragova

Pokrenuta su tri radnika, a zahtjevi stižu približno istom brzinom kojom se obrađuju (373 zahtjeva). Tokom slanja Q je bio na 65%, a broj radnika je ostao 3 u svih 13 mjerenja. Kad su zahtjevi prestali, Q se ispraznio i broj radnika je pao na 1.

![Popunjenost reda i broj radnika u testu pragova](../testovi/rezultati/pragovi.png)

### 9.6 Greške i gašenje

| Situacija | Očekivano i dobijeno |
|---|---|
| dimenzije 0×10, 10×(−5), 1001×10, 2147483647×2147483647 | veza zatvorena, LB radi dalje |
| granične dimenzije 1×1 i 1000×1000 | ispravni odgovori |
| korisnik naglo prekine vezu usred obrade | njegovi zahtjevi završeni, drugi korisnik dobija sve slike |
| korisnik pošalje 3 bajta i stane | veza zatvorena po isteku roka, ostali rade |
| korisnik traži dvije slike 1000×1000 i ne čita ih | zadržava jednog radnika do isteka roka, a drugi korisnik za to vrijeme dobija sliku za 0,02 s |
| nepoznat proces se javi na port 5060 | odbijen |
| pokretanje drugog LB-a | odbijeno, port je zauzet |
| nasilno ugašen jedini WR usred posla | zahtjev vraćen u red, novi WR ga obradio, sva 3 odgovora stigla |
| tri WR ugašena redom na istom zahtjevu | zahtjev odbačen i zapisan, korisniku zatvorena veza, sljedeći korisnik uslužen |
| Ctrl+C dok je Q pun i radi 8 ili više WR | dovršeno svih 40 primljenih zahtjeva, LB završio za 1,7 s |
| drugi Ctrl+C tokom dovršavanja | LB odmah prekida, primljeno 21 = prekinut 1 + ostalo u Q 20 |

### 9.7 Šta je testiranje otkrilo

- `lb_log.csv` se nije mogao čitati dok LB radi, jer je bio otvoren ekskluzivno. Sada je dozvoljeno čitanje.
- Prvi red loga je pokazivao 0 radnika, jer je TM kretala prije početnog radnika. Sada kreće poslije njega.
- Zahtjev radnika koji je pao se gubio. Sada ga preuzima drugi radnik.
- Interval TM niti je trajao oko 1,1 s umjesto 1 s, zbog sabiranja kratkih čekanja. Sada se računa prema satu.

### 9.8 Ručno testiranje

Prije testova prevesti projekat i otvoriti tri prozora u folderu `bin\Debug`. U PowerShell-u ispred naziva programa ide `.\`, na primjer `.\LB.exe`. Poslije svakog testa ugasiti LB sa Ctrl+C i provjeriti da piše `curenje memorije: nema`.

Broj radnika se u svakom trenutku vidi komandom:

```
tasklist /fi "imagename eq WR.exe"
```

| # | Prozor 1 | Prozor 2 | Šta treba vidjeti |
|---|---|---|---|
| 1 | `LB.exe` | `UR.exe 127.0.0.1 20 100 80 --razmak-ms 200` | UR ispisuje `primljeno=20/20, gresaka=0`. Sve vrijeme radi jedan WR. |
| 2 | `LB.exe` | `UR.exe 127.0.0.1 25 120 30 --razmak-ms 300`, a u prozoru 3 istovremeno `UR.exe 127.0.0.1 25 40 170 --razmak-ms 300` | Oba UR dobijaju po 25 odgovora bez grešaka. |
| 3 | `LB.exe --ne-salji` | `UR.exe 127.0.0.1 10000 100 100 --bez-odgovora` | LB svake sekunde ispisuje `pokrenut WR`, do 40. Zatim `gasim WR`, do jednog. Traje oko minut i po. |
| 4 | `LB.exe --obrada 15000` | `UR.exe 127.0.0.1 2 50 50`, pa za manje od 10 s u prozoru 3 `taskkill /f /pid <PID>` | PID radnika piše u ispisu LB-a. LB ispisuje `vracen u red` i pokreće novi WR, a UR za oko 40 s dobija oba odgovora. |
| 5 | `LB.exe` | `LB.exe` | Drugi LB javlja da port 5059 nije dostupan i završava. |
| 6 | `LB.exe` | `UR.exe 127.0.0.1 1 2000 10` | LB odjavljuje korisnika zbog neispravnih dimenzija i radi dalje. UR javlja da je veza zatvorena i ispisuje `GRESKA`, što je ovdje očekivano. |
| 7 | `LB.exe --obrada 1000 --ne-salji` | `UR.exe 127.0.0.1 100 100 100 --bez-odgovora`, pa poslije 10 s Ctrl+C u prozoru 1 | LB dovršava primljene zahtjeve. Na kraju je `primljeno` jednako `obradjeno`, a `tasklist` ne nalazi nijedan `WR.exe`. |

Za test 3 grafik se pravi iz loga koji nastaje u folderu iz kojeg je LB pokrenut:

```
python ..\..\testovi\plot.py lb_log.csv veliki_test.png
```

Rezultate ručnih testova upisati ovdje:

| # | Datum | Ishod | Napomena |
|---|---|---|---|
| 1 | | | |
| 2 | | | |
| 3 | | | |
| 4 | | | |
| 5 | | | |
| 6 | | | |
| 7 | | | |

### 9.9 Provjera prema specifikaciji

- [x] Tri tipa procesa, jedna instanca LB-a na portu 5059
- [x] Zahtjev sadrži dimenzije, odgovor dimenzije i sliku (bajtovi 0 do 9), i to korisniku koji ju je tražio
- [x] Sve na jednoj mašini, WR procese pokreće LB
- [x] Popunjenost Q se računa u odnosu na PV
- [x] Iznad 80% nastaju novi WR, najviše 2·PV
- [x] Ispod 30% gasi se po jedan WR po intervalu, dok ne ostane jedan
- [x] Mali test urađen i dokumentovan
- [x] Veliki test (10.000 zahtjeva) urađen i dokumentovan, sa grafikom
- [x] Bez zastoja, curenja memorije i zaostalih procesa u izvršenim testovima

## 10. Poznata ograničenja

- **Spor korisnik.** Korisnik koji ne čita odgovore zadržava radnike koji su obradili njegove zahtjeve, najviše 2 s, a zatim mu se veza zatvara. Ako su to jedini radnici, ostali korisnici za to vrijeme čekaju.
- **Broj korisnika.** LB prati do 1023 istovremena korisnika, koliko staje u `select`. Ostali čekaju da se mjesto oslobodi.
- **Gašenje.** Poslije Ctrl+C dovršavaju se zahtjevi koje je LB već primio, najduže 10 s. Zahtjevi koji su još u TCP baferu korisnika se ne obrađuju.
