(() => {
  const $ = (id) => document.getElementById(id);
  const fmt = (v) => (typeof v === "number" ? v.toFixed(1) : "–");
  // Text für innerHTML entschärfen (Namen aus devices.json)
  const esc = (t) => String(t ?? "").replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" })[c]);

  let ws = null;
  let connectStart = 0;
  let online = false;
  let lastMsg = 0;          // Zeitpunkt des letzten WebSocket-Transfers (Browser-Uhr)
  let alarmOn = false;
  let masterInfo = null;    // letzter Masterstatus vom Backend: {clients, uptime_s}
  let connMuted = false;    // Warnton bei Verbindungsverlust quittiert (bis zur Wiederverbindung)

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
    // Ohne Verbindung kann am Master nicht quittiert werden: dann lokal stummschaltbar
    if (soundEnabled && !(connLost && connMuted)) {
      if (alarmOn) kind = "alarm";
      else if (connLost) kind = "conn";
    }
    $("muteBtn").hidden = !(connLost && kind);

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
    if (v) {
      everOnline = true;
      connMuted = false;  // nächster Verbindungsverlust warnt wieder
    }
    updateSound();  // Verbindungsfehler löst den Ton aus, Wiederverbindung stoppt ihn
    renderMaster();
  }

  $("muteBtn").addEventListener("click", () => {
    connMuted = true;
    updateSound();
  });

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(obj));
  }

  // ---------- Darstellung ----------
  // LoRa-Feldstärke in dBm mit grober Einstufung, null = unbekannt
  function fmtRssi(v) {
    if (typeof v !== "number") return "–";
    const q = v >= -100 ? "gut" : v >= -115 ? "mittel" : "schwach";
    return `${v} dBm (${q})`;
  }

  // Ankerschutz (anchorswitch): true = Kontakt geschlossen, null = unbekannt
  function fmtAnchor(v) {
    if (typeof v !== "boolean") return "–";
    return v ? "geschlossen" : "offen";
  }

  const fmtSince = (s) => (s < 60 ? `vor ${s} s` : `vor ${Math.floor(s / 60)} min ${s % 60} s`);

  function fmtUptime(s) {
    const h = Math.floor(s / 3600);
    const m = String(Math.floor((s % 3600) / 60)).padStart(2, "0");
    const sec = String(s % 60).padStart(2, "0");
    return `${h}:${m}:${sec}`;
  }

  // Masterstatus: Verbindung Browser ↔ Master, Clients am Master, Alter des letzten Transfers.
  // Wird jede Sekunde neu gezeichnet, damit der Zähler auch ohne Verbindung läuft.
  function renderMaster() {
    const card = $("master");
    const since = lastMsg ? Math.floor((Date.now() - lastMsg) / 1000) : null;
    const sinceText = since === null ? "–" : fmtSince(since);
    const clients = masterInfo ? masterInfo.clients : null;
    let clientsText = "–";
    if (clients !== null) clientsText = online ? String(clients) : `– (zuletzt ${clients})`;
    const uptime = masterInfo && online ? fmtUptime(masterInfo.uptime_s + (since || 0)) : "–";
    let rssi = "–";
    if (masterInfo && typeof masterInfo.rssi === "number") {
      // Umbruch nach der Qualität: Feldstärke oben, Slave und Alter darunter
      rssi = `${fmtRssi(masterInfo.rssi)},<br>Slave ${masterInfo.rssi_slave}, ${fmtSince(masterInfo.rssi_age_s)}`;
    }

    const mt = masterInfo && Array.isArray(masterInfo.temps) ? masterInfo.temps : [];

    card.className = "card slave" + (online ? "" : " alarm");
    card.innerHTML = `
      <div class="head">
        <span class="name">Master</span>
        <span class="badge ${online ? "online" : "offline"}">${online ? "verbunden" : "getrennt"}</span>
      </div>
      <dl>
        <dt>Browser ↔ Master</dt><dd>${online ? "WebSocket verbunden" : "keine Verbindung"}</dd>
        <dt>Clients am Master</dt><dd>${clientsText}</dd>
        <dt>Letzte Verbindung</dt><dd>${sinceText}</dd>
        <dt>Laufzeit Master</dt><dd>${uptime}</dd>
        <dt>Letzter LoRa-Empfang</dt><dd>${rssi}</dd>
        ${mt.map((t) => `<dt>${esc(t.name)}</dt><dd>${fmt(t.value)} °C</dd>`).join("")}
      </dl>
    `;
    if (!online) {
      $("offlineInfo").textContent = since === null
        ? "Das Gerät wird gesucht …"
        : `Das Gerät wird gesucht … Letzte Verbindung ${sinceText}.`;
    }
  }

  function renderSlave(s) {
    const card = document.createElement("div");
    const alarm = s.tilt_open || s.offline_open;
    card.className = "card slave" + (alarm ? " alarm" : "");

    let status;
    if (!s.seen) status = ["nicht gesehen", ""];
    else if (s.online) status = ["online", "online"];
    else status = ["offline", "offline"];

    let age = "–";
    if (s.age_s >= 0) age = `vor ${s.age_s.toLocaleString("de-CH")} s`;

    // Laufzeit: Stand beim letzten Paket + Alter des Pakets; offline nur der letzte Stand
    let uptime = "–";
    if (s.uptime_s >= 0) {
      uptime = s.online ? fmtUptime(s.uptime_s + Math.max(s.age_s, 0))
                        : `– (zuletzt ${fmtUptime(s.uptime_s)})`;
    }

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
        <dt class="n-air"></dt><dd>${fmt(s.temp_air)} °C</dd>
        <dt class="n-water"></dt><dd>${fmt(s.temp_water)} °C</dd>
        <dt>Neigungs-Ereignisse</dt><dd>${s.tilt_count ?? "–"}</dd>
        <dt>Neigungsschalter</dt><dd>${!s.seen ? "–" : (s.tilt_low ? "geneigt" : "frei")}</dd>
        <dt>Ankerschutz</dt><dd>${fmtAnchor(s.anchorswitch)}</dd>
        <dt>Letzte Meldung</dt><dd>${age}</dd>
        <dt>Laufzeit</dt><dd>${uptime}</dd>
        <dt>Feldstärke am Master</dt><dd>${fmtRssi(s.rssi_master)}</dd>
        <dt>Feldstärke am Slave</dt><dd>${fmtRssi(s.rssi_slave)}</dd>
      </dl>
      ${alarmText ? `<p class="alarm-text"></p>` : ""}
    `;
    card.querySelector(".name").textContent = s.name;
    card.querySelector(".n-air").textContent = s.name_air || "Lufttemperatur";
    card.querySelector(".n-water").textContent = s.name_water || "Wassertemperatur";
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
    if (d.master) masterInfo = d.master;
    renderMaster();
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
    renderMaster();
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
