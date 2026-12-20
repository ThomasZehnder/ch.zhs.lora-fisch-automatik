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

  // Felder je Slave: Name des Slaves, Temperatur Luft, Temperatur Wasser
  const FIELDS = [
    { kind: "name",  label: "Name",             value: "name",       def: "default_name" },
    { kind: "air",   label: "Temperatur Luft",   value: "name_air",   def: "default_name_air" },
    { kind: "water", label: "Temperatur Wasser", value: "name_water", def: "default_name_water" },
  ];

  function buildForm(slaves) {
    const box = $("names");
    box.replaceChildren(...slaves.map((s) => {
      const group = document.createElement("fieldset");
      group.className = "slave-group";
      const legend = document.createElement("legend");
      legend.textContent = `Slave ${s.number}`;
      group.append(legend);
      for (const f of FIELDS) {
        const row = document.createElement("div");
        row.className = "name-row";
        const label = document.createElement("label");
        label.htmlFor = `${f.kind}${s.number}`;
        label.textContent = f.label;
        const input = document.createElement("input");
        input.id = `${f.kind}${s.number}`;
        input.dataset.number = s.number;
        input.dataset.kind = f.kind;
        input.maxLength = 23;
        const def = s[f.def] || "";
        const cur = s[f.value] || "";
        input.placeholder = def;
        // Eigener Name nur vorbelegen, wenn er vom Standard abweicht
        input.value = cur !== def ? cur : "";
        row.append(label, input);
        group.append(row);
      }
      return group;
    }));
    formBuilt = true;
    $("saveBtn").disabled = false;
  }

  $("form").addEventListener("submit", (ev) => {
    ev.preventDefault();
    if (!ws || ws.readyState !== WebSocket.OPEN) return;
    const names = {};
    for (const input of $("names").querySelectorAll("input")) {
      const n = input.dataset.number;
      names[n] = names[n] || {};
      names[n][input.dataset.kind] = input.value.trim();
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
