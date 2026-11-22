(() => {
  const $ = (id) => document.getElementById(id);
  let ws = null;
  let formBuilt = false;  // Eingaben nur einmal aufbauen, sonst überschreibt der Zustand das Tippen

  function setConn(ok) {
    const el = $("conn");
    el.textContent = ok ? "verbunden" : "getrennt";
    el.className = "conn " + (ok ? "online" : "offline");
    $("saveBtn").disabled = !ok || !formBuilt;
  }

  function buildForm(slaves) {
    const box = $("names");
    box.replaceChildren(...slaves.map((s) => {
      const row = document.createElement("div");
      row.className = "name-row";
      const label = document.createElement("label");
      label.htmlFor = `name${s.number}`;
      label.textContent = `Slave ${s.number}`;
      const input = document.createElement("input");
      input.id = `name${s.number}`;
      input.dataset.number = s.number;
      input.maxLength = 23;
      input.placeholder = s.default_name || "";
      // Eigener Name nur vorbelegen, wenn er vom Standard abweicht
      input.value = s.name !== s.default_name ? s.name : "";
      row.append(label, input);
      return row;
    }));
    formBuilt = true;
    $("saveBtn").disabled = false;
  }

  $("form").addEventListener("submit", (ev) => {
    ev.preventDefault();
    if (!ws || ws.readyState !== WebSocket.OPEN) return;
    const names = {};
    for (const input of $("names").querySelectorAll("input")) {
      names[input.dataset.number] = input.value.trim();
    }
    ws.send(JSON.stringify({ type: "set_names", names }));
    $("saveBtn").disabled = true;
    $("saveHint").textContent = "Speichere …";
  });

  function connect() {
    ws = new WebSocket(`ws://${location.host}/ws`);
    ws.onopen = () => setConn(true);
    ws.onclose = () => {
      setConn(false);
      setTimeout(connect, 2000);
    };
    ws.onmessage = (ev) => {
      let d;
      try { d = JSON.parse(ev.data); } catch { return; }
      if (d.type === "state" && !formBuilt) buildForm(d.slaves || []);
      if (d.type === "names_saved") {
        $("saveBtn").disabled = false;
        $("saveHint").textContent = d.ok ? "Gespeichert." : "Fehler beim Speichern auf dem Master.";
      }
    };
  }

  connect();
})();
