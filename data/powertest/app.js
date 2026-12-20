(() => {
  const $ = (id) => document.getElementById(id);

  let ws = null;
  let connectStart = 0;
  let online = false;
  let lastMsg = 0;

  const RANGES = {
    pulse: { min: 10, max: 60000 },
    pause: { min: 10, max: 600000 },
    interval: { min: 1000, max: 60000 },
    loadPulse: { min: 10, max: 5000 },
  };

  function setStatus(text, cls) {
    const el = $("status");
    el.textContent = text;
    el.className = "hint " + (cls || "");
  }

  function setOnline(v) {
    online = v;
    const el = $("conn");
    el.textContent = v ? "verbunden" : "getrennt";
    el.className = "conn " + (v ? "online" : "offline");
    const enabled = v;
    document.querySelectorAll('input[name="mode"], input[name="source"]').forEach((r) => { r.disabled = !enabled; });
    $("pulse").disabled = !enabled;
    $("pause").disabled = !enabled;
    $("interval").disabled = !enabled;
    $("loadPulse").disabled = !enabled;
    $("save").disabled = !enabled;
    $("factory").disabled = !enabled;
  }

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(obj));
  }

  // Werte aus dem Formular lesen, nur gültige Zahlen
  function readForm() {
    const mode = document.querySelector('input[name="mode"]:checked');
    const source = document.querySelector('input[name="source"]:checked');
    const pulse = parseInt($("pulse").value, 10);
    const pause = parseInt($("pause").value, 10);
    const interval = parseInt($("interval").value, 10);
    const loadPulse = parseInt($("loadPulse").value, 10);
    return {
      mode: mode ? mode.value : "off",
      load_source: source ? source.value : undefined,
      pulse_ms: Number.isNaN(pulse) ? undefined : pulse,
      pause_ms: Number.isNaN(pause) ? undefined : pause,
      interval_ms: Number.isNaN(interval) ? undefined : interval,
      load_pulse_ms: Number.isNaN(loadPulse) ? undefined : loadPulse,
    };
  }

  // Formular mit dem Gerätezustand füllen. Das gerade bearbeitete Feld bleibt unverändert.
  function fillForm(s) {
    document.querySelectorAll('input[name="mode"]').forEach((r) => {
      r.checked = r.value === s.mode;
    });
    document.querySelectorAll('input[name="source"]').forEach((r) => {
      r.checked = r.value === s.load_source;
    });
    if (document.activeElement !== $("pulse")) $("pulse").value = s.pulse_ms;
    if (document.activeElement !== $("pause")) $("pause").value = s.pause_ms;
    if (document.activeElement !== $("interval")) $("interval").value = s.interval_ms;
    if (document.activeElement !== $("loadPulse")) $("loadPulse").value = s.load_pulse_ms;
  }

  function renderState(s) {
    const box = $("outState");
    let text = s.out ? "Ausgang: EIN" : "Ausgang: AUS";
    if (s.wifi_out) text += " + WLAN";
    box.textContent = text;
    box.classList.toggle("on", !!s.out);
    fillForm(s);
  }

  // Jede Änderung wirkt sofort auf dem Gerät. Zahlen werden vorher geprüft.
  // Liefert false, wenn ein Wert ungültig ist und nichts gesendet wurde.
  function sendLive() {
    const v = readForm();
    if (v.pulse_ms === undefined || v.pulse_ms < RANGES.pulse.min || v.pulse_ms > RANGES.pulse.max) {
      setStatus(`Pulslänge muss zwischen ${RANGES.pulse.min} und ${RANGES.pulse.max} ms liegen.`, "warn");
      return false;
    }
    if (v.pause_ms === undefined || v.pause_ms < RANGES.pause.min || v.pause_ms > RANGES.pause.max) {
      setStatus(`Pausendauer muss zwischen ${RANGES.pause.min} und ${RANGES.pause.max} ms liegen.`, "warn");
      return false;
    }
    if (v.interval_ms === undefined || v.interval_ms < RANGES.interval.min || v.interval_ms > RANGES.interval.max) {
      setStatus(`Lastpuls-Intervall muss zwischen ${RANGES.interval.min} und ${RANGES.interval.max} ms liegen.`, "warn");
      return false;
    }
    if (v.load_pulse_ms === undefined || v.load_pulse_ms < RANGES.loadPulse.min || v.load_pulse_ms > RANGES.loadPulse.max) {
      setStatus(`Lastpuls-Dauer muss zwischen ${RANGES.loadPulse.min} und ${RANGES.loadPulse.max} ms liegen.`, "warn");
      return false;
    }
    if (v.load_pulse_ms > v.interval_ms / 2) {
      setStatus("Lastpuls-Dauer darf höchstens das halbe Lastpuls-Intervall betragen.", "warn");
      return false;
    }
    send({ type: "set", ...v });
    setStatus("Änderung wirkt, noch nicht gespeichert.", "");
    return true;
  }

  function onResult(d) {
    if (d.what === "save") {
      setStatus(d.ok ? "Gespeichert." : "Speichern fehlgeschlagen (Filesystem).", d.ok ? "ok" : "warn");
    } else if (d.what === "factory") {
      setStatus(d.ok ? "Werkseinstellung geladen und gespeichert." : "Zurücksetzen fehlgeschlagen.", d.ok ? "ok" : "warn");
    }
  }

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
    const sock = new WebSocket(`ws://${location.host}/powertest/ws`);
    ws = sock;

    sock.onopen = () => {
      lastMsg = Date.now();
      setOnline(true);
      send({ type: "get" });
    };

    sock.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      lastMsg = Date.now();
      if (!online) setOnline(true);
      if (d.type === "state") renderState(d);
      if (d.type === "result") onResult(d);
    };

    sock.onclose = () => {
      if (online) setOnline(false);
      setStatus("Verbindung getrennt. Das Gerät wird gesucht …", "warn");
    };
    sock.onerror = () => { /* onclose folgt */ };
  }

  setInterval(() => {
    if (online) return;
    if (!ws || ws.readyState === WebSocket.CLOSED || Date.now() - connectStart > 3000) {
      connect();
    }
  }, 2000);

  // Heartbeat: Gerät antwortet auf jedes "get" mit dem Zustand.
  // Kommt länger nichts zurück, gilt die Verbindung als getrennt.
  setInterval(() => {
    if (online) send({ type: "get" });
  }, 2000);

  setInterval(() => {
    if (online && Date.now() - lastMsg > 5000) {
      setOnline(false);
      setStatus("Verbindung getrennt. Das Gerät wird gesucht …", "warn");
    }
  }, 1000);

  document.querySelectorAll('input[name="mode"], input[name="source"]').forEach((r) => {
    r.addEventListener("change", sendLive);
  });
  $("pulse").addEventListener("change", sendLive);
  $("pause").addEventListener("change", sendLive);
  $("interval").addEventListener("change", sendLive);
  $("loadPulse").addEventListener("change", sendLive);

  $("save").addEventListener("click", () => {
    // Vor dem Speichern die aktuellen Werte senden, dann speichern.
    // Bei ungültigen Werten wird nichts gespeichert.
    if (!sendLive()) return;
    send({ type: "save" });
    setStatus("Speichere …");
  });

  // Werkseinstellung: Bestätigung im HTML-Dialog
  const factoryDialog = $("factoryDialog");

  $("factory").addEventListener("click", () => {
    factoryDialog.showModal();
  });

  $("factoryCancel").addEventListener("click", () => {
    factoryDialog.close();
  });

  $("factoryConfirm").addEventListener("click", () => {
    factoryDialog.close();
    send({ type: "factory" });
    setStatus("Setze zurück …");
  });

  // Klick auf den abgedunkelten Hintergrund schliesst den Dialog
  factoryDialog.addEventListener("click", (e) => {
    if (e.target === factoryDialog) factoryDialog.close();
  });

  setOnline(false);
  connect();
})();
