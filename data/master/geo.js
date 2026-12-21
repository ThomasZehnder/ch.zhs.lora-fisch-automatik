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

  // In der Fischmonitor-App liefert die App die Position (window.FischApp), da die
  // Web-Ansicht über HTTP keine Ortung erlaubt.
  const inApp = () => typeof window.FischApp !== "undefined";

  // Ortung nur im sicheren Kontext (HTTPS oder localhost). Über http://fischmaster.local
  // blockieren Chrome und Safari die Position: Text mit Abhilfe, sonst null.
  function blockedReason() {
    if (inApp()) return null;
    const app = "Am einfachsten: diese Seite in der Fischmonitor-App öffnen (Knöpfe „Karte“ und „Positionen einmessen“), die App liefert die Position selbst. ";
    if (!("geolocation" in navigator)) return "Dieser Browser unterstützt keine Ortung. " + app;
    if (window.isSecureContext === false) {
      return "Der Browser gibt die Handy-Position nur über HTTPS frei, das Frontend läuft aber über HTTP. " + app +
        "Alternativ in Chrome (Android): chrome://flags öffnen, nach „Insecure origins treated as secure“ suchen, " +
        `dort ${location.origin} eintragen, auf „Enabled“ stellen und Chrome neu starten.`;
    }
    return null;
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

  // Handy-Position fortlaufend verfolgen. onFix({lat, lon, acc, time}), onError(Text).
  // Liefert eine Funktion zum Beenden, oder null, wenn Ortung nicht möglich ist.
  function watch(onFix, onError) {
    if (inApp()) return watchApp(onFix, onError);
    const blocked = blockedReason();
    if (blocked) {
      onError(blocked);
      return null;
    }
    const id = navigator.geolocation.watchPosition(
      (p) => onFix({ lat: p.coords.latitude, lon: p.coords.longitude, acc: p.coords.accuracy, time: p.timestamp }),
      (e) => {
        const text = {
          1: "Ortung verweigert. Standortfreigabe für diese Seite im Browser erlauben.",
          2: "Position nicht verfügbar (GPS ausgeschaltet?).",
          3: "Zeitüberschreitung bei der Ortung, versuche weiter …",
        }[e.code] || "Fehler bei der Ortung: " + e.message;
        onError(text);
      },
      { enableHighAccuracy: true, maximumAge: 0, timeout: 30000 }
    );
    return () => navigator.geolocation.clearWatch(id);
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

  return { inApp, hasPos, distance, direction, fmtDist, fmtCoord, blockedReason, watch, parseCoords };
})();
