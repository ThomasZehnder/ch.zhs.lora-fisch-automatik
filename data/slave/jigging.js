(() => {
  const $ = (id) => document.getElementById(id);
  const HOLD_MS = 1500;      // nach einem Klick Telemetrie für "jig" ignorieren
  const PHASE_NAMES = ["Vorlauf", "Sprung", "Absinken", "Zittern", "Ruhe"];

  let ws = null;
  let connectStart = 0;
  let online = false;
  let lastMsg = 0;
  let vals = null;          // gespeicherte Jigging-Werte vom Gerät
  let prof = null;          // berechnetes Profil (Punkte und Phasengrenzen)
  let running = false;      // Zyklus läuft
  let startMs = 0;          // Beginn des laufenden Zyklus (Browser-Zeit)
  let stopElapsedS = null;  // eingefrorene Position nach Stopp oder Ende (s)
  let holdUntil = 0;

  // Gleiche Rampenlogik wie hw.cpp (rampAngle): Winkel ändert sich nur im Rampen-Takt
  function rampAngle(from, to, el, dur, step) {
    if (dur === 0 || el >= dur) return to;
    el -= el % step;
    return from + Math.trunc((to - from) * el / dur);
  }

  // Profil nach demselben Ablauf wie das Gerät: Vorlauf 200 ms, Sprung, Absinken, Zittern
  function buildProfile(v) {
    const step = Math.max(1, v.jig_ramp_step_ms);
    const up = v.jig_angle_up;
    const upMs = v.jig_up_ms;
    const upRamp = Math.min(v.jig_up_ramp_ms, upMs);
    const dropMs = v.jig_drop_ms;
    const trem = v.jig_tremble_ms;
    const tStep = Math.max(1, v.jig_tremble_step_ms);
    const deg = v.jig_tremble_deg;

    const P = [];
    // Punkt anfügen; Winkelsprünge werden senkrecht gezeichnet
    const add = (t, a) => {
      const last = P[P.length - 1];
      if (last && last.t === t && last.a === a) return;
      if (last && last.a !== a && last.t < t) P.push({ t, a: last.a });
      P.push({ t, a });
    };

    const T0 = 200;
    add(0, 0);
    add(T0, 0);

    for (let el = 0; el < upRamp; el += step) add(T0 + el, rampAngle(0, up, el, upRamp, step));
    add(T0 + upRamp, up);
    const T1 = T0 + upMs;
    add(T1, up);

    for (let el = 0; el < dropMs; el += step) add(T1 + el, rampAngle(up, 0, el, dropMs, step));
    const T2 = T1 + dropMs;
    add(T2, 0);

    for (let k = 0; k * tStep < trem; k++) add(T2 + k * tStep, k % 2 === 1 ? deg : 0);
    const T3 = T2 + trem;
    add(T3, 0);

    return { P, T0, T1, T2, T3, total: T3 + 500 };
  }

  // Winkel zu einer Zeit (ms), linear zwischen den Punkten
  function angleAt(t) {
    const P = prof.P;
    if (t <= P[0].t) return P[0].a;
    for (let i = 1; i < P.length; i++) {
      const a = P[i - 1], b = P[i];
      if (t <= b.t) {
        if (b.t === a.t) return b.a;
        return a.a + (b.a - a.a) * (t - a.t) / (b.t - a.t);
      }
    }
    return P[P.length - 1].a;
  }

  function phaseAt(t) {
    if (t < prof.T0) return PHASE_NAMES[0];
    if (t < prof.T1) return PHASE_NAMES[1];
    if (t < prof.T2) return PHASE_NAMES[2];
    if (t < prof.T3) return PHASE_NAMES[3];
    return PHASE_NAMES[4];
  }

  // Position des Cursors in ms, null = keine Anzeige
  function cursorMs() {
    if (!prof) return null;
    if (running) return Math.min(Math.max(Date.now() - startMs, 0), prof.total);
    if (stopElapsedS !== null) return Math.min(Math.max(stopElapsedS * 1000, 0), prof.total);
    return null;
  }

  function draw() {
    const cv = $("chart");
    const dpr = window.devicePixelRatio || 1;
    const W = cv.clientWidth, H = cv.clientHeight;
    if (cv.width !== Math.round(W * dpr) || cv.height !== Math.round(H * dpr)) {
      cv.width = Math.round(W * dpr);
      cv.height = Math.round(H * dpr);
    }
    const ctx = cv.getContext("2d");
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, W, H);

    const L = 52, R = 16, T = 16, B = 40;
    const pw = W - L - R, ph = H - T - B;
    const total = prof ? prof.total : 10000;
    const x = (ms) => L + ms / total * pw;
    const y = (a) => T + ph - (a / 180) * ph;
    const textColor = getComputedStyle(cv).color;
    const gridColor = "rgba(127,127,127,0.3)";

    ctx.font = "12px sans-serif";
    ctx.textBaseline = "middle";

    // Winkel-Raster
    ctx.fillStyle = textColor;
    ctx.strokeStyle = gridColor;
    ctx.lineWidth = 1;
    for (let a = 0; a <= 180; a += 30) {
      ctx.beginPath();
      ctx.moveTo(L, y(a));
      ctx.lineTo(W - R, y(a));
      ctx.stroke();
      ctx.fillText(a + "°", 8, y(a));
    }

    // Zeit-Raster
    ctx.textBaseline = "top";
    ctx.textAlign = "center";
    const stepMs = total > 60000 ? 10000 : 5000;
    for (let t = 0; t <= total; t += stepMs) {
      ctx.beginPath();
      ctx.moveTo(x(t), T);
      ctx.lineTo(x(t), T + ph);
      ctx.stroke();
      ctx.fillText((t / 1000) + " s", x(t), T + ph + 8);
    }
    ctx.textAlign = "left";

    if (!prof) {
      ctx.textBaseline = "middle";
      ctx.fillText("Keine Werte geladen", L + 12, T + ph / 2);
      return;
    }

    // Phasengrenzen mit Namen
    ctx.setLineDash([4, 4]);
    ctx.strokeStyle = "rgba(127,127,127,0.6)";
    const bounds = [["Sprung", prof.T0], ["Absinken", prof.T1], ["Zittern", prof.T2], ["Ruhe", prof.T3]];
    ctx.textBaseline = "top";
    for (const [name, t] of bounds) {
      ctx.beginPath();
      ctx.moveTo(x(t), T);
      ctx.lineTo(x(t), T + ph);
      ctx.stroke();
      ctx.fillStyle = textColor;
      ctx.fillText(name, x(t) + 4, T + 2);
    }
    ctx.setLineDash([]);

    // Profil
    ctx.strokeStyle = "#1f6fb2";
    ctx.lineWidth = 2;
    ctx.beginPath();
    prof.P.forEach((p, i) => (i === 0 ? ctx.moveTo(x(p.t), y(p.a)) : ctx.lineTo(x(p.t), y(p.a))));
    ctx.stroke();

    // Aktuelle Position
    const tm = cursorMs();
    if (tm !== null) {
      const xx = x(tm), a = angleAt(tm);
      ctx.strokeStyle = "#d9480f";
      ctx.lineWidth = 1.5;
      ctx.beginPath();
      ctx.moveTo(xx, T);
      ctx.lineTo(xx, T + ph);
      ctx.stroke();
      ctx.fillStyle = "#d9480f";
      ctx.beginPath();
      ctx.arc(xx, y(a), 5, 0, Math.PI * 2);
      ctx.fill();
    }

    readouts(tm);
  }

  function readouts(tm) {
    if (tm === null || !prof) {
      $("time").textContent = "–";
      $("angle").textContent = "–";
      $("phase").textContent = "–";
      return;
    }
    $("time").textContent = (tm / 1000).toFixed(1) + " s";
    $("angle").textContent = Math.round(angleAt(tm)) + "°";
    $("phase").textContent = phaseAt(tm);
  }

  function status() {
    if (!online) return "Verbindung getrennt. Das Gerät wird gesucht …";
    if (!prof) return "Werte werden geladen …";
    if (running) return "Läuft: " + phaseAt(cursorMs());
    if (stopElapsedS !== null) {
      return stopElapsedS * 1000 >= prof.total
        ? "Zyklus beendet."
        : "Gestoppt bei " + stopElapsedS.toFixed(1) + " s.";
    }
    return "Bereit. Der Test läuft mit den gespeicherten Werten, in jedem Modus.";
  }

  function updateButtons() {
    $("start").disabled = !online || running;
    $("stop").disabled = !online || !running;
    $("status").textContent = status();
  }

  function setOnline(v) {
    online = v;
    const el = $("conn");
    el.textContent = v ? "verbunden" : "getrennt";
    el.className = "conn " + (v ? "online" : "offline");
    $("offline").hidden = v;
    updateButtons();
  }

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(obj));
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

      if (d.type === "params" && d.values) {
        vals = d.values;
        prof = buildProfile(vals);
        updateButtons();
      } else if (d.type === "telemetry" && typeof d.jig === "boolean" && Date.now() > holdUntil) {
        // Zyklus durch andere Bedienung gestartet oder beendet: Anzeige übernehmen
        if (d.jig && !running) {
          running = true;
          startMs = Date.now();
          stopElapsedS = null;
        } else if (!d.jig && running) {
          stopElapsedS = (Date.now() - startMs) / 1000;
          running = false;
        }
        updateButtons();
      }
    };

    sock.onclose = () => setOnline(false);
    sock.onerror = () => { /* onclose folgt, Supervisor verbindet neu */ };
  }

  $("start").addEventListener("click", () => {
    if (!online || running) return;
    send({ type: "jig_test" });
    holdUntil = Date.now() + HOLD_MS;
    running = true;
    startMs = Date.now();
    stopElapsedS = null;
    updateButtons();
  });

  $("stop").addEventListener("click", () => {
    if (!online || !running) return;
    send({ type: "jig_stop" });
    holdUntil = Date.now() + HOLD_MS;
    stopElapsedS = (Date.now() - startMs) / 1000;
    running = false;
    updateButtons();
  });

  // Supervisor: ohne Verbindung alle 2 s neu verbinden
  setInterval(() => {
    if (online) return;
    if (!ws || ws.readyState === WebSocket.CLOSED || Date.now() - connectStart > 3000) {
      connect();
    }
  }, 2000);

  // Watchdog: ohne Nachricht nach 5 s gilt die Verbindung als getrennt
  setInterval(() => {
    if (online && Date.now() - lastMsg > 5000) setOnline(false);
  }, 1000);

  // Anzeige laufend aktualisieren
  function frame() {
    draw();
    if (running) $("status").textContent = status();
    requestAnimationFrame(frame);
  }

  updateButtons();
  requestAnimationFrame(frame);
  connect();
})();
