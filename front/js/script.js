// --- 1. Asetukset ja API-osoitteet ---
const API_URL = 'https://sularin-backend.onrender.com';
const HISTORIA_URL = `${API_URL}/api/measurements`;
const RAJA_URL = `${API_URL}/api/settings`;

// --- 2. Sovelluksen tila ---
let measurements = [];
let minimiKosteus = 50;

const MITTAUSVALI_MS = 10 * 60 * 1000;       // 10 min
const OFFLINE_RAJA_MS = 11 * 60 * 1000;  // 11 min
let palvelinOnline = false;

function asetaTila(id, tila) {
  const el = document.getElementById(id);
  el.classList.toggle('online', tila === true);
  el.classList.toggle('offline', tila === false);
}
// --- Tilan päivitys ---
function paivitaStatus() {
  const viimeisin = measurements.filter(m => !m.isSimulated).at(-1); // vain oikeat mittaukset vaikuttavat tilastatukseen

  if (!palvelinOnline) {
    asetaTila('tilaLaite', null); // harmaatila
  } else if (!viimeisin) {
    asetaTila('tilaLaite', false);
  } else {
    const ika = Date.now() - new Date(viimeisin.timestamp).getTime();
    asetaTila('tilaLaite', ika < OFFLINE_RAJA_MS);
  }
}
setInterval(paivitaStatus, 10000);

// === 3. Sivun HTML-elementit ===
const kosteusRajaSaadin = document.getElementById('kosteusRajaSaadin');
const rajaArvo = document.getElementById('rajaArvo');
const rajaNappi = document.getElementById('rajaTallenna');

// --- Kaavioiden valikot ---
const mittausValinta = document.getElementById('mittausValinta');
const aikavaliValinta = document.getElementById('aikavaliValinta');

// --- simuloidut ---
const naytaSimuloitu = document.getElementById('naytaSimuloitu');
const simuloituMerkki = document.getElementById('simuloituMerkki');

function nakyvaData() {
  return naytaSimuloitu.checked
    ? measurements
    : measurements.filter(m => !m.isSimulated);
}

// === 4. Datan haku ===
async function haeData() { //Historia fets
  const historia = await fetch(HISTORIA_URL);
  if (!historia.ok) throw new Error('Virhe: ' + historia.status);
  const data = await historia.json();
  console.log(data);
  return data;
}

async function haeRaja() {
  try {
    const haettuRaja = await fetch(RAJA_URL);
    if (!haettuRaja.ok) throw new Error('Virhe: ' + haettuRaja.status);
    const data3 = await haettuRaja.json();

    if (typeof data3.minMoistureThreshold === 'number') {
      minimiKosteus = data3.minMoistureThreshold;
      kosteusRajaSaadin.value = minimiKosteus;
      naytaRaja();
    }
  } catch (err) {
    console.error('Rajan haku epäonnistui.', err);
  }
}

// === 5. Raja-arvosäätimen toiminnot ===
// --- Salasanan kysyminen ---
function kysySalasana() {
  return new Promise((resolve) => {

    const modal = document.getElementById('passwordModal');
    const input = document.getElementById('passwordInput');
    const okBtn = document.getElementById('confirmPassword');
    const cancelBtn = document.getElementById('cancelPassword');

    modal.classList.remove('hidden');

    input.value = '';
    input.focus();

    okBtn.onclick = () => {
      modal.classList.add('hidden');
      resolve(input.value);
    };

    cancelBtn.onclick = () => {
      modal.classList.add('hidden');
      resolve(null);
    };

  });
}

function naytaRaja() {
  rajaArvo.textContent = kosteusRajaSaadin.value + ' %';
}
// --- uuden raja-arvon lähetys ---
async function lahetaRaja() {
    const salasana = await kysySalasana();

  if (salasana === null) {
    return; // käyttäjä painoi Peruuta
  }
  try {
    const arvo = Number(kosteusRajaSaadin.value);
    const response = await fetch(RAJA_URL, {
      method: 'PATCH',
       headers: {
        'Content-Type': 'application/json',
        'Authorization': `Bearer ${salasana}`
      },
      body: JSON.stringify({
        "minMoistureThreshold": arvo
      })
    });
      if (response.status === 200) {
      minimiKosteus = arvo;
      alert('Raja-arvo päivitetty');
    }
    else if (response.status === 401) {
      alert('Väärä salasana');
      haeRaja();
    }
    else if (response.status === 400) {
      alert('Virheellinen raja-arvo');
      haeRaja();
    }
    else {
      throw new Error('Virhe: ' + response.status);
    }
    console.log(`Min kosteus: ${minimiKosteus}`);
  } catch (err) {
    console.error('Rajan muokkaminen epäonnistui', err);
  }
}

