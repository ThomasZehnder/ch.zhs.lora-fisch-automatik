(() => {
  const $ = (id) => document.getElementById(id);
  const fmt = (v, d = 1) => (typeof v === "number" ? v.toFixed(d) : "–");

  let ws = null;
  let connectStart = 0;
  let lastSend = 0;
  let pendingAngle = null;
  let sendTimer = null;
  let mode = "auto";
  let wlanOffRequested = false;
  let jigRunning = false;   // Jigging-Zyklus läuft (aus der Telemetrie)
  let jigHoldUntil = 0;     // bis dann Telemetrie für "jig" ignorieren (nach Klick)

  // Start nur im Manuell-Modus und wenn kein Zyklus läuft; Stopp nur bei laufendem Zyklus
  function updateJigButtons() {
    $("jigCycle").disabled = mode !== "manual" || jigRunning;
    $("jigStop").disabled = !jigRunning;
  }

  function setConn(online) {
    const el = $("conn");
    el.textContent = online ? "verbunden" : "getrennt";
    el.className = "conn " + (online ? "online" : "offline");
    // Bei getrennter Verbindung die Oberfläche sperren
    $("offline").hidden = online;
  }

  // Letzter Empfang vom Gerät. Telemetrie kommt jede Sekunde.
  let lastMsg = 0;
  let online = false;

  function markOffline() {
    if (!online) return;
    online = false;
    setConn(false);
    if (wlanOffRequested) {
      $("wlanHint").textContent = "WLAN ist aus. Das Gerät ist im Deep-Sleep.";
      $("timeout").textContent = "aus";
    }
  }

  // Watchdog: Ohne Daten nach 3 s gilt die Verbindung als getrennt.
  // Nötig, weil das Gerät bei WLAN-Aus keine Abmeldung mehr senden kann.
  setInterval(() => {
    if (online && Date.now() - lastMsg > 3000) markOffline();
  }, 1000);

  // Supervisor: Solange keine Verbindung steht, wird alle 2 s neu verbunden.
  // Unabhängig vom Zustand der Websocket-Ereignisse.
  setInterval(() => {
    if (online) return;
    if (!ws || ws.readyState === WebSocket.CLOSED || Date.now() - connectStart > 3000) {
      connect();
    }
  }, 2000);

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify(obj));
    }
  }

  // Modus im Browser speichern, damit er beim Seitenwechsel erhalten bleibt
  const MODE_KEY = "slaveMode";

  function readSavedMode() {
    try {
      const m = localStorage.getItem(MODE_KEY);
      return m === "manual" ? "manual" : "auto";
    } catch {
      return "auto";
    }
  }

  function saveMode(m) {
    try { localStorage.setItem(MODE_KEY, m); } catch { /* ohne Speicher egal */ }
  }

  function setMode(newMode) {
    mode = newMode;
    const manual = mode === "manual";
    $("modeAuto").classList.toggle("active", !manual);
    $("modeManual").classList.toggle("active", manual);
    $("servo").disabled = !manual;
    $("servoCycle").disabled = !manual;
    updateJigButtons();
    $("modeHint").textContent = manual
      ? "Manuell: Slider steuert das Servo."
      : "Automatik: Servo ist gesperrt.";
    $("servoHint").textContent = manual
      ? "Servo wird bei Verbindungsabbruch nach 3 s ohne Signal geschaltet."
      : "Ohne Signal. Nur im Manuell-Modus bedienbar.";
  }

  // LoRa-Feldstärke in dBm mit grober Einstufung, null = unbekannt
  function fmtRssi(v) {
    if (typeof v !== "number") return "–";
    const q = v >= -100 ? "gut" : v >= -115 ? "mittel" : "schwach";
    return `${v} dBm (${q})`;
  }

  // Slave-Nummer im Titel und im Browser-Tab; 0 = MAC nicht in devices.json
  let shownNumber = null;
  function showNumber(n) {
    if (typeof n !== "number" || n === shownNumber) return;
    shownNumber = n;
    const text = n > 0 ? `Fischautomatik Slave ${n}` : "Fischautomatik Slave (nicht in devices.json)";
    $("title").textContent = text;
    document.title = n > 0 ? `SL${n}-Fischautomatik` : "SL-Fischautomatik";
  }

  function updateTelemetry(d) {
    showNumber(d.number);

    $("tempAir").textContent = fmt(d.temp_air);
    $("tempWater").textContent = fmt(d.temp_water);
    if (d.name_air) $("nameAir").textContent = d.name_air;
    if (d.name_water) $("nameWater").textContent = d.name_water;

    $("tiltLow").textContent = typeof d.tilt_low === "boolean" ? (d.tilt_low ? "geneigt" : "frei") : "–";
    $("tiltCount").textContent = d.tilt_count ?? "–";
    $("anchor").textContent = typeof d.anchorswitch === "boolean" ? (d.anchorswitch ? "geschlossen" : "offen") : "–";
    $("tiltLast").textContent = d.tilt_last_s >= 0 ? `vor ${d.tilt_last_s} s` : "keines";
    $("lora").textContent = d.lora ?? "–";
    $("rssiSlave").textContent = fmtRssi(d.rssi_slave);
    $("rssiMaster").textContent = fmtRssi(d.rssi_master);

    if (d.mode && d.mode !== mode) setMode(d.mode);
    // Kurz nach einem Klick gilt der lokale Zustand (Telemetrie kann noch vom Stand davor sein)
    if (typeof d.jig === "boolean" && d.jig !== jigRunning && Date.now() > jigHoldUntil) {
      jigRunning = d.jig;
      updateJigButtons();
    }

    if (typeof d.timeout_s === "number") {
      const s = Math.max(0, d.timeout_s);
      const mm = String(Math.floor(s / 60)).padStart(2, "0");
      const ss = String(s % 60).padStart(2, "0");
      $("timeout").textContent = `${mm}:${ss}`;
      $("timeout").parentElement.classList.toggle("warn", s <= 60);
    }

    if (typeof d.servo === "number" && d.servo >= 0) {
      $("servoVal").textContent = d.servo + (d.servo_on ? "" : " (kein Signal)");
      if (pendingAngle === null && document.activeElement !== $("servo")) {
        $("servo").value = d.servo;
      }
    } else {
      $("servoVal").textContent = "–";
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
      // Gerät ist wieder da: Abschalt-Status zurücksetzen
      wlanOffRequested = false;
      $("wlanOff").disabled = false;
      $("wlanHint").textContent = "";
      online = true;
      lastMsg = Date.now();
      setConn(true);
      send({ type: "mode", value: mode });
    };

    sock.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      lastMsg = Date.now();
      if (!online) {
        online = true;
        setConn(true);
      }
      if (d.type === "telemetry") updateTelemetry(d);
    };

    sock.onclose = () => markOffline();
    sock.onerror = () => { /* onclose folgt, Supervisor verbindet neu */ };
  }

  const dialog = $("wlanDialog");

  $("wlanOff").addEventListener("click", () => {
    dialog.showModal();
  });

  $("wlanCancel").addEventListener("click", () => {
    dialog.close();
  });

  $("wlanConfirm").addEventListener("click", () => {
    dialog.close();
    wlanOffRequested = true;
    $("wlanOff").disabled = true;
    $("wlanHint").textContent = "WLAN wird ausgeschaltet …";
    send({ type: "wlan_off" });
  });

  // Klick auf den abgedunkelten Hintergrund schliesst den Dialog
  dialog.addEventListener("click", (e) => {
    if (e.target === dialog) dialog.close();
  });

  $("servoCycle").addEventListener("click", () => {
    const btn = $("servoCycle");
    btn.disabled = true;
    send({ type: "servo_cycle" });
    // Zyklus dauert ca. 1.7 s; danach wieder freigeben, solange Manuell aktiv
    setTimeout(() => { btn.disabled = mode !== "manual"; }, 2500);
  });

  // Tasten folgen dem Zustand "jig" der Telemetrie (jede Sekunde)
  $("jigCycle").addEventListener("click", () => {
    send({ type: "jig_cycle" });
    jigHoldUntil = Date.now() + 1500;
    jigRunning = true;
    updateJigButtons();
  });

  $("jigStop").addEventListener("click", () => {
    send({ type: "jig_stop" });
    jigHoldUntil = Date.now() + 1500;
    jigRunning = false;
    updateJigButtons();
  });

  $("modeAuto").addEventListener("click", () => {
    saveMode("auto");
    setMode("auto");
    send({ type: "mode", value: "auto" });
  });

  $("modeManual").addEventListener("click", () => {
    saveMode("manual");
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

  // Gewählter Modus bleibt beim Seitenwechsel erhalten (Browser-Speicher)
  setMode(readSavedMode());
  setConn(false);  // Start: Oberfläche bis zur ersten Verbindung gesperrt
  connect();
})();
