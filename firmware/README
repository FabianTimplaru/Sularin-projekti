# Sularin – Firmware ja laitteisto

Sularin-projektin firmware pyörii Raspberry Pi Pico 2 W -mikrokontrollerilla. Sen tehtävänä on mitata maaperän kosteutta itse rakennetulla anturilla sekä ilman lämpötilaa ja kosteutta DHT11-anturilla, ohjata paikallista kasteluhälytys-LEDiä, mahdollistaa anturin kalibrointi Picon omalla `BOOTSEL`-painikkeella sekä välittää mittaustulosten keskiarvot suojatusti HTTPS:n yli Render-backendille.

Ohjelmisto on toteutettu C-kielellä (C11) Raspberry Pi Pico SDK:lla ilman erillistä käyttöjärjestelmää (*bare metal*).

## 1. Järjestelmä- ja ohjelmistoarkkitehtuuri

### 1.1 Käytetyt teknologiat ja kirjastot

| Teknologia / kirjasto | Käyttötarkoitus projektissa |
|---|---|
| Raspberry Pi Pico 2 W (RP2350) | Mikrokontrollerialusta ja integroitu CYW43439 Wi-Fi-piiri |
| Pico SDK 2.3.1 (C11) | Laitteistokirjastot (GPIO, ADC, ajastimet, CYW43) |
| CMake & GNU Make | Projektin kääntäminen ja alikirjastojen hallinta |
| LwIP (`NO_SYS = 1`) | Kevyt TCP/IP- ja DNS-verkkopino ilman käyttöjärjestelmää |
| LwIP ALTCP + Mbed TLS 3.x | TLS 1.2 -salaus, SNI ja juurivarmenteen tarkistus (HTTPS) |
| Oma DHT11-ajuri (`lib/dht11`) | 1-johdinprotokollan lukeminen ja datan validointi |
| Oma verkkomoduuli (`lib/network`) | Asynkroninen DNS, HTTPS POST/GET, puskurointi ja aikakatkaisu |

### 1.2 Kansio- ja tiedostorakenne

```text
firmware/
├── include/
│   ├── bootsel_button.h
│   ├── lwipopts.h
│   ├── mbedtls_config.h
│   ├── pico_led.h
│   ├── wifi_config.example.h
│   └── wifi_config.h          # Paikallinen konfiguraatio (ei versionhallinnassa)
├── lib/
│   ├── dht11/
│   │   ├── CMakeLists.txt
│   │   ├── dht11.c
│   │   └── dht11.h
│   └── network/
│       ├── CMakeLists.txt
│       ├── network.c
│       ├── network.h
│       └── render_ca.h        # Renderin TLS-juurivarmenne (PEM)
├── src/
│   ├── bootsel_button.c
│   ├── main.c
│   └── pico_led.c
├── CMakeLists.txt
└── pico_sdk_import.cmake
```

| Tiedosto tai hakemisto | Tehtävä |
|---|---|
| `src/main.c` | Pääsilmukka, tilakone, anturien keskiarvoistus, kosteuslaskenta ja LED-hystereesi |
| `src/bootsel_button.c` | Picon sisäisen `BOOTSEL`-painikkeen lukeminen ajon aikana RAM-muistista |
| `src/pico_led.c` | Estämätön Morse-LED-sekvensseri Picon sisäiselle status-LEDille |
| `lib/dht11/` | DHT11-lämpötila- ja kosteusanturin ajuri virhetarkistuksineen |
| `lib/network/` | HTTPS/TLS-asiakas (`POST /api/measurements`, `GET /api/settings`) |
| `include/lwipopts.h` | LwIP-verkkopinon muisti-, puskuri- ja ALTCP TLS -asetukset |
| `include/mbedtls_config.h` | Mbed TLS -salausalgoritmit, laitteistoentropia ja sertifikaattituki |
| `include/wifi_config.h` | Wi-Fi-tunnukset, backendin domain ja `API_KEY` (`.gitignore`-suojattu) |

### 1.3 Tilakone ja pääsilmukka

Ohjelmisto toimii estämättömänä pääsilmukkana (`1 ms` askel), joka ylläpitää nelitilaista tilakonetta. Pääsilmukassa luetaan painikkeen tila, päivitetään LED-sekvensseriä, valvotaan asynkronisen verkkoyhteyden tapahtumia ja suoritetaan ajastetut anturimittaukset.

