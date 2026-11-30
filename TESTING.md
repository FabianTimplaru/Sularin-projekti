# Testausraportti


## Laitteisto ja anturi
### Anturin toimivuuden testaus (Prototyyppi 1)

Ensimmäisen prototyypin (pullonkorkki, puuruuvit ja Wago-liittimet) toimivuus testattiin upottamalla anturi veteen ja seuraamalla arvoja PuTTYlla. Ilmassa ADC-lukemat pysyivät välillä 40–54 (n. 0,03–0,04 V), vedessä ne nousivat tasolle 2872–3129 (n. 2,3–2,5 V) ja palasivat noston jälkeen takaisin lähtötasolle. Mittausperiaate todettiin toimivaksi, mutta samalla huomattiin, etteivät puuruuvit pysyneet kunnolla Wago-liittimissä ja aiheuttivat yhteyskatkoksia. Tämän takia toiseen prototyyppiin vaihdettiin M6-pultit, mutterikiinnitys ja tukeva muovilevy.

### Vastuksen valinta ja kalibrointi

Sopivan kiinteän vastuksen arvioimiseksi anturin resistanssi mitattiin ensin yleismittarilla kuivahkossa (216 kΩ) ja kastellussa mullassa (35 kΩ), minkä perusteella alustavaksi arvoksi laskettiin n. 87 kΩ. Käytännön kokeissa parhaan mittausalueen antoi kuitenkin ADC-pinnin ja maan väliin kytketty 2,2 kΩ vastus, jolla lukemat asettuivat välille 1300–3400.

Kalibrointi tehtiin 700 grammalla multaa lisäämällä vettä asteittain 400 grammaan saakka ja ottamalla joka tasolla 15 mittausta (kolme viiden mittauksen sarjaa, välissä anturin poisto ja mullan sekoitus). Tuloksiin sovitetun 2. asteen polynomiregression selitysasteeksi saatiin $R^2 = 0,9696$. Testissä huomattiin silti selvää hajontaa anturin asettelun ja mullan tiiviyden takia: esimerkiksi 25 g vedenlisäyksellä viiden mittauksen keskiarvot vaihtelivat välillä 1476–1849.   

## Firmware



### Paikallinen backend-testaus: POST- ja GET-pyynnöt sekä verkon palautuminen 18.11.2026

Firmwaren yhteystestaus (POST- ja GET-pyynnöt) suoritettiin käyttäen laitetta, PuTTYa, Postmania ja paikallista backend-palvelinta.

Aluksi Picon POST-pyyntöjä testattiin [Postman Echon / Postmanin mock-palvelimen] kautta, jolloin todettiin Picon pystyvän lähettämään tietoja verkon yli. Tämän jälkeen siirryttiin testaamaan paikallista backend-palvelinta. Postmanin avulla varmistettiin ensin, että backend vastaa GET- ja POST-pyyntöihin oikein, minkä jälkeen Picon pyyntöjä verrattiin Postmanissa toimiviin pyyntöihin, korjattiin niiden muoto vastaavaksi ja testattiin lähetystä backendille.

Testauksessa varmistettiin mittaustulosten siirtyminen backendille sekä laitteen `minMoistureThreshold`-raja-arvon päivittyminen backendiltä. Testauksessa havaittiin kuitenkin, että backend-yhteyden katketessa Picon verkkoyhteys lamaantui pysyvästi, jos palvelin ei palannut linjoille ennen seuraavaa lähetysyritystä. Tutkimisen jälkeen syyksi paljastui verkon varauslippu, joka ei vapautunut virhetilanteessa koskaan.

Tämän takia laitteelle toteutettiin aikakatkaisutoiminto, joka vapauttaa verkkoyhteyden uusia yrityksiä varten, jos palvelin ei vastaa. Lopullisessa tuotteessa aikakatkaisun pituus on 90 sekuntia Renderin lepotilasta heräämisen vuoksi.

### DHT11-ajuri ja BOOTSEL-kalibrointi

DHT11-ajurin testauksessa varmistettiin aikakatkaisut, tarkistussumma sekä virheellisten lukemien suodatus, jotta puuttuva anturi tai virheellinen luku (esim. $0\ ^\circ\text{C}$ / 0 %) ei jumita ohjelmaa tai vääristä keskiarvoja. Käyttäjäkalibrointia varten testattiin Picon `BOOTSEL`-painikkeen lukeminen sekä lyhyen, 5 sekunnin ja 10 sekunnin painalluksen tunnistus yhdessä sisäisen LED-sekvensserin kanssa.

### HTTPS/TLS-yhteystestaus Renderiin

Paikallisen palvelimen jälkeen firmware siirrettiin käyttämään julkaistua Render-backendiä (`sularin-backend.onrender.com`, portti 443). Testauksen alussa DNS-nimenselvitys epäonnistui, koska konfiguraatiossa olleeseen osoitteeseen oli jäänyt `https://`-etuliite ja lopun vinoviiva. Kun osoite korjattiin pelkäksi verkkotunnukseksi, TLS-kättely onnistui: `GET /api/settings` palautti tilakoodin `200` ja päivitti backendistä raja-arvon (28 %) Picolle, ja `POST /api/measurements` palautti `201`. Datan tallentuminen varmistettiin vielä backendin `/api/measurements/latest`-osoitteesta.

## Backend ja Frontend

### Backendin rajapinta- ja tietokantatestaus

Julkaistun Render-palvelimen ja Supabasen PostgreSQL-tietokannan toiminta testattiin Postmanilla ja selaimella. Testauksessa varmistettiin `GET`-, `POST`- ja `PATCH`-rajapintojen sekä SSE-virran toiminta, Zod-validoinnin rajat (lämpötila $0\text{–}50\ ^\circ\text{C}$, ilmankosteus 0–100 %, mullankosteus 0–100 %, ADC 0–4095) sekä virheellisten tokenien hylkääminen. Samalla varmistettiin, että tiedot säilyvät palvelimen uudelleenjulkaisun yli.

### Frontendin testaus

Verkkokäyttöliittymästä testattiin mittaushistorian haku, kaavioiden päivittyminen, reaaliaikainen SSE-yhteys sekä kosteusrajan säätäminen liukusäätimellä (10–50 %). Lisäksi tarkistettiin tilavalojen toiminta: palvelinvalo reagoi SSE-yhteyden katkeamiseen ja palautumiseen, ja anturivalo vaihtuu punaiseksi, jos viimeisimmästä mittauksesta on kulunut yli 11 minuuttia.
