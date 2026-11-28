# Sularin – Backend

Sularin-projektin backend toimii Raspberry Pi Pico 2 W:n, tietokannan ja verkkokäyttöliittymän välisenä rajapintana. Sen tehtävänä on vastaanottaa anturimittauksia, tarkistaa niiden oikeellisuus, tallentaa mittaushistoria sekä välittää mittaustiedot ja käyttäjän määrittämä mullan kosteuden raja-arvo järjestelmän eri osien välillä.

Backend on toteutettu Node.js:llä, Expressillä ja TypeScriptillä. Tiedot tallennetaan Supabasen PostgreSQL-tietokantaan, ja palvelin on julkaistu Render-pilvipalveluun.

**Julkaistu API:** https://sularin-backend.onrender.com

## 1. Backendin toteutus

### 1.1 Käytetyt teknologiat

| Teknologia | Käyttötarkoitus projektissa |
|---|---|
| Node.js | JavaScript-palvelinsovelluksen suoritusympäristö |
| Express | HTTP-palvelin, REST-rajapinnat ja pyyntöjen käsittely |
| TypeScript | Tietotyyppien määrittely ja tyyppiturvallisuus kehitystyössä |
| Zod | Vastaanotettujen tietojen validointi suorituksen aikana |
| pg (node-postgres) | PostgreSQL-tietokantayhteydet ja SQL-kyselyt |
| dotenv | Ympäristömuuttujien lataaminen kehitysympäristössä |
| CORS | Selaimesta tehtävien eri originien välisten pyyntöjen hallinta |
| SSE (Server-Sent Events) | Uusien mittausten reaaliaikainen välittäminen frontendille |

### 1.2 Järjestelmäarkkitehtuuri

```mermaid
flowchart LR
    P[Pico 2 W] -->|HTTPS POST: mittaukset| B[Render: Express API]
    P -->|HTTPS GET: asetukset| B
    F[Frontend] -->|HTTPS GET ja PATCH| B
    B -->|SSE: uudet mittaukset| F
    B <-->|SQL / TLS| D[(Supabase PostgreSQL)]
```

Kuvassa esitetään järjestelmän tavoitearkkitehtuuri. Backend on julkaistu ja testattu Renderissä. Picon ja frontendin yhteydet julkaistuun palveluun viimeistellään erillisinä integraatiotehtävinä.

Kaikki tietokantatoiminnot kulkevat backendin kautta. Pico ja frontend eivät tarvitse suoraa tietokantayhteyttä tai tietokannan tunnuksia. Ratkaisulla erotetaan anturien toiminta, tietojen käsittely ja käyttöliittymä toisistaan, jolloin järjestelmän osia voidaan kehittää itsenäisesti yhteisen rajapinnan avulla.

### 1.3 Express-palvelin ja REST API

Palvelimen pääasiallinen toiminnallisuus sijaitsee tiedostossa `backend/src/server.ts`. Express käsittelee saapuvat HTTP-pyynnöt niiden metodin ja osoitteen perusteella. REST-rajapinnan avulla voidaan hakea mittauksia ja asetuksia, lähettää uusia mittauksia sekä muuttaa mullan kosteuden raja-arvoa.

Palvelimen toiminnallisuus on jaettu seuraaviin osiin:

| Tiedosto tai hakemisto | Tehtävä |
|---|---|
| `src/server.ts` | HTTP-rajapinnat, tunnistautuminen, SSE ja virheenkäsittely |
| `src/schemas/` | Mittausten ja asetusten Zod-validointisäännöt |
| `src/types/` | TypeScript-tyyppimääritykset |
| `src/storage/db.ts` | Tietokantayhteyden muodostaminen ja yhteysallas |
| `src/storage/measurement.store.ts` | Mittausten tallentaminen ja hakeminen |
| `src/storage/settings.store.ts` | Asetusten tallentaminen ja hakeminen |
| `src/scripts/seedMeasurements.ts` | Simuloidun mittaushistorian luominen |
| `sql/` | Tietokannan rakenteen SQL-migraatiot |