// === 6. Kaavion asetukset ja luonti ===
let zoomattu = false; // true = käyttäjä on zoomannut tai panoroinut
const VRK_MS = 24 * 60 * 60 * 1000;

// Akselin muoto valitaan näkyvän aikavälin pituuden mukaan, joten se mukautuu zoomatessa
function muotoileAkseli(arvo, spanMs) {
  const d = new Date(arvo);
  if (spanMs <= 1.5 * VRK_MS) {
    return d.toLocaleTimeString('fi-FI', { hour: '2-digit', minute: '2-digit' });
  }
  if (spanMs <= 10 * VRK_MS) {
    return d.toLocaleDateString('fi-FI', { weekday: 'short', day: 'numeric', month: 'numeric' });
  }
  if (spanMs <= 400 * VRK_MS) {
    return d.toLocaleDateString('fi-FI', { day: 'numeric', month: 'numeric' });
  }
  return d.toLocaleDateString('fi-FI', { day: 'numeric', month: 'numeric', year: '2-digit' });
}

function luoKaavio(canvasId) {
  const ctx = document.getElementById(canvasId).getContext('2d');
  return new Chart(ctx, {
    type: 'line',
    data: {
      datasets: [
        {
          label: 'Mullan kosteus (%)',
          data: [],
          borderColor: 'green',
          backgroundColor: 'transparent',
          yAxisID: 'yArvo',
          tension: 0,
          pointRadius: 0,
          pointHoverRadius: 4,
          borderWidth: 2,
          parsing: false,   // pakollinen decimationille
          normalized: true
        }
      ]
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,
      animation: false,
      parsing: false,
      interaction: { mode: 'nearest', axis: 'x', intersect: false },
      scales: {
        x: {
          type: 'linear', // x = aikaleima millisekunteina
          ticks: {
            autoSkip: true,
            maxTicksLimit: 10,
            maxRotation: 0,
            callback: function (arvo) {
              return muotoileAkseli(arvo, this.max - this.min);
            }
          }
        },
        yArvo: {
          position: 'left',
          ticks: {
            callback: (value) => {
              switch (mittausValinta.value) {
                case 'soilMoisture_percent':
                case 'airHumidity':
                  return value + ' %';
                case 'temp':
                  return value + ' °C';
                default:
                  return value;
              }
            }
          }
        }
      },
      plugins: {
        legend: { display: false },
        decimation: { enabled: true, algorithm: 'lttb' },
        tooltip: {
          callbacks: {
            title: (items) => {
              const d = new Date(items[0].parsed.x);
              return d.toLocaleDateString('fi-FI', {
                weekday: 'short', day: 'numeric', month: 'numeric', year: 'numeric'
              }) + ' klo ' + d.toLocaleTimeString('fi-FI', { hour: '2-digit', minute: '2-digit' });
            },
            label: (ctx) => {
              const nimi = mittausValinta.options[mittausValinta.selectedIndex].textContent;
              return `${nimi}: ${ctx.parsed.y}`;
            },
            afterLabel: (ctx) =>
              ctx.raw?.isSimulated ? 'Simuloitu mittaus' : 'Oikea mittaus'
          }
        },
        zoom: {
          pan: {
            enabled: true,
            mode: 'x',
            modifierKey: 'shift', // shift + vedä = siirrä
            onPanComplete: () => { zoomattu = true; }
          },
          zoom: {
            wheel: { enabled: true, modifierKey: 'ctrl' }, // ctrl + rulla = zoom
            pinch: { enabled: true },
            mode: 'x',
            onZoomComplete: () => { zoomattu = true; }
          }
        }
      }
    }
  });
}

// === 7. Kaavion päivitys ja historian suodatus ===
function paivitaKaavio(kaavio, rivit, startDate, asetaNakyma = true) {
  const metriikka = mittausValinta.value;
  const colors = {
    soilMoisture_percent: 'green',
    temp: 'red',
    airHumidity: 'blue',
    soilMoisture_adc: 'purple'
  };

  const ds = kaavio.data.datasets[0];
  ds.borderColor = colors[metriikka] || 'black';
  ds.label = mittausValinta.options[mittausValinta.selectedIndex].textContent;
  ds.data = rivit.map(r => ({
    x: new Date(r.timestamp).getTime(),
    y: r[metriikka],
    isSimulated: !!r.isSimulated
  }));

  // Simuloidut osuudet katkoviivalla. Tieto luetaan datasetistä indeksillä,
  // koska decimation muuttaa pisteiden määrän
  ds.segment = {
    borderDash: ctx => {
      const data = ctx.chart.data.datasets[ctx.datasetIndex].data;
      return (data[ctx.p0DataIndex]?.isSimulated || data[ctx.p1DataIndex]?.isSimulated)
        ? [6, 6]
        : [];
    }
  };

  // Näkymän rajat asetetaan vain, jos käyttäjä ei ole zoomannut
  const ensimmainen = rivit.length ? new Date(rivit[0].timestamp).getTime() : undefined;
  const viimeinen = Date.now();

  // Siirto ja zoom sallitaan koko datan alueella
  kaavio.options.plugins.zoom.limits = {
    x: { min: ensimmainen, max: viimeinen, minRange: 30 * 60 * 1000 }
  };

  // Näkymä asetetaan vain, jos käyttäjä ei ole zoomannut tai siirtänyt
  if (asetaNakyma) {
    kaavio.resetZoom?.('none');
    kaavio.options.scales.x.min = startDate ? startDate.getTime() : ensimmainen;
    kaavio.options.scales.x.max = viimeinen;
  }

  kaavio.update('none');
}