```mermaid
stateDiagram-v2
    [*] --> STATE_NORMAL
    STATE_NORMAL --> STATE_CALIBRATE_INIT : BOOTSEL pohjassa 5 s
    STATE_CALIBRATE_INIT --> STATE_CALIBRATE_DRY : Painike vapautetaan (5–10 s)
    STATE_CALIBRATE_INIT --> STATE_NORMAL : BOOTSEL pohjassa 10 s (tehdasreset)
    STATE_CALIBRATE_DRY --> STATE_CALIBRATE_WET : Lyhyt painallus (tallenna) / 5 s (ohita)
    STATE_CALIBRATE_DRY --> STATE_NORMAL : 10 s aikakatkaisu
    STATE_CALIBRATE_WET --> STATE_NORMAL : Lyhyt painallus (tallenna) / 5 s (ohita) / 10 s aikakatkaisu
```

Normaalitilassa (`STATE_NORMAL`) laite lukee anturit **2 sekunnin välein** ja kerää keskiarvot **300 mittauksesta (10 minuuttia)** ennen lähetystä backendille. Käynnistyksen yhteydessä suoritetaan kuitenkin nopeutettu ensimmäinen lähetys heti ensimmäisen onnistuneen DHT11-luvun jälkeen (tai viimeistään 3 yrityksen eli 6 sekunnin kuluttua), jotta laitteen online-tila päivittyy käyttöliittymään viiveettä.

## 2. Anturit, kalibrointi ja paikallinen käyttöliittymä

### 2.1 Mullankosteusanturi ja kalibrointimalli

Itse rakennettu resistiivinen maankosteusanturi kytkeytyy jännitteenjakajana 2,2 kΩ vastuksen kanssa Picon 12-bittiseen ADC-tuloon (`GP26`, arvoalue `0–4095`). Anturin elektrodien korroosion ja elektrolyysin minimoimiseksi anturille syötetään käyttöjännite (`GP15`) vain mittaushetken ajaksi (`10 ms` vakautumisaika ennen ADC-lukua), minkä jälkeen virransyöttö katkaistaan.

Kosteusprosentin (`0–100 %`) laskentaan käytetään kahta mallia:

- **Oletuskalibrointi (tehdasasetus):** Hyödyntää kokeellisesti määritettyä 2. asteen polynomiregressiota (`dry_adc = 1342`, `wet_adc = 3200`), joka normalisoidaan prosenttiasteikolle:
  $$f(x) = 0.0000909081\,x^2 - 0.244061\,x + 177.237$$
- **Käyttäjäkalibrointi:** Kun käyttäjä kalibroi kuivan tai märän pään itse, siirrytään turvalliseen lineaariseen skaalaukseen mitattujen `dry_adc`- ja `wet_adc`-arvojen välillä.

### 2.2 DHT11-ajuri (`lib/dht11`)

DHT11-anturia luetaan GPIO-pinniltä `GP14` aikakriittisellä 1-johdinprotokollalla (`20 ms` LOW-aloituspulssi, `30 µs` HIGH, kättely ja 40 bitin pulssinleveysmittaus). Ajuri sisältää useita suojaustoimia virheellisen datan estämiseksi:

- Kaikissa odotussilmukoissa on `100 µs` aikakatkaisu, jottei puuttuva tai irronnut anturi jumita mikrokontrolleria.
- 8-bittinen tarkistussumma varmistetaan (`bits[0] + bits[1] + bits[2] + bits[3] == bits[4]`).
- Järkiperäisyystarkistus hylkää `0 °C / 0 %` -haamulukemat sekä anturin mittausalueen ylittävät arvot (`humidity > 100 %` tai `temperature > 50 °C`).
- Epäonnistuneet DHT11-lukemat jätetään pois 10 minuutin keskiarvoista.

### 2.3 BOOTSEL-painike ja kalibrointitoiminnot

Resurssipula-teeman mukaisesti laitteeseen ei lisätty erillistä painiketta, vaan käyttäjäsyötteet luetaan suoraan Picon sisäiseltä `BOOTSEL`-painikkeelta (`src/bootsel_button.c`). Koska painike on kytketty QSPI Flash -muistin CS-linjaan, lukufunktio pakotetaan RAM-muistiin (`__no_inline_not_in_flash_func`): se keskeyttää keskeytykset, asettaa CS-pinnin hetkeksi korkeaimpedanssiseen tilaan, odottaa signaalin tasaantumisen (`1000` `nop`-sykliä RP2350:lle), lukee tilan ja palauttaa Flash-väylän normaalitilaan.