Expressin `express.json()`-väliohjelmisto muuntaa JSON-muotoiset pyynnöt käsiteltävään muotoon. Zod tarkistaa vastaanotettujen tietojen tyypit, pakolliset kentät ja sallitut arvovälit ennen tietokantaan tallentamista. TypeScript täydentää validointia tarkistamalla ohjelmakoodissa käytettävien tietorakenteiden tyypit kehitysvaiheessa.

### 1.4 Mittausten käsittely

Kun Pico lähettää uuden mittauksen POST-pyynnöllä, backend käsittelee sen seuraavasti:

1. Express vastaanottaa JSON-muotoisen mittauspyynnön.
2. Zod tarkistaa mittaustietojen rakenteen ja arvot.
3. Backend vertaa pyynnössä olevaa tokenia ympäristömuuttujassa määritettyyn `API_TOKEN`-arvoon.
4. Hyväksyttyyn mittaukseen lisätään palvelimen muodostama aikaleima.
5. Mittaus tallennetaan PostgreSQL-tietokantaan.
6. Tallennettu mittaus välitetään frontendille SSE-tapahtumana.
7. Picolle palautetaan HTTP-vastaus `201 Created`.

Virheellistä tai luvatonta mittausta ei tallenneta. API-tokenia ei tallenneta mittaustietojen yhteyteen. Backend ei laske anturin kosteusarvoa uudelleen, vaan vastaanottaa Picon laskeman prosenttiarvon ja ADC-raaka-arvon.

```mermaid
flowchart TD
    A[POST /api/measurements] --> B{Zod-validointi}
    B -->|Virheellinen| C[400 Bad Request]
    B -->|Kelvollinen| D{API-token oikein?}
    D -->|Ei| E[401 Unauthorized]
    D -->|Kyllä| F[Aikaleiman lisääminen]
    F --> G[(Tallennus PostgreSQL-tietokantaan)]
    G --> H[SSE-tapahtuman lähetys]
    H --> I[201 Created]
```

### 1.5 Asetusten hallinta

Backend ylläpitää mullan kosteuden alarajaa (`minMoistureThreshold`), jonka perusteella Pico ohjaa LED-varoitusta. Frontend voi hakea nykyisen raja-arvon GET-pyynnöllä ja muuttaa sitä tunnistautumista edellyttävällä PATCH-pyynnöllä.

Asetuksen sallittu arvoväli on 10–50 %. Backend validoi uuden arvon Zodilla ja tallentaa sen tietokantaan. Pico hakee asetuksen säännöllisesti, jolloin frontendissä tehty muutos voidaan ottaa käyttöön ilman firmwaren uudelleenohjelmointia.

### 1.6 Reaaliaikaiset mittaukset (SSE)

Frontendin reaaliaikainen päivitys on toteutettu Server-Sent Events -tekniikalla. Toisin kuin säännöllisessä polling-toteutuksessa, jossa frontend hakee tietoja toistuvasti, SSE-yhteys pidetään avoimena ja backend lähettää uuden tapahtuman aina onnistuneen mittaustallennuksen jälkeen.

Palvelin ylläpitää aktiivisten SSE-yhteyksien joukkoa (`Set<Response>`). Uusi mittaus muunnetaan JSON-muotoon ja lähetetään kaikille yhteydessä oleville asiakkaille `measurement`-nimisenä tapahtumana. Sulkeutuneet yhteydet poistetaan joukosta.

SSE vähentää tarpeettomia mittaushistorian hakupyyntöjä. Mittaushistoria haetaan erikseen sivun avautuessa ja tarvittaessa yhteyskatkoksen jälkeen, sillä backend ei toista aikaisempia SSE-tapahtumia automaattisesti.

### 1.7 Tietoturva ja virheenkäsittely

Mittausten lähettämiseen ja asetusten muuttamiseen käytetään erillisiä tunnisteita. Picon mittauspyyntö tunnistetaan `API_TOKEN`-arvolla ja asetusten muuttaminen `SETTINGS_TOKEN`-arvolla, joka välitetään HTTP-pyynnön `Authorization`-otsakkeessa.

Rajapinnan lukutoiminnot ovat julkisia. CORS-asetuksilla määritellään frontendin sallitut originit ympäristömuuttujan `ALLOWED_ORIGINS` avulla. CORS rajoittaa selaimessa suoritettavan JavaScriptin pääsyä rajapinnan vastauksiin, mutta ei korvaa tunnistautumista.

