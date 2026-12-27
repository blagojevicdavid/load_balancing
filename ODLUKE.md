# Odluke pri implementaciji

Ovdje su odluke koje nisu očigledne iz specifikacije i dizajna, sa razlogom za svaku.

## Sprečavanje trka i zastoja

| # | Odluka | Razlog |
|---|---|---|
| 1 | `SHUTDOWN` radniku šalje nit H kad izlazi, a ne TM. | Kad TM izađe iz kritične sekcije, TA može osloboditi istog radnika ako je baš tada pao, pa bi TM koristio oslobođenu memoriju. TA čeka kraj niti H prije oslobađanja, pa je kod nje to bezbjedno. Na soket radnika tako piše samo jedna nit. Isto piše i u tekstu dizajn dokumenta. |
| 2 | Žeton za gašenje (`ReleaseSemaphore`) TM pušta unutar `evid.cs`. | Isti razlog kao pod 1. Poziv ne blokira, pa je dozvoljen u kritičnoj sekciji. |
| 3 | H prvo mijenja stanje u `ZAUZET`, pa tek onda vadi zahtjev iz Q. Ako se radnik gasi, H vraća samo žeton `semPodaci`. | Vraćanje zahtjeva sa `kb_push` bi moglo zauvijek blokirati H ako je TU u međuvremenu popunila Q, a pri gašenju LB-a više niko ne prazni red. Ovako zahtjev ne napušta Q i redoslijed ostaje isti. |
| 4 | `trenutni` pokazuje na polje `posao` u strukturi `Radnik`, a ne na lokalnu promjenljivu niti H. | Kad radnik padne, `trenutni` se čita poslije završetka niti H. Njen stek tada više ne postoji. |
| 5 | Dodata je funkcija `kb_zatvori` i polje `zatvoren`. | Pri gašenju TU može čekati u `kb_push` na punom Q. Zastavica `gKrajPrijema` je sama ne bi probudila, pa se LB nikad ne bi ugasio. |
| 6 | WR se pokreće sa `CREATE_SUSPENDED`, upiše u listu čekanja (`pending`), pa tek onda pušta sa `ResumeThread`. | Inače `HELLO` može stići prije upisa u listu i radnik bi bio odbijen. |
| 7 | Prelaz iz liste čekanja u mapu je u jednoj kritičnoj sekciji. | Između dva odvojena koraka TM bi vidio jednog radnika manje i mogao pokrenuti proces preko 2·PV. |
| 8 | Gašenje: prvo se čeka kraj TU, TA i TM, a onda `main` uklanja radnike. | Inače bi `main` i TA istovremeno uklanjali istog radnika. |
| 9 | Ako se dovršavanje prekine, prazni se Q i oslobađaju reference njegovih zahtjeva. | Neobrađeni zahtjevi drže `KontekstKorisnika`, pa bi memorija i soketi curili. |

## Pravila skaliranja

| # | Odluka | Razlog |
|---|---|---|
| 10 | Granica 2·PV se poredi sa **ukupnim** brojem (i radnici u gašenju), a pravilo „ostaje jedan” sa brojem **aktivnih**. Radnik izlazi iz mape tek kad mu se proces završi. | Specifikacija kaže najviše 2·PV procesa. Poređenje samo sa aktivnim dozvoljava kratko prekoračenje. |
| 11 | Ako nema nijednog aktivnog radnika, TM pokreće novog bez obzira na popunjenost. | Ako padne jedini radnik, a Q nije preko 80%, po osnovnim pravilima ga niko ne bi zamijenio i servis bi stao. |
| 12 | TM iz liste čekanja uklanja procese koji su završili prije `HELLO`. | Inače bi se zauvijek računali kao aktivni. |

## Mreža i robusnost

