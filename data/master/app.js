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
  // Fischalarm als WAV aus dem Webordner, in Schleife. Ohne Datei bleibt der Piepton.
  const alarmAudio = new Audio("fischalarm.wav");
  alarmAudio.loop = true;

  // Zwei Töne: Fischalarm (hoch, schnell) und Verbindungsfehler (tief, langsam)
  let everOnline = false;   // erst nach dem ersten Verbindungsaufbau gilt ein Abbruch als Fehler
  let beepKind = null;      // "alarm" | "conn" | null

  function beep(freq) {
    if (!audioCtx) return;
    const osc = audioCtx.createOscillator();
    const gain = audioCtx.createGain();
    osc.type = "square";
    osc.frequency.value = freq;
    gain.gain.value = 0.2;
    osc.connect(gain);
    gain.connect(audioCtx.destination);
    osc.start();
    osc.stop(audioCtx.currentTime + 0.35);
  }

  function stopBeep() {
    if (beepTimer) clearInterval(beepTimer);
    beepTimer = null;
    beepKind = null;
    alarmAudio.pause();
  }

  function updateSound() {
    const connLost = everOnline && !online;
    let kind = null;
    if (soundEnabled && alarmOn) kind = "alarm";
    else if (soundEnabled && connLost) kind = "conn";

    if (kind === beepKind) return;
    stopBeep();
    if (!kind) return;
    beepKind = kind;
    if (kind === "alarm") {
      alarmAudio.currentTime = 0;
      alarmAudio.play().catch(() => {
        // Datei fehlt oder Browser blockiert: Piepton als Ersatz
        if (beepKind !== "alarm") return;
        beep(880);
        beepTimer = setInterval(() => beep(880), 900);
      });
    } else {
      beep(440);
      beepTimer = setInterval(() => beep(440), 1500);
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
      ? "Ton: hoch bei offenem Alarm, tief bei Verbindungsfehler."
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
    if (v) everOnline = true;
    updateSound();  // Verbindungsfehler löst den Ton aus, Wiederverbindung stoppt ihn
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

  // Banner-Text: jede offene Meldung mit Art und Slave
  function alarmLines(slaves) {
    const lines = [];
    for (const s of slaves || []) {
      const who = `Slave ${s.number} (${s.name})`;
      if (s.tilt_open) lines.push(`Neigungsalarm: ${who}`);
      if (s.offline_open) {
        const seit = s.age_s >= 0 ? `keine Daten seit ${s.age_s} s` : "noch nie empfangen";
        lines.push(`Offline: ${who}, ${seit}`);
      }
    }
    return lines;
  }

  function render(d) {
    alarmOn = !!d.alarm;
    $("alarmBanner").hidden = !alarmOn;
    if (alarmOn) {
      const lines = alarmLines(d.slaves);
      $("alarmText").replaceChildren(...lines.map((t) => {
        const p = document.createElement("div");
        p.textContent = t;
        return p;
      }));
    }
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