Salaiset tunnisteet ja tietokannan yhteystiedot säilytetään ympäristömuuttujissa, ei julkisessa lähdekoodissa. Virheelliset pyynnöt hylätään asianmukaisilla HTTP-tilakoodeilla. Keskitetty Express-virheenkäsittely palauttaa yleisen virheilmoituksen ja kirjaa tarkemmat palvelinvirheet lokiin.

## 2. PostgreSQL-tietokanta ja Supabase

### 2.1 Tietokantaratkaisun valinta

Backendin ensimmäisessä versiossa mittaukset ja asetukset säilytettiin palvelimen keskusmuistissa. Tämä soveltui rajapinnan kehittämiseen ja testaamiseen, mutta palvelimen uudelleenkäynnistyessä tiedot katosivat.

Pysyvä tallennus toteutettiin PostgreSQL-relaatiotietokannalla, joka sijaitsee Supabasen pilvipalvelussa. Näin mittaushistoria ja käyttäjän asetukset säilyvät palvelimen uudelleenkäynnistyksissä ja uusissa julkaisuissa. Tietokanta on erillään Renderissä suoritettavasta palvelinsovelluksesta.

### 2.2 Tietokantayhteyden toteutus

Express yhdistetään PostgreSQL-tietokantaan `pg`-kirjaston avulla. Yhteys muodostetaan tiedostossa `src/storage/db.ts` käyttämällä ympäristömuuttujaa `DATABASE_URL`, joka sisältää Supabasen tietokannan yhteysosoitteen ja tarvittavat tunnistautumistiedot.

Tietokantayhteyksiä hallitaan yhteysaltaalla (`Pool`), jonka enimmäiskoko on viisi yhteyttä. Yhteysallas mahdollistaa olemassa olevien yhteyksien uudelleenkäytön sen sijaan, että jokaiselle HTTP-pyynnölle muodostettaisiin erillinen uusi tietokantayhteys.

Tietokantaliikenne suojataan TLS-salauksella. Supabasen CA-sertifikaatti on tallennettu tiedostoon `backend/certs/supabase-ca.crt`, ja tietokantayhteys on määritetty tarkistamaan palvelimen sertifikaatti (`rejectUnauthorized: true`).

Tietokantatoiminnot on erotettu omiin storage-tiedostoihinsa. Express-rajapinnat kutsuvat niiden funktioita, jotka suorittavat tarvittavat SQL-kyselyt. Mittausten lisäämisessä ja asetusten päivittämisessä käytetään parametrisoituja SQL-kyselyitä, jolloin käyttäjän antamia arvoja ei liitetä suoraan SQL-lauseisiin.

### 2.3 Tietokannan rakenne

Tietokanta koostuu kahdesta taulusta. Rakenne on määritelty versionhallintaan tallennetuissa SQL-migraatioissa:

| Migraatio | Sisältö |
|---|---|
| `001_create_measurements.sql` | Mittaustaulu ja aikaleimaindeksi |
| `002_create_settings.sql` | Asetustaulu ja oletusasetus |
| `003_add_simulation_flag.sql` | Simuloitujen mittausten tunniste |

**measurements**

| Sarake | Tietotyyppi | Kuvaus |
|---|---|---|
| `id` | BIGINT | Automaattisesti muodostettava pääavain |
| `temp` | DOUBLE PRECISION | Lämpötila, 0–50 °C |
| `air_humidity` | DOUBLE PRECISION | Suhteellinen ilmankosteus, 0–100 % |
| `soil_moisture_adc` | INTEGER | ADC-raaka-arvo, 0–4095 |
| `soil_moisture_percent` | DOUBLE PRECISION | Mullan kosteus, 0–100 % |
| `timestamp` | TIMESTAMPTZ | Mittauksen aikaleima |
| `is_simulated` | BOOLEAN | Simulaatiotunniste, oletusarvo `false` |

Mittaustaulun aikaleimalle on luotu indeksi nopeuttamaan aikajärjestykseen perustuvia hakuja. Mittausten arvovälejä rajoitetaan myös tietokannan `CHECK`-ehdoilla, joten virheellisiä mittausarvoja voidaan estää sekä sovellus- että tietokantatasolla.

