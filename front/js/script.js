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
function luoKaavio(canvasId) {
  const ctx = document.getElementById(canvasId).getContext('2d');
  return new Chart(ctx, {
    type: 'line',
    data: {
      labels: [],
      datasets: [
        {
          label: 'Mullan kosteus (%)',
          data: [],
          borderColor: 'green',
          backgroundColor: 'transparent',
          yAxisID: 'yArvo',
          tension: 0.3,
          pointRadius: 0,
          borderWidth: 2
        }
      ]
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,
      interaction: { mode: 'index', intersect: false },
      scales: {
        x: {
          ticks: {
            autoSkip: true,
            maxTicksLimit: 10,
            maxRotation: 0
          }
        },
        yArvo: {
          position: 'left',
          ticks: {
            callback: (value) => {
              switch (mittausValinta.value) {
                case 'soilMoisture_percent':
                  return value + ' %';
                case 'airHumidity':
                  return value + ' %';
                case 'temp':
                  return value + ' °C';
                case 'soilMoisture_adc':
                  return value;
              }
            }
          }
        }
      },
      plugins: {
        legend: {
          display: false
        }
      }
    }
  });
}

// === 7. Kaavion päivitys ja historian suodatus ===
function paivitaKaavio(kaavio, rivit) {
  let dateOptions;

  switch (aikavaliValinta.value) {
    case 'paiva':
      dateOptions = {
        hour: '2-digit',
        minute: '2-digit'
      };
      break;

    case 'viikko':
      dateOptions = {
        weekday: 'short',
        day: 'numeric',
        month: 'numeric'
      };
      break

    case 'kuukausi':
      dateOptions = {
        day: '2-digit',
        month: '2-digit',
        hour: '2-digit',
        minute: '2-digit'
      };
      break;

    case 'vuosi':
      dateOptions = {
        day: '2-digit',
        month: '2-digit'
      };
      break;

    case 'kaikki':
      dateOptions = {
        day: '2-digit',
        month: '2-digit',
        year: '2-digit'
      };
      break;
  }

  kaavio.data.labels = rivit.map(r =>
    new Date(r.timestamp).toLocaleString('fi-FI', dateOptions)
  );
  const selectedMetric = mittausValinta.value;
  const selectedLabel = mittausValinta.options[mittausValinta.selectedIndex].textContent;
  const colors = {
    soilMoisture_percent: 'green',
    temp: 'red',
    airHumidity: 'blue',
    soilMoisture_adc: 'purple'
  };
  kaavio.data.datasets[0].borderColor = colors[selectedMetric] || 'black';
  kaavio.data.datasets[0].label = selectedLabel;
  kaavio.data.datasets[0].data = rivit.map(r => r[selectedMetric]);
  
  // Simuloidut osuudet katkoviivalla, oikeat yhtenäisellä
  kaavio.data.datasets[0].segment = {
    borderDash: ctx =>
      (rivit[ctx.p0DataIndex]?.isSimulated || rivit[ctx.p1DataIndex]?.isSimulated)
        ? [6, 6]
        : []
  };

  kaavio.update();
}

function paivitaHistoria() {
  const now = new Date();
  let startDate;

  switch (aikavaliValinta.value) {
    case 'paiva':
      startDate = new Date(now.getFullYear(), now.getMonth(), now.getDate());
      break;

    case 'viikko':
      startDate = new Date(now.getTime() - 7 * 24 * 60 * 60 * 1000);
      break;

    case 'kuukausi':
      startDate = new Date(now.getFullYear(), now.getMonth(), 1);
      break;

    case 'vuosi':
      startDate = new Date(now.getFullYear(), 0, 1);
      break;

    case 'kaikki':
      startDate = null;
      break;
  }
  
  const pohja = nakyvaData();

  const filteredMeasurements = startDate
    ? pohja.filter(m => new Date(m.timestamp) >= startDate)
    : pohja;
  
  paivitaKaavio(historiaKaavio, filteredMeasurements);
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

aikavaliValinta.addEventListener('change', paivitaHistoria);

// --- Simuloidun datan ruksi ---
naytaSimuloitu.addEventListener('change', () => {
  paivitaHistoria();
  paivitaMittausKortit();
});