| Toiminto | Painikkeen käyttö |
|---|---|
| Siirtyminen kalibrointitilaan | Pidä `BOOTSEL` pohjassa **5 sekuntia** ja vapauta |
| Kuivan / märän arvon tallennus | **Lyhyt painallus** kalibrointitilassa |
| Kalibrointivaiheen ohitus | Pidä pohjassa **5 sekuntia** (säilyttää aiemman arvon) |
| Kalibroinnin peruutus | Odota **10 sekuntia** koskematta painikkeeseen |
| Tehdasasetusten palautus | Pidä `BOOTSEL` pohjassa yhtäjaksoisesti **10 sekuntia** |

### 2.4 Merkki-LEDit (sisäinen Morse-sekvensseri ja ulkoinen hälytys-LED)

**Ulkoinen punainen LED (`GP13`):** Ilmaisee kastelutarpeen backendistä haetun `minMoistureThreshold`-raja-arvon (oletus `30 %`) ja `5 %` hystereesin avulla. LED syttyy, kun mullan kosteus laskee alle raja-arvon, ja sammuu vasta kosteuden noustessa yli arvon `raja-arvo + 5 %`.

**Picon sisäinen LED (CYW43):** Kertoo järjestelmän tilasta Morse-koodeilla estämättömän sekvensserin avulla (`100 ms` piste, `300 ms` viiva):

| Makro | Morse | Kirjain | Merkitys |
|---|---|---|---|
| `SEQ_STARTUP` | `.... ..` | HI | Laite käynnistetty / paluu normaalitilaan |
| `SEQ_ONLINE` | `-.-.` | C | Wi-Fi-yhteys muodostettu |
| `SEQ_OFFLINE` | `-----` | 0 | Wi-Fi-yhteys poikki |
| `SEQ_WIFI_SEND` | `... ...` | SS | Mittauspyyntö lähetetty backendille |
| `SEQ_BACKEND_OK` | `---` | O | Backend kuittasi pyynnön onnistuneesti (`200`/`201`) |
| `SEQ_BACKEND_ERR` | `..-.` | F | DNS-, TLS-, HTTP- tai aikakatkaisuvirhe |
| `SEQ_DRY` | `-..` | D | Odotetaan kuivan mullan kalibrointia |
| `SEQ_WET` | `.--` | W | Odotetaan märän mullan kalibrointia |
| `SEQ_SAVE` | `...` | S | Uusi kalibrointiarvo tallennettu |
| `SEQ_LOAD` | `.-..` | L | Vaihe ohitettu, säilytetään aiempi arvo |

## 3. Verkkoyhteys ja tietoturva (HTTPS / TLS)

### 3.1 Asynkroninen HTTPS-asiakas (`lib/network`)

Kaikki tietoliikenne Renderissä pyörivälle backendille (`sularin-backend.onrender.com:443`) on eriytetty omaan `lib/network`-moduuliin. Verkkopyynnöt suoritetaan täysin asynkronisesti LwIP:n callback-rajapinnalla (`cyw43_arch_lwip_threadsafe_background`), joten anturiluvut ja painikkeen tarkkailu eivät pysähdy verkkoliikenteen ajaksi.

```mermaid
flowchart TD
    A[network_send_measurement / network_fetch_settings] --> B[dns_gethostbyname]
    B --> C[render_dns_found_cb: altcp_tls_new + SNI]
    C --> D[altcp_connect portti 443]
    D --> E[tls_connected_cb: HTTP/1.1 POST tai GET]
    E --> F[tls_recv_cb: puskurointi 2048 B]
    F --> G{HTTP 200 / 201 ja validi JSON?}
    G -->|Kyllä| H[NET_EVENT_MEASUREMENT_OK / SETTINGS_OK]
    G -->|Ei tai 90 s timeout| I[NET_EVENT_ERROR / TIMEOUT]
```

Keskeiset toteutusratkaisut:

- **TLS-varmennus ja SNI:** Yhteys varmennetaan `lib/network/render_ca.h`-tiedostoon tallennetulla juurivarmenteella, ja Renderin/Cloudflaren vaatima kohdedomain välitetään kättelyssä `mbedtls_ssl_set_hostname()`-kutsulla (SNI).
- **Jaettu TLS-konfiguraatio:** `altcp_tls_config` luodaan kerran käynnistyksessä (`network_init()`), mikä estää RAM-muistin pirstoutumisen pitkäaikaisessa ajossa.
- **Renderin lepotilan sieto:** Verkkopyynnöillä on **90 sekunnin aikakatkaisu** (`NETWORK_TIMEOUT_MS`), jotta Renderin ilmaisinstanssi ehtii herätä lepotilasta. Pyyntökohtainen tunniste (`active_request_id`) estää myöhässä saapuvien DNS-vastausten käsittelyn.
- **Vastausten validointi:** `POST /api/measurements` edellyttää HTTP `201`/`200` -kuittausta, ja `GET /api/settings` varmistaa HTTP `200` -tilakoodin sekä raja-arvon pysymisen sallitulla `10–50 %` välillä ennen vanhan arvon ylikirjoittamista. Onnistuneen mittauslähetyksen jälkeen haetaan automaattisesti tuore raja-arvo.

### 3.2 LwIP- ja Mbed TLS -konfiguraatio

- **`include/lwipopts.h`:** Käytössä bare metal -tila (`NO_SYS = 1`), IPv4, DHCP, DNS sekä `LWIP_ALTCP_TLS_MBEDTLS`. Muistin säästämiseksi IPv6, socket-rajapinnat ja IGMP on kytketty pois päältä (`MEM_SIZE = 32 KB`, `PBUF_POOL_SIZE = 24`).
- **`include/mbedtls_config.h`:** Käyttää TLS 1.2 -asiakastilaa, Picon laitteistopohjaista satunnaislukugeneraattoria (`MBEDTLS_ENTROPY_HARDWARE_ALT`), ECDHE-ECDSA/RSA-salauspaketteja, SHA-256/384/512-tiivisteitä sekä `MBEDTLS_HAVE_TIME` + `MBEDTLS_PLATFORM_MS_TIME_ALT` -yhdistelmää (LwIP ALTCP + Mbed TLS 3.x ilman ulkoista SNTP-kelloa). Lähetyspuskuri on rajattu 2 kilotavuun ja vastaanottopuskuri pidetty 16 kilotavun oletuksessa Cloudflaren varmenneketjua varten.

## 4. Laitteiston fyysinen rakentaminen

### 4.1 Tarvittavat komponentit ja työkalut

- Raspberry Pi Pico 2 W ja koekytkentälevy
- 2 kpl M6 × 70 mm pultteja ja 6 kpl M6-muttereita
- Muovinen kiinnityslevy (2–8 mm, esim. leikkuulauta)
- DHT11-anturi ja punainen LED
- 2 kpl 2,2 kΩ vastuksia
- Yksisäikeistä kytkentäjohtoa (0,6 mm)
- Mitta, sivuleikkurit tai sakset sekä työkalu levyn rei'ittämiseen

### 4.2 Pinnikytkennät

| Komponentti / signaali | Pico 2 W -pinni | Fyysinen pinni | Huomio |
|---|---|---|---|
| Kosteusanturin virransyöttö | `GP15` | 20 | Vihreä johto, päällä vain mittauksen ajan |
| Kosteusanturin mittaus (ADC0) | `GP26` | 31 | Musta johto + 2,2 kΩ vastus GND:hen |
| DHT11 VCC (pin 1) | `3V3(OUT)` | 36 | Käyttöjännite 3,3 V |
| DHT11 DATA (pin 2) | `GP14` | 19 | Sisäinen ylösvetovastus päällä |
| DHT11 GND (pin 4) | `GND` | 33 | Maadoitus |
| Hälytys-LED (+) | `GP13` | 17 | 2,2 kΩ etuvastuksen kautta |
| Hälytys-LED (-) | `GND` | 33 | Maadoitus |

### 4.3 Anturin ja kytkennän kokoaminen