**settings**

| Sarake | Tietotyyppi | Kuvaus |
|---|---|---|
| `id` | INTEGER | Pääavain, ainoa sallittu arvo on 1 |
| `min_moisture_threshold` | DOUBLE PRECISION | Kosteuden alaraja, 10–50 %, oletus 30 % |

Asetustaulussa on yksi asetusrivi. Raja-arvon muuttuessa olemassa oleva rivi päivitetään uuden rivin lisäämisen sijaan. Molemmissa tauluissa on otettu käyttöön PostgreSQL:n rivitason tietoturva (Row Level Security).

### 2.4 Simuloitu mittaushistoria

Frontendin ja kaavioiden testaamista varten toteutettiin TypeScript-pohjainen simulaatioskripti. Skripti muodostaa noin 90 päivän mittaushistorian viiden minuutin mittausvälillä eli 25 920 mittausta. Simulaatiossa mallinnetaan lämpötilan ja ilmankosteuden vaihtelua, mullan kuivumista, kastelutapahtumia sekä anturin mittauskohinaa. ADC-arvo muodostetaan firmwaren kalibrointimallin perusteella.

Simuloidut mittaukset merkitään tietokannassa arvolla `is_simulated = true`. Picon kautta saapuvissa mittauksissa käytetään oletusarvoa `false`. Rajapinnassa tieto palautetaan kentässä `isSimulated`.

Skripti voi esikatsella dataa tallentamatta sitä. Tallennus tapahtuu erikseen aktivoitavassa tilassa, jossa tietokannasta poistetaan vain aikaisemmat simuloidut mittaukset. Uusi simulaatiodata lisätään erissä yhden tietokantatransaktion sisällä. Oikeat mittaukset säilyvät, eikä ID-sekvenssiä nollata. Simulaatiota ei ajeta automaattisesti backendin julkaisun yhteydessä.

## 3. Backendin julkaisu Render-pilvipalveluun

### 3.1 Julkaisuratkaisu

Backend julkaistiin Renderin Web Service -palveluna, jotta rajapinta olisi käytettävissä internetin kautta ilman jatkuvasti käynnissä olevaa kehittäjän tietokonetta. Ratkaisu mahdollistaa Picon ja frontendin kehittämisen ja testaamisen eri verkoista yhteisen HTTPS-rajapinnan kautta.

Render yhdistettiin projektin GitHub-repositorioon ja sen `main`-haaraan. Koska repositorio sisältää backendin lisäksi firmwaren ja frontendin, palvelun juurihakemistoksi määritettiin `backend/`. Palvelu sijaitsee Frankfurtin alueella ja käyttää Renderin ilmaista palvelutasoa.

### 3.2 Julkaisuasetukset

Renderissä luotiin **New → Web Service** -toiminnolla Node.js-palvelu, johon yhdistettiin GitHub-repositorio `FabianTimplaru/Sularin-projekti`.

| Asetus | Käytetty arvo |
|---|---|
| Service name | `sularin-backend` |
| Language | Node |
| Branch | `main` |
| Region | Frankfurt (EU Central) |
| Root Directory | `backend/` |
| Build Command | `npm ci --include=dev && npm run build` |
| Start Command | `npm start` |
| Instance Type | Free |

Build-vaiheessa Render asentaa `package-lock.json`-tiedoston mukaiset riippuvuudet ja kääntää TypeScript-lähdekoodin JavaScriptiksi. Kehitysriippuvuudet sisällytetään asennukseen, koska TypeScript-kääntäjää tarvitaan build-vaiheessa. Start-komento käynnistää käännetyn palvelinsovelluksen (`node dist/server.js`).

### 3.3 Ympäristömuuttujat ja verkkoyhteydet

Renderin Environment-osioon määritettiin seuraavat ympäristömuuttujat:

| Muuttuja | Käyttötarkoitus |
|---|---|
| `DATABASE_URL` | Supabasen PostgreSQL-yhteys |
| `API_TOKEN` | Picon mittauspyyntöjen tunnistaminen |
| `SETTINGS_TOKEN` | Asetusten muuttamiseen vaadittava tunniste |
| `ALLOWED_ORIGINS` | Sallitut frontend-origin-osoitteet pilkuilla eroteltuna |
| `NODE_VERSION` | Palvelussa käytettävän Node.js-version määrittäminen |

Render määrittää itse `PORT`-ympäristömuuttujan. Express lukee portin ympäristömuuttujasta ja kuuntelee kaikkia verkkorajapintoja osoitteessa `0.0.0.0`. Nykyisessä julkaisussa palvelimen sisäinen portti on 10000. Pico ja frontend eivät kuitenkaan käytä tätä porttia, vaan muodostavat yhteyden Renderin julkiseen HTTPS-osoitteeseen portin 443 kautta. Render huolehtii julkisen HTTPS-yhteyden TLS-sertifikaatista.

### 3.4 Julkaisun toiminnan varmistaminen

Kun palvelu oli määritetty, Render käynnisti build- ja julkaisuprosessin. Onnistunut julkaisu vahvistettiin palvelulokeista ilmoituksella `Your service is live` sekä selaimella avaamalla julkinen API-osoite.

Tietokantayhteys varmistettiin hakemalla tallennetut mittaukset ja asetukset Renderin rajapinnan kautta. Julkaistut POST-, PATCH- ja SSE-rajapinnat testattiin Postmanilla. Palvelu julkaistiin uudelleen ympäristömuuttujien muutoksen jälkeen ja sen toiminta tarkistettiin uudelleen.

Palvelun päivitykset tehdään GitHubin `main`-haaran kautta. Render voi julkaista muutokset automaattisesti, jos Auto-Deploy on käytössä, tai julkaisu voidaan käynnistää Manual Deploy -toiminnolla. Mittaushistoria ja asetukset sijaitsevat Supabasessa, joten niitä ei tarvitse luoda uudelleen backendin julkaisun yhteydessä.

Renderin ilmainen palvelutaso voi siirtyä lepotilaan noin 15 minuutin käyttämättömyyden jälkeen. Ensimmäinen pyyntö lepotilan jälkeen voi viivästyä noin minuutin. Tämä on huomioitava Picon ja frontendin yhteysvirheiden käsittelyssä. Erillistä pysyvää levytilaa ei tarvita, koska pysyvä data sijaitsee Supabasessa.

## 4. Julkaistun rajapinnan käyttö ja integraatio

Kaikki järjestelmän osat käyttävät samaa API:n perusosoitetta:

```
https://sularin-backend.onrender.com
```

### 4.1 REST-rajapinnat

| Metodi | Polku | Kuvaus | Tunnistautuminen |
|---|---|---|---|
| GET | `/` | Palvelimen toiminnan tarkistus | Ei |
| GET | `/api/status` | Palvelimen tilatiedot | Ei |
| GET | `/api/measurements` | Mittaushistoria aikajärjestyksessä | Ei |
| GET | `/api/measurements/latest` | Viimeisin mittaus | Ei |
| GET | `/api/measurements/stream` | Uudet mittaukset SSE-yhteydellä | Ei |
| POST | `/api/measurements` | Uuden mittauksen tallentaminen | API-token JSON-rungossa |
| GET | `/api/settings` | Nykyinen kosteuden raja-arvo | Ei |
| PATCH | `/api/settings` | Kosteuden raja-arvon muuttaminen | Bearer-token |

`/api/status` kertoo palvelimen vastaavan pyyntöihin, ei Picon todellista yhteystilaa. Viimeisin mittaus voi olla myös simuloitu mittaus. Jos mittauksia ei ole, `/api/measurements/latest` palauttaa HTTP-tilakoodin 404.

### 4.2 Firmwaren yhdistäminen Renderiin

Firmwaren tulee käyttää palvelimen DNS-nimeä `sularin-backend.onrender.com` sekä HTTPS-yhteyttä portissa 443. Aikaisempi suoraan IP-osoitteeseen ja porttiin 3000 perustuva toteutus täytyy korvata DNS-nimenselvityksellä ja TLS-yhteydellä. TLS-yhteydessä tulee tarkistaa palvelimen sertifikaatti ja palvelinnimi. Pelkkä palvelimen osoitteen vaihtaminen ei riitä, sillä nykyinen firmware käyttää tavallista TCP/HTTP-yhteyttä.

