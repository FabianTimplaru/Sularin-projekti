# Frontend
## Frontendin käyttöönotto

### Frontendin kansiorakenne

```text
front/
├── chart/
├── css/
├── icons/
├── js/
└── index.html
```

### Backend-palvelimen osoitteen määrittäminen

Frontend käyttää backend-palvelimen REST-rajapintoja mittaustietojen ja asetusten hakemiseen. Määritä backend-palvelimen osoite tiedostossa `js/script.js`:

```javascript
const HISTORIA_URL = "http://SERVER_ADDRESS:3000/api/measurements";
const RAJA_URL = "http://SERVER_ADDRESS:3000/api/settings";
```

Korvaa `SERVER_ADDRESS` backend-palvelimen IP-osoitteella tai verkkotunnuksella.

### Frontendin julkaiseminen

Frontend koostuu staattisista HTML-, CSS- ja JavaScript-tiedostoista, joten se voidaan julkaista millä tahansa web-palvelimella, joka pystyy tarjoamaan staattisia tiedostoja. Julkaisun yhteydessä on varmistettava, että backend-palvelimen osoite on määritetty oikein.

### Frontendin käynnistäminen

Frontend voidaan avata avaamalla `index.html`-tiedosto selaimessa.

Frontendin käyttö edellyttää, että backend-palvelin on käynnissä ja saavutettavissa määritetystä osoitteesta.