1. Asenna Raspberry Pi Pico 2 W koekytkentälevyn keskelle pitkittäin pohjaan asti, jotta kaikki pinnit jäävät vapaiksi.
2. Leikkaa muovilevystä `10 cm × 10 cm` pala ja merkitse kaksi pistettä `3 cm` etäisyydelle toisistaan.
3. Tee merkittyihin kohtiin pulteille sopivat reiät ja siisti reunat.
4. Kierrä yksi mutteri kumpaankin pulttiin ja kiinnitä pultit levyyn niin, että etäisyys levystä pultin kantaan on `58 mm`. Lukitse pultit toisilla muttereilla.
5. Leikkaa `30 cm` musta ja vihreä johdin, kuori toisesta päästä `3 cm`, puno päät pulttien ympärille ja kiristä kolmansilla muttereilla.
6. Leikkaa `3 cm × 10 cm` tukilevy, tee siihen reiät `3 cm` välein ja aseta levy pulttien kärkien päälle.
7. Kuori anturijohtojen vapaat päät (`~5 mm`) ja tee kytkennät kohdan 4.2 taulukon mukaisesti.
8. Tarkista kaikki kytkennät ja napaisuudet ennen USB-virran kytkemistä.

## 5. Kääntäminen ja käyttöönotto

### 5.1 Esivaatimukset

- Raspberry Pi Pico SDK `2.3.1`
- CMake (≥ 3.13), Make tai Ninja, Python 3 sekä `arm-none-eabi-gcc`

### 5.2 Konfiguraatio (`wifi_config.h`)

Kopioi `firmware/include/wifi_config.example.h` nimelle `wifi_config.h` ja täytä oma verkkokonfiguraatio:

```c
#define WIFI_SSID      "OMA_WIFI_VERKKO"
#define WIFI_PASSWORD  "OMA_WIFI_SALASANA"
#define API_KEY        "BACKENDIN_API_TOKEN"
#define SERVER_ADDRESS "sularin-backend.onrender.com"
```

**Huomio:** `SERVER_ADDRESS` annetaan pelkkänä verkkotunnuksena ilman `https://`-etuliitettä tai lopun `/`-merkkiä. Tiedostoa `wifi_config.h` ei saa lisätä Git-versionhallintaan.

### 5.3 Kääntäminen ja fläshääminen

```bash
cd firmware
mkdir build && cd build
cmake -DPICO_BOARD=pico2_w ..
make -j4
```

Kytke Pico 2 W tietokoneeseen pitämällä `BOOTSEL`-painike pohjassa ja kopioi muodostunut `build/PicoApp.uf2` avautuvalle `RP2350`-levyasemalle. Sarjaporttilokia voi seurata USB-yhteyden kautta (esim. PuTTY).

## 6. Toteutuksen tila ja jatkokehityskohteet

**Varmennettu toimivaksi:**
- Wi-Fi-yhteys, asynkroninen DNS-selvitys ja TLS 1.2 -kättely Renderin HTTPS-rajapintaan (`sularin-backend.onrender.com:443`)
- Mittausten lähetys (`POST /api/measurements` → `201 Created`) ja raja-arvon haku (`GET /api/settings` → `200 OK`)
- Tilakone, `BOOTSEL`-kalibrointilogiikka, Morse-LED-sekvensseri ja DHT11-ajurin virhetarkistukset

**Jatkokehityskohteet:**
- Lopullinen kenttätestaus fyysisillä antureilla (DHT11 + mullankosteusanturi) Render-yhteyden yli
- Wi-Fi-yhteyden automaattinen uudelleenyhdistäminen verkkokatkoksen jälkeen
- Käyttäjäkalibrointiarvojen (`dry_adc`, `wet_adc`) pysyvä tallennus Flash-muistiin sähkökatkojen yli

## Lähteet ja tekninen dokumentaatio

- [Raspberry Pi Pico C/C++ SDK](https://www.raspberrypi.com/documentation/pico-sdk/)
- [RP2350 Datasheet](https://datasheets.raspberrypi.com/rp2350/rp2350-datasheet.pdf)
- [LwIP – ALTCP & TLS Documentation](https://www.nongnu.org/lwip/2_1_x/group__altcp.html)
- [Mbed TLS Documentation](https://mbed-tls.readthedocs.io/)
- [DHT11 Humidity & Temperature Sensor Datasheet](https://www.mouser.com/datasheet/2/758/DHT11-Technical-Data-Sheet-Translated-Version-1143054.pdf)
