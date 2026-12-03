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

### HTTPS/TLS-yhteystestaus Renderiin 28.11.2026

Paikallisen palvelimen jälkeen firmware siirrettiin käyttämään julkaistua Render-backendiä (`sularin-backend.onrender.com`, portti 443). Testauksen alussa DNS-nimenselvitys epäonnistui, koska konfiguraatiossa olleeseen osoitteeseen oli jäänyt `https://`-etuliite ja lopun vinoviiva. Kun osoite korjattiin pelkäksi verkkotunnukseksi, TLS-kättely onnistui: `GET /api/settings` palautti tilakoodin `200` ja päivitti backendistä raja-arvon (28 %) Picolle, ja `POST /api/measurements` palautti `201`. Datan tallentuminen varmistettiin vielä backendin `/api/measurements/latest`-osoitteesta.

### Hälytys-LEDin hystereesi ja raja-arvon etäpäivitys 1.12.2026

Hälytys-LEDin toimintaa ja 5 prosenttiyksikön hystereesiä testattiin kytkemällä DIY-mullankosteusanturiin 2 kΩ vastus, jolla saatiin tasainen noin 18 % kosteuslukema (ADC ~2123–2131). Samalla testattiin kosteusrajan (`minMoistureThreshold`) etäpäivitystä Render-backendiin Postmanin `PATCH /api/settings` -pyynnöllä.

Testin eteneminen:
- **Lähtötilanne (raja 30 %, kosteus ~18 %):** Hälytys-LED palaa.
- **Raja 30 % → 10 %:** Pico haki uuden raja-arvon backendistä ja LED sammui odotetusti.
- **Raja 10 % → 20 %:** LED syttyi välittömästi uuden raja-arvon saavuttua (18 % < 20 %).
- **Raja 20 % → 15 %:** Kosteuden vaihdellessa 17–19 % välillä LED pysyi päällä, koska hystereesin takia sammumisraja oli 20 % (15 % + 5 %).
- **Raja 15 % → 13 %:** Sammumisrajaksi tuli 18 % (13 % + 5 %). LED pysyi päällä kaikilla alle 18 % lukemilla ja sammui heti kosteuden ylittäessä 18 % rajan.

Sarjaporttiloki viimeisestä vaiheesta (raja 13 %, sammumisraja 18 %):

```text
Lahetetaan tulosten keskiarvot...
Lahetetaan mittaus: {"token":"***","temp":22,"airHumidity":40,"soilMoisture_adc":2129,"soilMoisture_percent":18}
HTTP-vastaus: 201
Mittaus tallennettu backendiin!
Haetaan asetukset backendista...
Lampotila: 22 C
Ilmankosteus: 40 %
Mullan kosteus (raaka-arvo): 2130, Voltit 1.72 V, Suhteellinen kosteus 17.98 %  <-- LED päällä
HTTP-vastaus: 200
Uusi raja-arvo kayttoon: 13 %
...
Mullan kosteus (raaka-arvo): 2127, Voltit 1.71 V, Suhteellinen kosteus 17.84 %  <-- LED pysyy päällä
Mullan kosteus (raaka-arvo): 2123, Voltit 1.71 V, Suhteellinen kosteus 17.66 %
Mullan kosteus (raaka-arvo): 2128, Voltit 1.71 V, Suhteellinen kosteus 17.89 %
Mullan kosteus (raaka-arvo): 2131, Voltit 1.72 V, Suhteellinen kosteus 18.02 %  <-- LED sammui
```
Hystereesi (+5 %) ja raja-arvon päivittyminen Renderin kautta Picolle toimivat suunnitellusti. Samalla varmistui, että mittausdatan lähetys (POST → 201), asetusten haku (GET → 200) sekä estämätön anturiluku toimivat samanaikaisesti.

## Backend ja Frontend

### Backendin rajapinta- ja tietokantatestaus

Julkaistun Render-palvelimen ja Supabasen PostgreSQL-tietokannan toiminta testattiin Postmanilla ja selaimella. Testauksessa varmistettiin `GET`-, `POST`- ja `PATCH`-rajapintojen sekä SSE-virran toiminta, Zod-validoinnin rajat (lämpötila $0\text{–}50\ ^\circ\text{C}$, ilmankosteus 0–100 %, mullankosteus 0–100 %, ADC 0–4095) sekä virheellisten tokenien hylkääminen. Samalla varmistettiin, että tiedot säilyvät palvelimen uudelleenjulkaisun yli.

### Frontendin testaus

