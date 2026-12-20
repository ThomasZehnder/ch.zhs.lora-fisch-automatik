(() => {
  const $ = (id) => document.getElementById(id);
  const fmt = (v) => (typeof v === "number" ? `${v.toFixed(1)} °C` : "–");
  const TITLES = { air: "Eingang Luft", water: "Eingang Wasser" };
  let ws = null;
  let pollTimer = null;
  let formBuilt = false;  // Formular nur einmal aufbauen, sonst überschreibt die Abfrage das Tippen
  let last = null;        // letzte Antwort {inputs, bus}

  function setConn(ok) {
    const el = $("conn");
    el.textContent = ok ? "verbunden" : "getrennt";
    el.className = "conn " + (ok ? "online" : "offline");
    $("saveBtn").disabled = !ok || !formBuilt;
  }

  function send(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(obj));
  }

  function inputName(i) {
    const inp = last && last.inputs[i];
    if (!inp) return `Eingang ${i + 1}`;
    return inp.name || inp.default_name;
  }

  function renderBus(d) {
    const box = $("bus");
    if (!d.bus.length) {
      box.innerHTML = '<p class="hint warn">Kein DS18B20 gefunden. Verdrahtung und Pull-Up (4.7 kΩ) an GPIO 16 prüfen.</p>';
      return;
    }
    box.replaceChildren(...d.bus.map((s) => {
      const item = document.createElement("div");
      item.className = "bus-item";
      const code = document.createElement("code");
      code.textContent = s.ds;
      const val = document.createElement("span");
      val.className = "val";
      val.textContent = fmt(s.value);
      const use = document.createElement("span");
      use.className = "use";
      use.textContent = s.input >= 0 ? `zugeordnet: ${inputName(s.input)}` : "nicht zugeordnet";
      item.append(code, val, use);
      return item;
    }));
  }

  // Auswahlliste: Standard, Busreihenfolge, gefundene Sensoren, ggf. gespeicherte Adresse ohne Sensor
  function buildSelect(inp, bus) {
    const sel = document.createElement("select");
    const add = (value, text) => {
      const o = document.createElement("option");
      o.value = value;
      o.textContent = text;
      sel.append(o);
    };
    add("default", inp.default_ds ? `Standard (devices.json: ${inp.default_ds})` : "Standard (devices.json: Busreihenfolge)");
    add("auto", "Busreihenfolge");
    const seen = new Set();
    for (const s of bus) {
      seen.add(s.ds);
      add(s.ds, `${s.ds} (${fmt(s.value)})`);
    }
    if (inp.ds !== "default" && inp.ds !== "auto" && !seen.has(inp.ds)) {
      add(inp.ds, `${inp.ds} (nicht gefunden)`);
    }
    sel.value = inp.ds;
    return sel;
  }

  function buildForm(d) {
    $("inputs").replaceChildren(...d.inputs.map((inp, i) => {
      const row = document.createElement("div");
      row.className = "input-row";
      const h = document.createElement("h3");
      h.textContent = TITLES[inp.key] || `Eingang ${i + 1}`;

      const nameLabel = document.createElement("label");
      nameLabel.htmlFor = `name${i}`;
      nameLabel.textContent = "Name";
      const name = document.createElement("input");
      name.id = `name${i}`;
      name.maxLength = 23;
      name.placeholder = inp.default_name;
      name.value = inp.name;

      const dsLabel = document.createElement("label");
      dsLabel.htmlFor = `ds${i}`;
      dsLabel.textContent = "Sensor";
      const sel = buildSelect(inp, d.bus);
      sel.id = `ds${i}`;

      const active = document.createElement("p");
      active.className = "hint";
      active.id = `active${i}`;

      row.append(h, nameLabel, name, dsLabel, sel, active);
      return row;
    }));
    formBuilt = true;
    $("saveBtn").disabled = !(ws && ws.readyState === WebSocket.OPEN);
  }

  // Wirksame Zuordnung unter jedem Eingang (wird bei jeder Abfrage nachgeführt)
  function renderActive(d) {
    d.inputs.forEach((inp, i) => {
      const el = $(`active${i}`);
      if (!el) return;
      const s = d.bus.find((b) => b.ds === inp.active_ds);
      el.textContent = inp.active_ds
        ? `Aktiv: ${inp.active_ds}, ${fmt(s ? s.value : null)}`
        : "Aktiv: kein Sensor";
      el.className = "hint" + (inp.active_ds ? "" : " warn");
    });
  }

  // Neue Sensoren in die Auswahllisten aufnehmen, ohne die Auswahl zu ändern
  function refreshSelects(d) {
    d.inputs.forEach((inp, i) => {
      const old = $(`ds${i}`);
      if (!old) return;
      const sel = buildSelect(inp, d.bus);
      sel.id = old.id;
      sel.value = [...sel.options].some((o) => o.value === old.value) ? old.value : inp.ds;
      old.replaceWith(sel);
    });
  }

  function onTemps(d) {
    last = d;
    if (!formBuilt) buildForm(d);
    else if (!document.activeElement || document.activeElement.tagName !== "SELECT") refreshSelects(d);
    renderBus(d);
    renderActive(d);
  }

  $("form").addEventListener("submit", (ev) => {
    ev.preventDefault();
    if (!last) return;
    const inputs = last.inputs.map((_, i) => ({
      name: $(`name${i}`).value.trim(),
      ds: $(`ds${i}`).value,
    }));
    send({ type: "temps_set", inputs });
    $("saveBtn").disabled = true;
    $("saveHint").textContent = "Speichere …";
    $("saveHint").className = "hint";
  });

  function connect() {
    ws = new WebSocket(`ws://${location.host}/ws`);
    ws.onopen = () => {
      setConn(true);
      send({ type: "temps_get" });
      clearInterval(pollTimer);
      // Abfragen zählen auf dem Slave nicht als Bedienung: die Seite hält ihn nicht wach
      pollTimer = setInterval(() => send({ type: "temps_get" }), 2000);
    };
    ws.onclose = () => {
      setConn(false);
      clearInterval(pollTimer);
      setTimeout(connect, 2000);
    };
    ws.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      if (d.type === "temps") onTemps(d);
      if (d.type === "temps_saved") {
        $("saveBtn").disabled = false;
        $("saveHint").textContent = d.ok ? "Gespeichert." : "Fehler: ungültige Eingabe oder Speichern auf dem Slave fehlgeschlagen.";
        $("saveHint").className = "hint " + (d.ok ? "ok" : "warn");
      }
    };
  }

  connect();
})();