function paivitaHistoria() {
  const now = new Date();
  let startDate;

  switch (aikavaliValinta.value) {
    case 'paiva':
      startDate = new Date(now.getTime() - 24 * 60 * 60 * 1000);
      break;
    case 'viikko':
      startDate = new Date(now.getTime() - 7 * 24 * 60 * 60 * 1000);
      break;
    case 'kuukausi':
      startDate = new Date(now.getTime() - 30 * 24 * 60 * 60 * 1000);
      break;
    case 'vuosi':
      startDate = new Date(now.getTime() - 365 * 24 * 60 * 60 * 1000);
      break;
    case 'kaikki':
      startDate = null;
      break;
  }

  paivitaKaavio(historiaKaavio, nakyvaData(), startDate, !zoomattu);
}

// === 8. Mittauskorttien päivitys ===
function paivitaMittausKortit() {
  const m = nakyvaData().at(-1);

  if (!m) {
    document.getElementById("arvoLampo").textContent = '--';
    document.getElementById("arvoIlmanKosteus").textContent = '--';
    document.getElementById("arvoMullanKosteus").textContent = '--';
    simuloituMerkki.classList.add('hidden');
    return;
  }

  document.getElementById("arvoLampo").textContent = `${m.temp} °C`;
  document.getElementById("arvoIlmanKosteus").textContent = `${m.airHumidity} %`;
  document.getElementById("arvoMullanKosteus").textContent = `${m.soilMoisture_percent} %`;
  simuloituMerkki.classList.toggle('hidden', !m.isSimulated);
}
/* info*/
const infoWrap = document.querySelector('.infoWrap');

// Kosketuslaitteilla ja näppäimistöllä: klikkaus avaa ja sulkee
document.getElementById('infoNappi').addEventListener('click', (e) => {
  e.stopPropagation();
  infoWrap.classList.toggle('auki');
});

// Klikkaus muualle tai Esc sulkee
document.addEventListener('click', () => infoWrap.classList.remove('auki'));
document.addEventListener('keydown', (e) => {
  if (e.key === 'Escape') infoWrap.classList.remove('auki');
});

// === 9. Käynnistys ja tapahtumankuuntelijat ===
// --- SSE (Server-Sent Events) ---
function aloitaSSE() {
  const eventSource = new EventSource(
    `${API_URL}/api/measurements/stream`
  );

  eventSource.addEventListener('open', () => {
    palvelinOnline = true;
    asetaTila('tilaPalvelin', true);
    paivitaStatus();
  });

  eventSource.addEventListener('error', () => {
    palvelinOnline = false;
    asetaTila('tilaPalvelin', false);
    paivitaStatus();
  });

  eventSource.addEventListener('measurement', (event) => {
    const data = JSON.parse(event.data);
    console.log(data);
    measurements.push(data);
    paivitaHistoria();
    paivitaMittausKortit();
    paivitaStatus();
  });
}

// --- Historian lataus ---
haeData()
  .then(rivit => {
    measurements = rivit;
    paivitaHistoria();
    paivitaMittausKortit();
    paivitaStatus();
  })
  .catch(console.error)
  .finally(aloitaSSE);

// --- Kaavion luonti ---
const historiaKaavio = luoKaavio('historiaKaavio');

// --- Raja-arvosäätimen tapahtumat ---
kosteusRajaSaadin.addEventListener('input', naytaRaja);
rajaNappi.addEventListener('click', lahetaRaja);
naytaRaja();
haeRaja();

// --- Kaavion valikoiden tapahtumat ---
mittausValinta.addEventListener('change', paivitaHistoria);

function nollaaZoom() {
  zoomattu = false;
  paivitaHistoria();
}

// Aikavälin vaihto nollaa zoomin
aikavaliValinta.addEventListener('change', nollaaZoom);

// Tuplaklikkaus kaaviossa nollaa zoomin (ei vaadi uutta nappia)
document.getElementById('historiaKaavio').addEventListener('dblclick', nollaaZoom);

// --- Simuloidun datan ruksi ---
naytaSimuloitu.addEventListener('change', () => {
  paivitaHistoria();
  paivitaMittausKortit();
});
