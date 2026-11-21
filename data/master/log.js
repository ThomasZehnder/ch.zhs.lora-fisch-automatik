(() => {
  const $ = (id) => document.getElementById(id);

  // Laufzeit in ms als h:mm:ss
  function uptime(ms) {
    const s = Math.floor(ms / 1000);
    const h = Math.floor(s / 3600);
    const m = Math.floor((s % 3600) / 60);
    const sec = s % 60;
    return `${h}:${String(m).padStart(2, "0")}:${String(sec).padStart(2, "0")}`;
  }

  function setConn(ok) {
    const el = $("conn");
    el.textContent = ok ? "verbunden" : "getrennt";
    el.className = "conn " + (ok ? "online" : "offline");
  }

  function render(d) {
    const list = $("log");
    const lines = (d.lines || []).slice().reverse();  // neueste oben
    if (lines.length === 0) {
      const li = document.createElement("li");
      li.textContent = "Noch keine Meldungen.";
      list.replaceChildren(li);
      return;
    }
    list.replaceChildren(...lines.map((l) => {
      const li = document.createElement("li");
      const t = document.createElement("span");
      t.className = "t";
      t.textContent = uptime(l.t);
      const s = document.createElement("span");
      s.className = "s" + (/ALARM|FEHLER/.test(l.s) ? " alarm" : "");
      s.textContent = l.s;
      li.append(t, s);
      return li;
    }));
  }

  async function poll() {
    try {
      const r = await fetch("log", { cache: "no-store" });
      if (!r.ok) throw new Error(r.status);
      render(await r.json());
      setConn(true);
    } catch {
      setConn(false);
    }
  }

  poll();
  setInterval(poll, 2000);
})();
