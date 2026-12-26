(() => {
  const $ = (id) => document.getElementById(id);
  const LAYER_KEY = "fischKarteLayer";  // gewählte Grundkarte (localStorage)
  const fmtT = (v) => (typeof v === "number" ? v.toFixed(1) + " °C" : "–");
  const fmtAge = (s) => (s < 60 ? s + " s" : Math.floor(s / 60) + " min");

  let ws = null;
  let slaves = [];
  // Handy-Position: in der App die eigene, im Browser die vom App-Handy an den Master gemeldete
  let phone = null;        // {lat, lon, acc, time} bzw. {lat, lon, acc, age_s}
  let follow = false;      // Karte folgt dem Handy
  let initialView = false; // Ausschnitt einmal automatisch gesetzt

  function setConn(ok) {
    const el = $("conn");
    el.textContent = ok ? "verbunden" : "getrennt";
    el.className = "conn " + (ok ? "online" : "offline");
  }

  // Zustand eines Slaves: ok (online), warn (Alarm offen), "" (offline oder nie gesehen)
  function status(s) {
    if (s.tilt_open || s.offline_open) return { cls: "warn", text: s.tilt_open ? "Alarm Neigung" : "Alarm offline" };
    if (s.online) return { cls: "ok", text: "online" };
    return { cls: "", text: s.seen ? "offline" : "noch nicht gesehen" };
  }

  function cssVar(name) {
    return getComputedStyle(document.documentElement).getPropertyValue(name).trim();
  }
  const colorFor = (cls) => cssVar(cls === "ok" ? "--ok" : cls === "warn" ? "--warn" : "--muted");

  // ---------- Karte (nur wenn Leaflet geladen werden konnte) ----------
  const hasMap = typeof window.L !== "undefined";
  let map = null;
  const markers = new Map();  // Slave-Nummer -> circleMarker
  let phoneDot = null;
  let phoneAcc = null;

  if (hasMap) {
    map = L.map("map", { zoomControl: true });
    const layers = {
      "Luftbild": L.tileLayer("https://wmts.geo.admin.ch/1.0.0/ch.swisstopo.swissimage/default/current/3857/{z}/{x}/{y}.jpeg", {
        maxZoom: 21, maxNativeZoom: 20, attribution: "© swisstopo",
      }),
      "Karte": L.tileLayer("https://tile.openstreetmap.org/{z}/{x}/{y}.png", {
        maxZoom: 21, maxNativeZoom: 19, attribution: "© OpenStreetMap",
      }),
    };
    const saved = localStorage.getItem(LAYER_KEY);
    (layers[saved] || layers["Luftbild"]).addTo(map);
    L.control.layers(layers, null, { collapsed: true }).addTo(map);
    L.control.scale({ imperial: false }).addTo(map);
    map.on("baselayerchange", (e) => localStorage.setItem(LAYER_KEY, e.name));
    map.on("dragstart", () => setFollow(false));  // Verschieben von Hand beendet das Folgen
    map.setView([46.8, 8.2], 8);  // Schweiz, bis Positionen bekannt sind
    // Eigene Ebenen fürs Handy, unabhängig von der Reihenfolge des Hinzufügens:
    // Genauigkeitskreis unter den Slaves (Leaflet overlayPane = 400), Punkt darüber
    map.createPane("phoneAcc").style.zIndex = 390;
    map.createPane("phoneDot").style.zIndex = 450;
  } else {
    $("map").hidden = true;
    const hint = $("mapHint");
    hint.hidden = false;
    hint.textContent = "Karte nicht verfügbar: Kartenbibliothek konnte nicht geladen werden (Handy ohne Internet?). Abstände unten funktionieren trotzdem.";
  }

  function popupHtml(s) {
    const st = status(s);
    const box = document.createElement("div");
    const add = (tag, text) => { const e = document.createElement(tag); e.textContent = text; box.append(e); return e; };
    add("strong", `Slave ${s.number}: ${s.name}`);
    add("div", st.text);
    add("div", `${s.name_air}: ${fmtT(s.temp_air)}`);
    add("div", `${s.name_water}: ${fmtT(s.temp_water)}`);
    if (phone) add("div", "Abstand: " + Geo.fmtDist(Geo.distance(phone.lat, phone.lon, s.lat, s.lon)));
    return box;
  }

  function updateMarkers() {
    if (!hasMap) return;
    const seen = new Set();
    for (const s of slaves) {
      if (!Geo.hasPos(s)) continue;
      seen.add(s.number);
      const color = colorFor(status(s).cls);
      let m = markers.get(s.number);
      if (!m) {
        m = L.circleMarker([s.lat, s.lon], { radius: 11, weight: 3, color: "#fff", fillOpacity: 1 })
          .bindTooltip(String(s.number), { permanent: true, direction: "center", className: "slave-tip" })
          .bindPopup("");
        m.addTo(map);
        markers.set(s.number, m);
      }
      m.setLatLng([s.lat, s.lon]);
      m.setStyle({ fillColor: color });
      // Popup nur bei geändertem Inhalt neu füllen, sonst springt es beim Lesen
      const content = popupHtml(s);
      if (content.textContent !== m.popupText) {
        m.popupText = content.textContent;
        m.setPopupContent(content);
      }
    }
    for (const [n, m] of markers) {
      if (!seen.has(n)) { m.remove(); markers.delete(n); }
    }
  }

  function updatePhoneMarker() {
    if (!hasMap) return;
    if (!phone) {
      // Position veraltet (App sendet nicht mehr): Punkt entfernen
      if (phoneDot) { phoneDot.remove(); phoneAcc.remove(); phoneDot = phoneAcc = null; }
      return;
    }
    const ll = [phone.lat, phone.lon];
    const blue = "#1a73e8";
    if (!phoneDot) {
      phoneAcc = L.circle(ll, { pane: "phoneAcc", radius: phone.acc, color: blue, weight: 1, fillOpacity: 0.12, interactive: false }).addTo(map);
      phoneDot = L.circleMarker(ll, { pane: "phoneDot", radius: 7, color: "#fff", weight: 2, fillColor: blue, fillOpacity: 1 })
        .bindTooltip(Geo.inApp() ? "Handy" : "App-Handy", { direction: "top" }).addTo(map);
    }
    phoneAcc.setLatLng(ll).setRadius(phone.acc);
    phoneDot.setLatLng(ll);
    if (follow) map.panTo(ll);
  }

  // Ausschnitt auf alle Slaves (und das Handy)
  function fitAll() {
    if (!hasMap) return false;
    const pts = slaves.filter(Geo.hasPos).map((s) => [s.lat, s.lon]);
    if (phone) pts.push([phone.lat, phone.lon]);
    if (pts.length === 0) return false;
    if (pts.length === 1) map.setView(pts[0], 18);
    else map.fitBounds(pts, { padding: [40, 40], maxZoom: 19 });
    return true;
  }

  function setFollow(on) {
    follow = on;
    $("followBtn").classList.toggle("active", on);
    if (on && phone && hasMap) map.setView([phone.lat, phone.lon], Math.max(map.getZoom(), 18));
  }

  $("fitBtn").onclick = () => { setFollow(false); fitAll(); };
  $("followBtn").onclick = () => setFollow(!follow);
  $("followBtn").disabled = !hasMap;
  $("fitBtn").disabled = !hasMap;

  // ---------- Liste mit Abständen ----------
  function updateList() {
    $("list").replaceChildren(...slaves.map((s) => {
      const st = status(s);
      const li = document.createElement("li");
      const dot = document.createElement("span");
      dot.className = "dot " + st.cls;
      // Name und Zustand, darunter die beiden Temperaturen
      const main = document.createElement("span");
      const name = document.createElement("span");
      name.className = "name";
      name.textContent = `${s.number}: ${s.name} (${st.text})`;
      const temps = document.createElement("span");
      temps.className = "temps";
      temps.textContent = `${s.name_air || "Luft"} ${fmtT(s.temp_air)} · ${s.name_water || "Wasser"} ${fmtT(s.temp_water)}`;
      main.append(name, temps);
      const dist = document.createElement("span");
      dist.className = "dist";
      if (!Geo.hasPos(s)) dist.textContent = "kein Standort";
      else if (!phone) dist.textContent = "–";
      else dist.textContent = `${Geo.fmtDist(Geo.distance(phone.lat, phone.lon, s.lat, s.lon))} ${Geo.direction(phone.lat, phone.lon, s.lat, s.lon)}`;
      if (Geo.hasPos(s) && hasMap) {
        li.style.cursor = "pointer";
        li.onclick = () => { setFollow(false); map.setView([s.lat, s.lon], 19); markers.get(s.number)?.openPopup(); };
      }
      li.append(dot, main, dist);
      return li;
    }));
  }

  function refresh() {
    updateMarkers();
    updatePhoneMarker();
    updateList();
    // Startausschnitt, sobald Slave-Standorte bekannt sind; bis dahin auf das Handy
    if (!initialView && hasMap) {
      if (slaves.some(Geo.hasPos)) initialView = fitAll();
      else if (phone && !follow) map.setView([phone.lat, phone.lon], 18);
    }
  }

  // ---------- Handy ----------
  Geo.watch(
    (fix) => {
      phone = fix;
      $("phoneInfo").textContent = `Handy ± ${Math.round(fix.acc)} m`;
      $("phoneHint").textContent = "";
      refresh();
    },
    (text) => {
      const hint = $("phoneHint");
      hint.className = "hint warn";
      hint.textContent = text;
    }
  );

  // ---------- Master ----------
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
      if (d.type !== "state") return;
      slaves = d.slaves || [];
      // Im Browser: Position des App-Handys vom Master
      if (!Geo.inApp()) {
        phone = d.phone && typeof d.phone.lat === "number" ? d.phone : null;
        $("phoneInfo").textContent = phone
          ? `App-Handy ± ${phone.acc} m, vor ${fmtAge(phone.age_s)}`
          : "Keine Position von der Fischmonitor-App";
        if (!phone && follow) setFollow(false);
      }
      refresh();
    };
  }

  Geo.hideAppOnly();
  connect();
})();
