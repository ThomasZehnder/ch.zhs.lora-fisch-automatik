// Gemeinsame Helfer für Positionen und Karte: Handy-Ortung, Distanz, Richtung
window.Geo = (() => {
  const R = 6371000;  // Erdradius in m
  const rad = (d) => (d * Math.PI) / 180;

  // Positionsdaten eines Slaves aus dem Master-Zustand
  const hasPos = (s) => typeof s.lat === "number" && typeof s.lon === "number";

  // Distanz in m (Haversine)
  function distance(lat1, lon1, lat2, lon2) {
    const dLat = rad(lat2 - lat1);
    const dLon = rad(lon2 - lon1);
    const a = Math.sin(dLat / 2) ** 2 + Math.cos(rad(lat1)) * Math.cos(rad(lat2)) * Math.sin(dLon / 2) ** 2;
    return 2 * R * Math.asin(Math.min(1, Math.sqrt(a)));
  }

  // Richtung von Punkt 1 nach Punkt 2 als Himmelsrichtung (N, NO, O, …)
  function direction(lat1, lon1, lat2, lon2) {
    const y = Math.sin(rad(lon2 - lon1)) * Math.cos(rad(lat2));
    const x = Math.cos(rad(lat1)) * Math.sin(rad(lat2)) - Math.sin(rad(lat1)) * Math.cos(rad(lat2)) * Math.cos(rad(lon2 - lon1));
    const deg = ((Math.atan2(y, x) * 180) / Math.PI + 360) % 360;
    return ["N", "NO", "O", "SO", "S", "SW", "W", "NW"][Math.round(deg / 45) % 8];
  }

  function fmtDist(m) {
    if (m < 10) return m.toFixed(1) + " m";
    if (m < 1000) return Math.round(m) + " m";
    return (m / 1000).toFixed(2) + " km";
  }

  const fmtCoord = (v) => (typeof v === "number" ? v.toFixed(7) : "–");

  // Handy-Position gibt es nur in der Fischmonitor-App (window.FischApp). Im Browser
  // über HTTP sperrt der Browser die Ortung; dort zeigen die Seiten nur die Standorte.
  const inApp = () => typeof window.FischApp !== "undefined";

  // In der App die Web-Navigation durch den Zurück-Knopf ersetzen (siehe style.css).
  // geo.js wird im <head> geladen, damit die Navigation gar nicht erst aufblitzt.
  if (inApp()) document.documentElement.classList.add("in-app");

  // Zurück zur App-Hauptseite. Ältere App-Versionen ohne close(): Verlauf zurück.
  function appBack() {
    if (inApp() && typeof window.FischApp.close === "function") window.FischApp.close();
    else history.back();
  }

  // Elemente mit class="app-only" ausserhalb der App ausblenden
  function hideAppOnly() {
    if (inApp()) return;
    for (const e of document.querySelectorAll(".app-only")) e.hidden = true;
  }

  // Position aus der App jede Sekunde abfragen
  function watchApp(onFix, onError) {
    let lastTime = null;
    let lastStatus = null;
    const poll = () => {
      let fix = null;
      try {
        const json = window.FischApp.getPosition();
        if (json) fix = JSON.parse(json);
      } catch { /* noch keine Position */ }
      const status = window.FischApp.getStatus();
      if (status && status !== lastStatus) onError(status);
      lastStatus = status;
      if (fix && fix.time !== lastTime) {
        lastTime = fix.time;
        onFix({ lat: fix.lat, lon: fix.lon, acc: fix.acc, time: fix.time });
      }
    };
    poll();
    const id = setInterval(poll, 1000);
    return () => clearInterval(id);
  }

  // Handy-Position fortlaufend verfolgen (nur in der App). onFix({lat, lon, acc, time}),
  // onError(Text). Liefert eine Funktion zum Beenden, ausserhalb der App null.
  function watch(onFix, onError) {
    return inApp() ? watchApp(onFix, onError) : null;
  }

  // Koordinaten aus Text, z. B. "47.1234, 8.5678" (wie aus Google Maps kopiert)
  function parseCoords(text) {
    const m = String(text).trim().match(/^(-?\d+(?:\.\d+)?)\s*[,;\s]\s*(-?\d+(?:\.\d+)?)$/);
    if (!m) return null;
    const lat = parseFloat(m[1]);
    const lon = parseFloat(m[2]);
    if (Math.abs(lat) > 90 || Math.abs(lon) > 180) return null;
    return { lat, lon };
  }

  return { inApp, appBack, hideAppOnly, hasPos, distance, direction, fmtDist, fmtCoord, watch, parseCoords };
})();