**Mittauksen lähettäminen**

- Metodi: `POST`
- Osoite: `https://sularin-backend.onrender.com/api/measurements`
- Otsake: `Content-Type: application/json`

```json
{
  "token": "OMA_API_TOKEN",
  "temp": 23.5,
  "airHumidity": 40,
  "soilMoisture_adc": 2500,
  "soilMoisture_percent": 65
}
```

| Kenttä | Sallittu arvo |
|---|---|
| `token` | Ei-tyhjä merkkijono, vastaa backendin `API_TOKEN`-arvoa |
| `temp` | Lämpötila 0–50 °C |
| `airHumidity` | Ilmankosteus 0–100 % |
| `soilMoisture_adc` | Kokonaisluku 0–4095 |
| `soilMoisture_percent` | Mullan kosteus 0–100 % |

Kaikki kentät ovat pakollisia. Backend muodostaa aikaleiman ja tietokanta merkitsee mittauksen ei-simuloiduksi. Firmware ei lähetä `timestamp`- tai `isSimulated`-kenttiä.

Onnistuneen tallennuksen vastaus (`201 Created`):

```json
{
  "message": "Measurements received",
  "success": true
}
```

**Asetusten hakeminen**

- Metodi: `GET`
- Osoite: `https://sularin-backend.onrender.com/api/settings`
- Tunnistautumista ei tarvita.

Esimerkkivastaus (`200 OK`):

```json
{
  "minMoistureThreshold": 30
}
```

Pico hakee asetuksen säännöllisesti ja päivittää LED-varoituksen käyttämän raja-arvon. Mittausten keskiarvot on nykyisessä firmwaressa suunniteltu lähetettäviksi noin 10 minuutin välein. Epäonnistuneet anturilukemat on jätettävä pois keskiarvoista tai mittauksen lähetys on estettävä, jos vaadittua kelvollista anturidataa ei ole. Yhteyskatkoissa tulee säilyttää viimeisin kelvollinen raja-arvo ja yrittää yhteyttä uudelleen. Onnistuminen todetaan HTTP-vastauksesta, ei pelkästä TCP-yhteydestä.

Mittauspyyntöjen token toimitetaan firmwaresta vastaavalle henkilölle erikseen. Se määritetään `firmware/wifi_config.h`-tiedostossa muuttujalla `API_KEY`. Salaisuuksia sisältävää tiedostoa ei lisätä GitHubiin.

### 4.3 Frontendin yhdistäminen Renderiin

Frontendin API-osoitteet määritetään tiedostossa `front/js/script.js`. Kaikki aikaisemmat backend-osoitteet tulee korvata julkaistulla HTTPS-osoitteella. Suositeltavaa on käyttää yhtä yhteistä perusosoitetta:

```js
const API_URL = 'https://sularin-backend.onrender.com';
```

Sivun avautuessa frontend hakee mittaushistorian osoitteesta `/api/measurements` ja nykyisen raja-arvon osoitteesta `/api/settings`.

Mittaushistoria palautetaan JSON-taulukkona, jonka yksittäinen mittaus on seuraavassa muodossa:

```json
{
  "temp": 23.5,
  "airHumidity": 40,
  "soilMoisture_adc": 2500,
  "soilMoisture_percent": 65,
  "timestamp": "2026-11-28T12:00:00.000Z",
  "isSimulated": false
}
```

Aikaleima palautetaan ISO 8601 -muodossa. Simuloitua mittaushistoriaa voidaan käyttää kaavioissa, mutta `isSimulated: true` -mittauksia ei saa käyttää laitteen online-tilan määrittämiseen. Laitteen tila arvioidaan viimeisimmän ei-simuloidun mittauksen aikaleiman perusteella. POST-rajapinnan kautta lähetetyt testimittaukset merkitään myös ei-simuloiduiksi, joten ne eivät yksin todista Picon olevan yhteydessä.

**Reaaliaikainen yhteys**

