(() => {
  const $ = (id) => document.getElementById(id);
  const fmt = (v, d = 1) => (typeof v === "number" ? v.toFixed(d) : "–");

  let ws = null;
  let reconnectTimer = null;
  let lastSend = 0;
  let pendingAngle = null;
  let sendTimer = null;
  let mode = "auto";

  function setConn(online) {
    const el = $("conn");
    el.textContent = online ? "verbunden" : "getrennt";
    el.className = "conn " + (online ? "online" : "offline");
  }

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify(obj));
    }
  }

  function setMode(newMode) {
    mode = newMode;
    const manual = mode === "manual";
    $("modeAuto").classList.toggle("active", !manual);
    $("modeManual").classList.toggle("active", manual);
    $("servo").disabled = !manual;
    $("modeHint").textContent = manual
      ? "Manuell: Slider steuert das Servo."
      : "Automatik: Servo ist gesperrt.";
    $("servoHint").textContent = manual
      ? "Servo wird bei Verbindungsabbruch nach 3 s stromlos."
      : "Stromlos. Nur im Manuell-Modus bedienbar.";
  }

  function updateTelemetry(d) {
    $("vbat").textContent = fmt(d.vbat, 2);
    const pct = typeof d.vbat === "number"
      ? Math.max(0, Math.min(100, ((d.vbat - 4.0) / (5.8 - 4.0)) * 100))
      : 0;
    $("vbatBar").style.width = pct + "%";

    $("tempAir").textContent = fmt(d.temp_air);
    $("tempWater").textContent = fmt(d.temp_water);

    $("tiltCount").textContent = d.tilt_count ?? "–";
    $("tiltLast").textContent = d.tilt_last_s >= 0 ? `vor ${d.tilt_last_s} s` : "keines";
    $("lora").textContent = d.lora ?? "–";

    if (d.mode && d.mode !== mode) setMode(d.mode);

    if (typeof d.servo === "number" && d.servo >= 0) {
      $("servoVal").textContent = d.servo;
      if (pendingAngle === null && document.activeElement !== $("servo")) {
        $("servo").value = d.servo;
      }
    } else {
      $("servoVal").textContent = "–";
    }
  }

  function connect() {
    ws = new WebSocket(`ws://${location.host}/ws`);

    ws.onopen = () => {
      setConn(true);
      send({ type: "mode", value: mode });
    };

    ws.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      if (d.type === "telemetry") updateTelemetry(d);
    };

    ws.onclose = () => {
      setConn(false);
      clearTimeout(reconnectTimer);
      reconnectTimer = setTimeout(connect, 2000);
    };

    ws.onerror = () => ws.close();
  }

  $("modeAuto").addEventListener("click", () => {
    setMode("auto");
    send({ type: "mode", value: "auto" });
  });

  $("modeManual").addEventListener("click", () => {
    setMode("manual");
    send({ type: "mode", value: "manual" });
  });

  // Slider: höchstens alle 50 ms senden, letzter Wert wird nicht verloren
  $("servo").addEventListener("input", (e) => {
    const angle = parseInt(e.target.value, 10);
    $("servoVal").textContent = angle;
    pendingAngle = angle;
    const wait = Math.max(0, 50 - (Date.now() - lastSend));
    clearTimeout(sendTimer);
    sendTimer = setTimeout(() => {
      lastSend = Date.now();
      console.log(`Servo-Befehl: ${pendingAngle}°`);
      send({ type: "servo", angle: pendingAngle });
      pendingAngle = null;
    }, wait);
  });

  // Darstellung: auto (System), hell oder dunkel. Auswahl bleibt im Browser gespeichert.
  const THEMES = ["auto", "light", "dark"];
  const THEME_LABELS = { auto: "Auto", light: "Hell", dark: "Dunkel" };

  function applyTheme(theme) {
    if (theme === "auto") {
      delete document.documentElement.dataset.theme;
    } else {
      document.documentElement.dataset.theme = theme;
    }
    $("themeBtn").textContent = THEME_LABELS[theme];
  }

  function readTheme() {
    try {
      const t = localStorage.getItem("theme");
      return THEMES.includes(t) ? t : "auto";
    } catch {
      return "auto";
    }
  }

  function saveTheme(theme) {
    try { localStorage.setItem("theme", theme); } catch { /* ohne Speicher egal */ }
  }

  $("themeBtn").addEventListener("click", () => {
    const current = readTheme();
    const next = THEMES[(THEMES.indexOf(current) + 1) % THEMES.length];
    saveTheme(next);
    applyTheme(next);
  });

  applyTheme(readTheme());

  setMode("auto");
  connect();
})();