| # | Odluka | Razlog |
|---|---|---|
| 13 | `SO_EXCLUSIVEADDRUSE` umjesto `SO_REUSEADDR`. | Na Windowsu `SO_REUSEADDR` dozvoljava da dva procesa slušaju isti port. Specifikacija traži jednu instancu LB-a, pa drugi LB sada odmah prijavi grešku. |
| 14 | LB sluša samo na `127.0.0.1`. | Cijeli servis je po specifikaciji na jednoj mašini. Izbjegava se i upit Windows zaštitnog zida. |
| 15 | `TCP_NODELAY` na svim vezama. | Zaglavlje i slika idu kao dva `send` poziva. Nagle-ov algoritam može zadržati drugi dok ne stigne potvrda prvog, a TA za to vrijeme čeka. |
| 16 | Listen soketi su neblokirajući, a prihvaćeni se vraćaju u blokirajući režim. | Ako klijent odustane između `select` i `accept`, blokirajući `accept` bi zaustavio nit. |
| 17 | Rokovi `SO_RCVTIMEO` i `SO_SNDTIMEO` na vezama. Poslije neuspjelog slanja korisniku se više ne šalje (`prekinut`) i veza se zatvara. | Korisnik koji pošalje pola poruke ili ne čita odgovore inače bi trajno zaustavio TU ili radnike, a time i ostale korisnike. |
| 18 | TA prihvata samo radnike čiji je PID u listi čekanja i samo `DONE` koji odgovara poslatom poslu. | Dimenzije iz poruke određuju veličinu `malloc`, pa se ne smiju uzeti bez provjere. |
| 19 | WR se pokreće sa `CREATE_NEW_PROCESS_GROUP`. | Ctrl+C inače dobijaju svi procesi u konzoli, pa bi radnici nestali prije nego što ih LB uredno ugasi. |
| 20 | WR koji se ne ugasi za 5 s završava se sa `TerminateProcess`. | Da ne ostane zaostao proces. Za razliku od `TerminateThread`, ne ostavlja zauzete kritične sekcije u LB-u. |

## Pouzdanost

| # | Odluka | Razlog |
|---|---|---|
| 21 | Zahtjev radnika koji je pao vraća se na početak Q (`kb_vrati`) u rezervu niza, bez čekanja na `semMjesta`. | Vraćanje radi TA. Kad bi čekala mjesto u punom Q, radnici ne bi dobili žetone, niko ne bi praznio red i nastao bi deadlock. |
| 22 | Zahtjev se odbacuje poslije tri pala radnika i korisniku se zatvara veza. | Zahtjev koji obara radnike inače bi ih obarao unedogled. |
| 23 | Sliku korisniku šalje nit H, a ne TA. | Tako piše i u dizajn dokumentu. TA opslužuje sve radnike, pa bi je korisnik koji ne čita zaustavio do isteka roka. |
| 24 | Poslije Ctrl+C dovršavaju se primljeni zahtjevi, uz rok od 10 s. Drugi Ctrl+C prekida odmah. | Korisnici dobiju tražene slike, a gašenje je ipak vremenski ograničeno. |

## Sitnice

| # | Odluka | Razlog |
|---|---|---|
| 25 | Dodate su opcije `--wr` (početni broj radnika) i `--obrada` (trajanje obrade). | Testovi se pokreću sa drugim vrijednostima bez ponovnog prevođenja. |
| 26 | `gPrimljeno` se uvećava prije `kb_push`. | Inače bi u logu nakratko moglo biti `obradjeno > primljeno`. |
| 27 | Završna linija sa brojačima ide u konzolu, a ne u `lb_log.csv`. Dodat je brojač `izgubljeno`. | CSV ostaje ispravan za obradu. |
| 28 | TM se pokreće poslije početnih radnika. | Inače prvi red loga pokazuje 0 radnika. |
| 29 | UR provjerava multiskup poslatih dimenzija. Ako 30 s ne stigne nijedan odgovor, prijavljuje zastoj. | Tako UR primijeti i tuđu ili dupliranu sliku. |
| 30 | Stanje `WR_POKRECE_SE` postoji u enumu, ali se ne dodjeljuje. | To stanje predstavlja pripadnost listi čekanja, jer struktura `Radnik` nastaje tek poslije `HELLO`. |
| 31 | Hash funkcija je ostala `kljuc % 64`. | `SOCKET` vrijednosti na Windowsu su umnošci broja 4, pa se koristi svaka četvrta kanta. Za najviše 40 radnika liste ostaju kratke. |

## Dopune u odnosu na `LB_dizajn.pdf`

- Poruka `MSG_HELLO`, kojom se radnik predstavlja PID-om, da LB poveže soket sa procesom.
- Lista čekanja pokrenutih, a još nepovezanih radnika.
- Nit TA prihvata radnike i prima `DONE`, pa sliku predaje niti H. Jedna nit sa `select` tako odmah primijeti i pad radnika.