Verkkokäyttöliittymästä testattiin mittaushistorian haku, kaavioiden päivittyminen, reaaliaikainen SSE-yhteys sekä kosteusrajan säätäminen liukusäätimellä (10–50 %). Lisäksi tarkistettiin tilavalojen toiminta: palvelinvalo reagoi SSE-yhteyden katkeamiseen ja palautumiseen, ja anturivalo vaihtuu punaiseksi, jos viimeisimmästä mittauksesta on kulunut yli 11 minuuttia.


## Koko järjestelmän testaus

Testattiin koko järjestelmän yhteistoimintaa: Pico 2 W → Render (backend & Supabase) → GitHub Pages (frontend) → Pico 2 W.

- **Mittaustietojen kulku:** Pico lähetti mittaustiedot normaalisti Render-backendille, ja ne näkyivät oikein verkkokäyttöliittymässä.
- **Simuloidun datan suodatus:** Tietokantaan tallennettu simuloitu mittaushistoria näkyi käyttöliittymässä, ja sen sai suodatettua pois oikeiden mittausten tieltä.
- **Raja-arvon muuttaminen frontendistä:** Mullankosteuden alarajaa (`minMoistureThreshold`) pystyi muuttamaan käyttöliittymän kautta Write API -avaimella (`SETTINGS_TOKEN`). Muutoksen tallentuminen Renderin backendiin varmistettiin myös Postmanilla (`GET /api/settings`).
- **Asetuksen päivittyminen laitteelle:** Käyttöliittymästä tehty raja-arvon muutos päivittyi automaattisesti Picolle, kun laite lähetti seuraavan mittauksen backendille ja haki samalla ajantasaiset asetukset.

Testauksen perusteella järjestelmän koko tiedonkulkuketju ja perustoiminnallisuudet toimivat suunnitellusti.


## Käyttäjä kalibroinin testaus

Pitämällä bootsel painiketta pohjassa 5 sekuntia Picon oma LED sammui ja laite siirtyi kalibrointi tilaan. Ohjeet tuli näkyviin sarjaporttilokiin. Kokeilin ensin molempien arvojen kalibrointia.

```text
Siirrytään kalibrointitilaan.
10 sekuntia painiketta pohjassa palautetaan tehdasasetukset.
Aseta anturi KUIVAAN ja paina nappia
Siirry tallentamatta kuivaa arvoa painamalla 5 sekuntia painiketta
Kalibrointi aikakatkaistiin. Palataan normaaliin tilaan.
```
Huomasin, että aikakatkaisun rajaksi asetettu 10 sekuntia on liian lyhyt aika. Muutaman yrityksen jälkeen onnistuin toimimaan sen rajoissa, mutta aikaa täytyy pidentää käyttäjä helppouden vuoksi. 
```text
Siirrytään kalibrointitilaan.
10 sekuntia painiketta pohjassa palautetaan tehdasasetukset.
Aseta anturi KUIVAAN ja paina nappia
Siirry tallentamatta kuivaa arvoa painamalla 5 sekuntia painiketta
Kalibrointi aikakatkaistiin. Palataan normaaliin tilaan.
Siirrytään kalibrointitilaan.
10 sekuntia painiketta pohjassa palautetaan tehdasasetukset.
Aseta anturi KUIVAAN ja paina nappia.
Siirry tallentamatta kuivaa arvoa painamalla 5 sekuntia painiketta.
Kuiva arvo tallennettu 3417!
Aseta anturi MARKAAN ja paina nappia.
Märkä arvo tallennettu 3784!
Palataan takaisin normaaliin tilaan.
```
Sen jälkeen kokeilin kalibroida pelkästään märän arvon, jolloin ohitin kuivan kalibroinnin painamalla uudestaan 5 sekuntia. 

```text
Siirrytään kalibrointitilaan.
10 sekuntia painiketta pohjassa palautetaan tehdasasetukset.
Aseta anturi KUIVAAN ja paina nappia
Siirry tallentamatta kuivaa arvoa painamalla 5 sekuntia painiketta
Arvoa ei tallennettu. Kuiva-arvo on 3417.
Aseta anturi MARKAAN ja paina nappia.
Lopeta kalibrointi tallentamatta markaa arvoa painamalla 5 sekuntia painiketta.
Märkä arvo tallennettu 3763!
Palataan takaisin normaaliin tilaan.
```

Viimeisenä koitin palautusta tehdasasetuksiin. 
```text
Siirrytään kalibrointitilaan.
10 sekuntia painiketta pohjassa palautetaan tehdasasetukset.
Tehdasasetukset palautettu!
Kuiva: 1342 Märkä: 3200
```
Yhteenvetona kalibrointi toimii suunnitellusti ja ohjeet ovat selkeät. Muutettava asia on pidentää aikakatkaisua. 
