(() => {
  const $ = (id) => document.getElementById(id);
  const GOOD_ACC_M = 10;  // ab dieser Genauigkeit gilt die Ortung als gut

  let ws = null;
  let phone = null;       // letzte Handy-Position {lat, lon, acc, time}
  let slaves = [];        // letzter Zustand der Slaves vom Master
  let built = false;      // Gruppen je Slave nur einmal aufbauen, sonst geht die Eingabe verloren
  const busy = new Set(); // Slave-Nummern mit laufender Speicherung

  const connected = () => ws && ws.readyState === WebSocket.OPEN;

  function setConn(ok) {
    const el = $("conn");
    el.textContent = ok ? "verbunden" : "getrennt";
    el.className = "conn " + (ok ? "online" : "offline");
    updateSlaves();
  }

  function el(tag, props = {}, ...children) {
    const e = document.createElement(tag);
    Object.assign(e, props);
    e.append(...children);
    return e;
  }

  // ---------- Handy ----------
  function updatePhone() {
    $("phoneLat").textContent = phone ? Geo.fmtCoord(phone.lat) : "–";
    $("phoneLon").textContent = phone ? Geo.fmtCoord(phone.lon) : "–";
    const acc = $("phoneAcc");
    acc.textContent = phone ? "± " + Math.round(phone.acc) + " m" : "–";
    acc.className = "phone-acc" + (phone ? (phone.acc <= GOOD_ACC_M ? " good" : " poor") : "");
  }

  Geo.watch(
    (fix) => {
      phone = fix;
      const hint = $("phoneHint");
      hint.className = "hint";
      hint.textContent = fix.acc <= GOOD_ACC_M ? "Ortung gut." : "Ortung noch ungenau, kurz warten (freie Sicht zum Himmel hilft).";
      updatePhone();
      updateSlaves();
    },
    (text) => {
      const hint = $("phoneHint");
      hint.className = "hint warn";
      hint.textContent = text;
    }
  );

  // ---------- Slaves ----------
  function send(msg) {
    if (!connected()) return false;
    busy.add(msg.number);
    ws.send(JSON.stringify(msg));
    setStatus(msg.number, "Speichere …", "");
    updateSlaves();
    return true;
  }

  function setStatus(number, text, cls) {
    const hint = $("st" + number);
    if (!hint) return;
    hint.textContent = text;
    hint.className = "hint" + (cls ? " " + cls : "");
  }

  function takePhone(s) {
    if (!phone) return;
    const acc = Math.round(phone.acc);
    let q = `Handy-Position (± ${acc} m) als Standort von „${s.name}“ speichern?`;
    if (Geo.hasPos(s)) q += `\nDer bisherige Standort liegt ${Geo.fmtDist(Geo.distance(phone.lat, phone.lon, s.lat, s.lon))} davon entfernt.`;
    if (!confirm(q)) return;
    send({ type: "set_pos", number: s.number, lat: phone.lat, lon: phone.lon });
  }

  function takeManual(s) {
    const input = $("man" + s.number);
    const c = Geo.parseCoords(input.value);
    if (!c) {
      setStatus(s.number, "Ungültige Eingabe. Format: Breite, Länge (z. B. 47.1234567, 8.1234567).", "warn");
      return;
    }
    if (send({ type: "set_pos", number: s.number, lat: c.lat, lon: c.lon })) input.value = "";
  }

  function reset(s) {
    if (!confirm(`Eingemessenen Standort von „${s.name}“ löschen? Danach gilt der Standort aus devices.json.`)) return;
    send({ type: "clear_pos", number: s.number });
  }

  function buildSlaves() {
    $("slaves").replaceChildren(...slaves.map((s) => {
      const n = s.number;
      const takeBtn = el("button", { type: "button", className: "btn-primary app-only", id: "take" + n, textContent: "Handy-Position übernehmen" });
      const resetBtn = el("button", { type: "button", className: "btn-secondary", id: "reset" + n, textContent: "Zurücksetzen" });
      const manInput = el("input", { id: "man" + n, inputMode: "decimal", placeholder: "Breite, Länge", autocomplete: "off" });
      const manBtn = el("button", { type: "button", className: "btn-secondary", id: "manBtn" + n, textContent: "Speichern" });
      // Handler holen den aktuellen Zustand, nicht den beim Aufbau
      const cur = () => slaves.find((x) => x.number === n);
      takeBtn.onclick = () => takePhone(cur());
      resetBtn.onclick = () => reset(cur());
      manBtn.onclick = () => takeManual(cur());
      manInput.onkeydown = (e) => { if (e.key === "Enter") takeManual(cur()); };

      return el("fieldset", { className: "slave-group" },
        el("legend", { id: "lg" + n }),
        el("dl", {},
          el("dt", { textContent: "Breite" }), el("dd", { id: "lat" + n }),
          el("dt", { textContent: "Länge" }), el("dd", { id: "lon" + n }),
          el("dt", { textContent: "Quelle" }), el("dd", { id: "src" + n }),
          el("dt", { className: "app-only", textContent: "Abstand zum Handy" }), el("dd", { className: "app-only", id: "dist" + n })),
        el("div", { className: "actions" }, takeBtn, resetBtn),
        el("div", { className: "manual" }, manInput, manBtn),
        el("p", { className: "hint", id: "st" + n }));
    }));
    Geo.hideAppOnly();
    built = true;
  }

  function updateSlaves() {
    if (!built) return;
    const ok = connected();
    for (const s of slaves) {
      const n = s.number;
      if (!$("lg" + n)) continue;
      $("lg" + n).textContent = `Slave ${n}: ${s.name}`;
      $("lat" + n).textContent = Geo.fmtCoord(s.lat);
      $("lon" + n).textContent = Geo.fmtCoord(s.lon);
      $("src" + n).textContent = !Geo.hasPos(s) ? "nicht gesetzt" : s.pos_saved ? "eingemessen (Master)" : "devices.json";
      $("dist" + n).textContent = phone && Geo.hasPos(s)
        ? `${Geo.fmtDist(Geo.distance(phone.lat, phone.lon, s.lat, s.lon))} ${Geo.direction(phone.lat, phone.lon, s.lat, s.lon)}`
        : "–";
      const idle = ok && !busy.has(n);
      $("take" + n).disabled = !idle || !phone;
      $("reset" + n).disabled = !idle || !s.pos_saved;
      $("manBtn" + n).disabled = !idle;
    }
    updateJson();
  }

  // Ausschnitt für shared/devices.json
  function updateJson() {
    const lines = slaves.map((s) => Geo.hasPos(s)
      ? `Slave ${s.number}:  "lat": ${s.lat.toFixed(7)}, "lon": ${s.lon.toFixed(7)}`
      : `Slave ${s.number}:  (kein Standort)`);
    $("json").textContent = lines.join("\n") || "–";
  }

  function connect() {
    ws = new WebSocket(`ws://${location.host}/ws`);
    ws.onopen = () => setConn(true);
    ws.onclose = () => {
      busy.clear();
      setConn(false);
      setTimeout(connect, 2000);
    };
    ws.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      if (d.type === "state") {
        slaves = d.slaves || [];
        if (!built) buildSlaves();
        updateSlaves();
      } else if (d.type === "pos_saved") {
        busy.delete(d.number);
        setStatus(d.number, d.ok ? "Gespeichert." : "Fehler beim Speichern auf dem Master.", d.ok ? "ok" : "warn");
        updateSlaves();
      }
    };
  }

  Geo.hideAppOnly();
  updatePhone();
  connect();
})();
