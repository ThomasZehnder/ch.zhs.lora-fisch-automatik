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
      { key: "pulse_min_us",      label: "PWM-Puls bei 0°",            unit: "µs", min: 300,   max: 1400 },
      { key: "pulse_max_us",      label: "PWM-Puls bei 180°",          unit: "µs", min: 1600,  max: 2700 },    ]},
  ];

  let ws = null;
  let connectStart = 0;
  let online = false;
  let dirty = false;      // ungespeicherte Änderungen vorhanden
  let lastMsg = 0;
  let deviceValues = null; // zuletzt vom Gerät gemeldete (gespeicherte) Werte
  let testUntil = 0;       // Testzyklus läuft bis zu diesem Zeitpunkt (Browser-Uhr)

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
  }

  // Test-Taste: nur mit Verbindung und solange kein Testzyklus läuft
  function updateTestBtn() {
    const running = Date.now() < testUntil;
    $("jigTest").disabled = !online || running;
    if (!running && testUntil) {
      testUntil = 0;
      $("jigTestHint").textContent = "Startet einen Zyklus mit den gespeicherten Werten, unabhängig vom Modus.";
    }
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
      send({ type: "params_get" });
    };

    sock.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      lastMsg = Date.now();
      if (!online) setOnline(true);
      if (d.type === "params") onParams(d);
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
    testUntil = Date.now() + ms + 500;
    $("jigTestHint").textContent = dirty
      ? `Zyklus läuft (ca. ${(ms / 1000).toFixed(1)} s) – mit den gespeicherten Werten, ungespeicherte Änderungen gelten noch nicht.`
      : `Zyklus läuft (ca. ${(ms / 1000).toFixed(1)} s).`;
    updateTestBtn();
  });
  setInterval(updateTestBtn, 500);

  $("reset").addEventListener("click", () => {
    if (!confirm("Alle Parameter auf die Werkseinstellung zurücksetzen?")) return;
    send({ type: "params_reset" });
    setStatus("Setze zurück …");
  });

  buildForm();
  setOnline(false);
  connect();
})();