```js
const eventSource = new EventSource(`${API_URL}/api/measurements/stream`);

eventSource.addEventListener('measurement', (event) => {
    const measurement = JSON.parse(event.data);
    // Päivitä mittauskortit ja kaavio.
});
```

Frontendin tulee käsitellä yhteyden katkeaminen ja muodostuminen uudelleen sekä synkronoida mittaushistoria niin, etteivät katkoksen aikana tallennetut mittaukset jää puuttumaan eikä samoja mittauksia lisätä kahdesti.

**Raja-arvon muuttaminen**

- Metodi: `PATCH`
- Osoite: `https://sularin-backend.onrender.com/api/settings`

Pyynnön otsakkeet:

```http
Content-Type: application/json
Authorization: Bearer OMA_SETTINGS_TOKEN
```

Pyynnön JSON-runko:

```json
{
  "minMoistureThreshold": 35
}
```

Onnistunut pyyntö palauttaa päivitetyn asetuksen ja HTTP-tilakoodin `200 OK`. Sallittu raja-arvo on 10–50 %.

Asetusten muuttamiseen tarvittavaa tokenia voidaan pyytää käyttäjältä käyttöliittymässä. Tokenia ei saa kovakoodata julkiseen JavaScriptiin, HTML-tiedostoihin tai GitHub-repositorioon. Frontend ei tarvitse Picon API-tokenia eikä tietokantatunnuksia.

**Frontendin julkaisu**

Frontend on tarkoitus julkaista GitHub Pages -palveluun. Käytettäessä repositorion omistajan GitHub Pages -osoitetta backendin CORS-asetuksissa sallittava origin on `https://fabiantimplaru.github.io`. Jos julkaisun verkkotunnus vaihtuu, uusi origin lisätään Renderin `ALLOWED_ORIGINS`-ympäristömuuttujaan. Origin ei sisällä repositorion polkua tai sivun nimeä.

### 4.4 HTTP-tilakoodit

| Tilakoodi | Merkitys projektin rajapinnassa |
|---|---|
| 200 OK | Tietojen haku tai asetusten päivittäminen onnistui |
| 201 Created | Uusi mittaus tallennettiin |
| 400 Bad Request | Virheellinen tai puutteellinen pyyntö, esimerkiksi puuttuva mittauskenttä |
| 401 Unauthorized | Väärä mittaustoken tai puuttuva/väärä asetustoken |
| 404 Not Found | Esimerkiksi viimeisintä mittausta ei ole saatavilla |
| 500 Internal Server Error | Palvelimen sisäinen virhe, esimerkiksi tietokantatoiminnon epäonnistuminen |

## 5. Testaus ja toteutuksen tila

Backendin toiminta on testattu kehityksen aikana ja julkaisun jälkeen Postmanilla. Testauksessa on tarkistettu mittausten hakeminen ja tallentaminen, asetusten muuttaminen, Zod-validointi, tokenien tarkistaminen, CORS, SSE-tapahtumat sekä tietokantayhteyden toiminta. Render-julkaisu ja uudelleenjulkaisu on todettu toimiviksi.

Backendin rajapinta on käytettävissä osoitteessa https://sularin-backend.onrender.com. Jäljellä olevat järjestelmätason tehtävät ovat Picon DNS- ja HTTPS-yhteyden toteuttaminen, anturimittausten varmistaminen, frontendin API-yhteyksien ja asetusten tunnistautumisen viimeistely, GitHub Pages -julkaisu sekä koko järjestelmän yhteistoiminnan testaus.

## Lähteet ja tekninen dokumentaatio

- [Express](https://expressjs.com/)
- [TypeScript](https://www.typescriptlang.org/docs/)
- [Zod](https://zod.dev/)
- [node-postgres](https://node-postgres.com/)
- [Supabase – PostgreSQL-yhteydet](https://supabase.com/docs/guides/database/connecting-to-postgres)
- [PostgreSQL](https://www.postgresql.org/docs/)
- [Render – Web Services](https://render.com/docs/web-services)
- [Render – Deploys](https://render.com/docs/deploys)
- [Render – Free Services](https://render.com/docs/free)
- [MDN – Server-sent events](https://developer.mozilla.org/en-US/docs/Web/API/Server-sent_events)
