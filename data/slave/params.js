(() => {
  const $ = (id) => document.getElementById(id);

  // Anzeige-Definition je Parameter. Bereiche entsprechen params.cpp.
  const GROUPS = [
    { id: "grpJig", fields: [
      { key: "jig_angle_up",        label: "Sprung-Winkel (Phase 1)", unit: "°",  min: 0,    max: 180 },
      { key: "jig_up_ms",           label: "Dauer Sprung",            unit: "ms", min: 100,  max: 10000 },
      { key: "jig_up_ramp_ms",      label: "Rampe Sprung (0° bis oben)", unit: "ms", min: 0, max: 10000 },
      { key: "jig_drop_ms",         label: "Dauer Absinken (Rampe)",  unit: "ms", min: 100,  max: 10000 },
      { key: "jig_ramp_step_ms",    label: "Rampen-Takt",             unit: "ms", min: 20,   max: 500 },
      { key: "jig_tremble_ms",      label: "Dauer Zittern",           unit: "ms", min: 0,    max: 60000 },
      { key: "jig_tremble_deg",     label: "Zitter-Winkel",           unit: "°",  min: 0,    max: 90 },
      { key: "jig_tremble_step_ms", label: "Zitter-Takt",             unit: "ms", min: 20,   max: 5000 },
    ]},
    { id: "grpTech", fields: [
      { key: "web_inactivity_ms", label: "Inaktivität bis Deep-Sleep", unit: "ms", min: 10000, max: 3600000 },
      { key: "tilt_debounce_ms",  label: "Entprellzeit Neigung",       unit: "ms", min: 0,     max: 1000 },
    ]},
    { id: "grpServo", fields: [
      { key: "pulse_min_us",      label: "PWM-Puls bei 0°",            unit: "µs", min: 300,   max: 1400 },
      { key: "pulse_max_us",      label: "PWM-Puls bei 180°",          unit: "µs", min: 1600,  max: 2700 },
    ]},
  ];

  let ws = null;
  let connectStart = 0;
  let online = false;
  let dirty = false;      // ungespeicherte Änderungen vorhanden
  let lastMsg = 0;
  let deviceValues = null; // zuletzt vom Gerät gemeldete (gespeicherte) Werte
  let jigRunning = false;  // Jigging-Zyklus läuft (aus der Telemetrie, jede Sekunde)
  let jigHoldUntil = 0;    // bis dann Telemetrie für "jig" ignorieren (nach Klick)
  // Servo (Slider und Zyklus): Modus kommt aus der Telemetrie
  let mode = "auto";
  let pendingAngle = null;
  let sendTimer = null;
  let lastSend = 0;
  let servoBusy = false;   // Servo-Zyklus läuft (Taste kurz gesperrt)
  const TEST_HINT = "Startet einen Zyklus mit den gespeicherten Werten, unabhängig vom Modus.";

  function buildForm() {
    for (const g of GROUPS) {
      const box = $(g.id);
      for (const f of g.fields) {
        const wrap = document.createElement("label");
        wrap.className = "param";
        wrap.innerHTML =
          `<span class="param-label">${f.label}</span>` +
          `<span class="param-input"><input type="number" id="p_${f.key}" ` +
          `min="${f.min}" max="${f.max}" step="1" inputmode="numeric" disabled>` +
          `<span class="unit">${f.unit}</span></span>` +
          `<span class="param-range">${f.min} – ${f.max} ${f.unit}</span>`;
        box.appendChild(wrap);
        wrap.querySelector("input").addEventListener("input", () => setDirty(true));
      }
    }
  }

  function setStatus(text, cls) {
    const el = $("status");
    el.textContent = text;
    el.className = "hint " + (cls || "");
  }

  function setDirty(v) {
    dirty = v;
    if (online) {
      $("save").disabled = !dirty;
      $("reset").disabled = false;
    }
    if (dirty) setStatus("Ungespeicherte Änderungen.", "warn");
  }

  function setOnline(v) {
    online = v;
    const el = $("conn");
    el.textContent = v ? "verbunden" : "getrennt";
    el.className = "conn " + (v ? "online" : "offline");
    for (const g of GROUPS) {
      for (const f of g.fields) $("p_" + f.key).disabled = !v;
    }
    $("save").disabled = !v || !dirty;
    $("reset").disabled = !v;
    updateTestBtn();
    updateServoControls();
  }

  // Servo nur bei Verbindung und im Manuell-Modus bedienbar
  function updateServoControls() {
    const manual = mode === "manual";
    $("servo").disabled = !online || !manual;
    $("servoCycle").disabled = !online || !manual || servoBusy;
    $("servoHint").textContent = manual
      ? "Servo wird bei Verbindungsabbruch nach 3 s ohne Signal geschaltet."
      : "Ohne Signal. Nur im Manuell-Modus bedienbar.";
  }

  // Pulslänge in µs wie im Slave (hw.cpp): linear zwischen PWM-Puls 0° und 180°.
  // Grundlage sind die gespeicherten Werte, die der Slave tatsächlich nutzt.
  function pulseFor(angle) {
    const v = deviceValues;
    if (!v || typeof v.pulse_min_us !== "number" || typeof v.pulse_max_us !== "number") return null;
    return Math.trunc(v.pulse_min_us + angle * (v.pulse_max_us - v.pulse_min_us) / 180);
  }

  // Anzeige: Winkel und Pulslänge, z. B. "90° · 1450 µs"
  function fmtServo(angle, suffix) {
    const us = pulseFor(angle);
    return `${angle}° · ${us === null ? "–" : us + " µs"}${suffix}`;
  }

  // Servo-Stellung und Modus aus der Telemetrie (jede Sekunde)
  function onServoTelemetry(d) {
    if (d.mode && d.mode !== mode) {
      mode = d.mode;
      updateServoControls();
    }
    // Countdown der WLAN-Wartung (Restzeit bis zur Abschaltung)
    if (typeof d.timeout_s === "number") {
      const s = Math.max(0, d.timeout_s);
      const mm = String(Math.floor(s / 60)).padStart(2, "0");
      const ss = String(s % 60).padStart(2, "0");
      $("timeout").textContent = `${mm}:${ss}`;
      $("timeout").parentElement.classList.toggle("warn", s <= 60);
    }
    if (typeof d.servo === "number" && d.servo >= 0) {
      $("servoVal").textContent = fmtServo(d.servo, d.servo_on ? "" : " (kein Signal)");
      if (pendingAngle === null && document.activeElement !== $("servo")) {
        $("servo").value = d.servo;
      }
    } else {
      $("servoVal").textContent = "–";
    }
  }

  // Test-Taste nur ohne laufenden Zyklus, Stopp nur mit laufendem Zyklus
  function updateTestBtn() {
    $("jigTest").disabled = !online || jigRunning;
    $("jigStop").disabled = !online || !jigRunning;
  }

  function setJigRunning(v) {
    if (v === jigRunning) return;
    jigRunning = v;
    if (!v) $("jigTestHint").textContent = TEST_HINT;
    updateTestBtn();
  }

  // Dauer eines Zyklus aus den gespeicherten Werten: Vorlauf 200 ms + Phasen 1 bis 3
  function cycleMs() {
    const v = deviceValues || {};
    return 200 + (v.jig_up_ms || 0) + (v.jig_drop_ms || 0) + (v.jig_tremble_ms || 0);
  }

  function fillForm(values) {
    for (const g of GROUPS) {
      for (const f of g.fields) {
        if (typeof values[f.key] === "number") {
          $("p_" + f.key).value = values[f.key];
        }
      }
    }
  }

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(obj));
  }

  function collect() {
    const values = {};
    for (const g of GROUPS) {
      for (const f of g.fields) {
        const raw = $("p_" + f.key).value;
        const n = parseInt(raw, 10);
        if (Number.isNaN(n)) return null;
        values[f.key] = n;
      }
    }
    return values;
  }

  function onParams(d) {
    if (d.values) {
      deviceValues = d.values;
      fillForm(d.values);
    }
    dirty = false;
    $("save").disabled = true;
    if (d.saved) {
      setStatus("Gespeichert.", "ok");
    } else {
      setStatus("Speichern fehlgeschlagen (Filesystem).", "warn");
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
    const sock = new WebSocket(`ws://${location.host}/ws`);
    ws = sock;

    sock.onopen = () => {
      lastMsg = Date.now();
      setOnline(true);
      // Beim Seitenwechsel trennt die Übersicht ihre Verbindung, der Slave geht dann auf Auto.
      // Auf der Übersicht gewählten Manuell-Modus daher wiederherstellen (Schlüssel wie in app.js).
      let saved = null;
      try { saved = localStorage.getItem("slaveMode"); } catch { /* ohne Speicher bleibt Auto */ }
      if (saved === "manual") send({ type: "mode", value: "manual" });
      send({ type: "params_get" });
    };

    sock.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      lastMsg = Date.now();
      if (!online) setOnline(true);
      if (d.type === "params") onParams(d);
      else if (d.type === "telemetry") {
        onServoTelemetry(d);
        // Kurz nach einem Klick gilt der lokale Zustand (Telemetrie kann noch vom Stand davor sein)
        if (typeof d.jig === "boolean" && Date.now() > jigHoldUntil) setJigRunning(d.jig);
      }
    };

    sock.onclose = () => {
      if (online) setOnline(false);
      setStatus("Verbindung getrennt. Das Gerät wird gesucht …", "warn");
    };
    sock.onerror = () => { /* onclose folgt, Supervisor verbindet neu */ };
  }

  // Supervisor: ohne Verbindung alle 2 s neu verbinden
  setInterval(() => {
    if (online) return;
    if (!ws || ws.readyState === WebSocket.CLOSED || Date.now() - connectStart > 3000) {
      connect();
    }
  }, 2000);

  // Watchdog: ohne Nachricht nach 5 s gilt die Verbindung als getrennt
  setInterval(() => {
    if (online && Date.now() - lastMsg > 5000) {
      setOnline(false);
      setStatus("Verbindung getrennt. Das Gerät wird gesucht …", "warn");
    }
  }, 1000);

  $("save").addEventListener("click", () => {
    const values = collect();
    if (!values) {
      setStatus("Bitte alle Felder mit gültigen Zahlen ausfüllen.", "warn");
      return;
    }
    send({ type: "params_set", values });
    setStatus("Speichere …");
  });

  $("jigTest").addEventListener("click", () => {
    const ms = cycleMs();
    send({ type: "jig_test" });
    jigHoldUntil = Date.now() + 1500;
    setJigRunning(true);
    $("jigTestHint").textContent = dirty
      ? `Zyklus läuft (ca. ${(ms / 1000).toFixed(1)} s) – mit den gespeicherten Werten, ungespeicherte Änderungen gelten noch nicht.`
      : `Zyklus läuft (ca. ${(ms / 1000).toFixed(1)} s).`;
  });

  $("jigStop").addEventListener("click", () => {
    send({ type: "jig_stop" });
    jigHoldUntil = Date.now() + 1500;
    setJigRunning(false);
  });

  // Werkseinstellung: Bestätigung im HTML-Dialog
  const resetDialog = $("resetDialog");

  $("reset").addEventListener("click", () => {
    resetDialog.showModal();
  });

  $("resetCancel").addEventListener("click", () => {
    resetDialog.close();
  });

  $("resetConfirm").addEventListener("click", () => {
    resetDialog.close();
    send({ type: "params_reset" });
    setStatus("Setze zurück …");
  });

  // Klick auf den abgedunkelten Hintergrund schliesst den Dialog
  resetDialog.addEventListener("click", (e) => {
    if (e.target === resetDialog) resetDialog.close();
  });

  $("servoCycle").addEventListener("click", () => {
    servoBusy = true;
    updateServoControls();
    send({ type: "servo_cycle" });
    // Zyklus dauert ca. 1.7 s; danach wieder freigeben, solange Manuell aktiv
    setTimeout(() => {
      servoBusy = false;
      updateServoControls();
    }, 2500);
  });

  // Slider: höchstens alle 50 ms senden, letzter Wert wird nicht verloren
  $("servo").addEventListener("input", (e) => {
    const angle = parseInt(e.target.value, 10);
    $("servoVal").textContent = fmtServo(angle, "");
    pendingAngle = angle;
    const wait = Math.max(0, 50 - (Date.now() - lastSend));
    clearTimeout(sendTimer);
    sendTimer = setTimeout(() => {
      lastSend = Date.now();
      send({ type: "servo", angle: pendingAngle });
      pendingAngle = null;
    }, wait);
  });

  buildForm();
  setOnline(false);
  connect();
})();
