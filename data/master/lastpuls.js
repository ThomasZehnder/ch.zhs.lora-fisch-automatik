(() => {
  const $ = (id) => document.getElementById(id);
  const DURATION = { min: 10, max: 5000 };
  const INTERVAL = { min: 1000, max: 60000 };
  let ws = null;
  let pollTimer = null;
  let fillForm = true;  // Felder nur beim Verbinden und nach dem Speichern füllen, sonst überschreibt die Abfrage das Tippen

  function setEnabled(ok) {
    for (const id of ["duration", "interval", "saveBtn", "resetBtn"]) $(id).disabled = !ok;
  }

  function setConn(ok) {
    const el = $("conn");
    el.textContent = ok ? "verbunden" : "getrennt";
    el.className = "conn " + (ok ? "online" : "offline");
    if (!ok) {
      setEnabled(false);
      $("outState").textContent = "Ausgang: –";
      $("outState").classList.remove("on");
    }
  }

  function setHint(text, cls) {
    $("saveHint").textContent = text;
    $("saveHint").className = "hint " + (cls || "");
  }

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(obj));
  }

  function onLoad(d) {
    $("outState").textContent = d.out ? "Ausgang: EIN" : "Ausgang: AUS";
    $("outState").classList.toggle("on", d.out);
    if (fillForm) {
      fillForm = false;
      $("duration").value = d.duration_ms;
      $("interval").value = d.interval_ms;
      setEnabled(true);
    }
  }

  const inRange = (v, r) => Number.isInteger(v) && v >= r.min && v <= r.max;

  $("form").addEventListener("submit", (ev) => {
    ev.preventDefault();
    const duration = Number($("duration").value);
    const interval = Number($("interval").value);
    if (!inRange(duration, DURATION)) {
      setHint(`Lastpuls-Dauer muss zwischen ${DURATION.min} und ${DURATION.max} ms liegen.`, "warn");
      return;
    }
    if (!inRange(interval, INTERVAL)) {
      setHint(`Lastpuls-Intervall muss zwischen ${INTERVAL.min} und ${INTERVAL.max} ms liegen.`, "warn");
      return;
    }
    if (duration > interval / 2) {
      setHint("Lastpuls-Dauer darf höchstens das halbe Lastpuls-Intervall betragen.", "warn");
      return;
    }
    setEnabled(false);
    setHint("Speichere …");
    send({ type: "set_load", duration_ms: duration, interval_ms: interval });
  });

  // Werkseinstellung: Bestätigung im HTML-Dialog
  const dialog = $("resetDialog");
  $("resetBtn").addEventListener("click", () => dialog.showModal());
  $("resetCancel").addEventListener("click", () => dialog.close());
  $("resetConfirm").addEventListener("click", () => {
    dialog.close();
    setEnabled(false);
    setHint("Setze zurück …");
    send({ type: "reset_load" });
  });
  // Klick auf den abgedunkelten Hintergrund schliesst den Dialog
  dialog.addEventListener("click", (ev) => {
    if (ev.target === dialog) dialog.close();
  });

  function connect() {
    ws = new WebSocket(`ws://${location.host}/ws`);
    ws.onopen = () => {
      setConn(true);
      fillForm = true;
      send({ type: "get_load" });
      clearInterval(pollTimer);
      pollTimer = setInterval(() => send({ type: "get_load" }), 1000);
    };
    ws.onclose = () => {
      setConn(false);
      clearInterval(pollTimer);
      setTimeout(connect, 2000);
    };
    ws.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      if (d.type === "load") onLoad(d);
      if (d.type === "load_saved") {
        // Danach folgt der Zustand mit den wirksamen Werten
        fillForm = true;
        setHint(d.ok ? "Gespeichert." : "Fehler: ungültige Eingabe oder Speichern auf dem Master fehlgeschlagen.", d.ok ? "ok" : "warn");
      }
    };
  }

  connect();
})();
