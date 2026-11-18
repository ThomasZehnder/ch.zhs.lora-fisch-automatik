(() => {
  const $ = (id) => document.getElementById(id);
  const fmt = (v) => (typeof v === "number" ? v.toFixed(1) : "–");

  let ws = null;
  let connectStart = 0;
  let online = false;
  let lastMsg = 0;
  let alarmOn = false;

  // ---------- Alarmton (Web Audio, nach Klick freigeschaltet) ----------
  let audioCtx = null;
  let soundEnabled = false;
  let beepTimer = null;

  function beep() {
    if (!audioCtx) return;
    const osc = audioCtx.createOscillator();
    const gain = audioCtx.createGain();
    osc.type = "square";
    osc.frequency.value = 880;
    gain.gain.value = 0.2;
    osc.connect(gain);
    gain.connect(audioCtx.destination);
    osc.start();
    osc.stop(audioCtx.currentTime + 0.35);
  }

  function updateSound() {
    const shouldBeep = soundEnabled && alarmOn;
    if (shouldBeep && !beepTimer) {
      beep();
      beepTimer = setInterval(beep, 900);
    } else if (!shouldBeep && beepTimer) {
      clearInterval(beepTimer);
      beepTimer = null;
    }
  }

  $("soundBtn").addEventListener("click", () => {
    if (!audioCtx) {
      try {
        audioCtx = new (window.AudioContext || window.webkitAudioContext)();
      } catch {
        $("soundHint").textContent = "Dieser Browser unterstützt keinen Alarmton.";
        return;
      }
    }
    if (audioCtx.state === "suspended") audioCtx.resume();
    soundEnabled = !soundEnabled;
    $("soundBtn").classList.toggle("on", soundEnabled);
    $("soundBtn").textContent = soundEnabled ? "Alarmton aktiv" : "Alarmton aktivieren";
    $("soundHint").textContent = soundEnabled
      ? "Der Ton läuft, solange ein Alarm offen ist."
      : "Der Browser spielt den Ton erst nach einem Klick ab.";
    updateSound();
  });

  // ---------- Verbindung ----------
  function setConn(v) {
    online = v;
    const el = $("conn");
    el.textContent = v ? "verbunden" : "getrennt";
    el.className = "conn " + (v ? "online" : "offline");
    // Graue Fläche über der Oberfläche, solange keine Verbindung steht
    $("offline").hidden = v;
  }

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(obj));
  }

  // ---------- Darstellung ----------
  function renderSlave(s) {
    const card = document.createElement("div");
    const alarm = s.tilt_open || s.offline_open;
    card.className = "card slave" + (alarm ? " alarm" : "");

    let status;
    if (!s.seen) status = ["nicht gesehen", ""];
    else if (s.online) status = ["online", "online"];
    else status = ["offline", "offline"];

    let age = "–";
    if (s.age_s >= 0) age = s.age_s < 60 ? `vor ${s.age_s} s` : `vor ${Math.round(s.age_s / 60)} min`;

    let alarmText = "";
    if (s.tilt_open) alarmText = "Neigungsalarm";
    else if (s.offline_open) alarmText = "Offline-Alarm";

    card.innerHTML = `
      <div class="head">
        <span class="name"></span>
        <span class="badge ${status[1]}">${status[0]}</span>
      </div>
      <dl>
        <dt>Nummer</dt><dd>${s.number}</dd>
        <dt>Lufttemperatur</dt><dd>${fmt(s.temp_air)} °C</dd>
        <dt>Wassertemperatur</dt><dd>${fmt(s.temp_water)} °C</dd>
        <dt>Neigungs-Ereignisse</dt><dd>${s.tilt_count ?? "–"}</dd>
        <dt>Letzte Meldung</dt><dd>${age}</dd>
      </dl>
      ${alarmText ? `<p class="alarm-text"></p>` : ""}
    `;
    card.querySelector(".name").textContent = s.name;
    if (alarmText) card.querySelector(".alarm-text").textContent = alarmText;
    return card;
  }

  function render(d) {
    alarmOn = !!d.alarm;
    $("alarmBanner").hidden = !alarmOn;
    const box = $("slaves");
    box.replaceChildren(...(d.slaves || []).map(renderSlave));
    updateSound();
  }

  // ---------- WebSocket mit Wiederverbindung ----------
  function detach(sock) {
    sock.onopen = null;
    sock.onmessage = null;
    sock.onclose = null;
    sock.onerror = null;
  }

  function connect() {
    if (ws) {
      detach(ws);
      try { ws.close(); } catch { /* bereits geschlossen */ }
    }
    connectStart = Date.now();
    const sock = new WebSocket(`ws://${location.host}/ws`);
    ws = sock;

    sock.onopen = () => {
      lastMsg = Date.now();
      setConn(true);
    };

    sock.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      lastMsg = Date.now();
      if (!online) setConn(true);
      if (d.type === "state") render(d);
    };

    sock.onclose = () => setConn(false);
    sock.onerror = () => { /* onclose folgt */ };
  }

  setInterval(() => {
    if (online && Date.now() - lastMsg > 4000) setConn(false);
  }, 1000);

  setInterval(() => {
    if (online) return;
    if (!ws || ws.readyState === WebSocket.CLOSED || Date.now() - connectStart > 3000) {
      connect();
    }
  }, 2000);

  $("ackBtn").addEventListener("click", () => {
    send({ type: "ack" });
  });

  setConn(false);
  connect();
})();
