#pragma once

static const char HTML_PAGE[] PROGMEM = R"rawhtml(
<!DOCTYPE html>
<html lang="tr">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>Kizil Alarm</title>
<style>
*{box-sizing:border-box;margin:0;padding:0;}
body{font-family:system-ui,sans-serif;background:#0d0d14;color:#e0e0ec;min-height:100vh;padding-bottom:2rem;}
.top{text-align:center;padding:1rem .5rem .5rem;}
h1{font-size:1.2rem;font-weight:800;color:#ff7a7a;letter-spacing:.08em;}
.updated{font-size:.72rem;color:#555;margin-top:.2rem;}

.status-card{margin:.5rem .75rem;border-radius:14px;padding:1rem 1.2rem;border:1px solid #222;background:#13131e;transition:border-color .4s,background .4s;}
.status-card.calm  {background:#0f2a14;border-color:#2e6b32;}
.status-card.alarm {background:#3a0a0a;border-color:#b71c1c;animation:pulse 1s infinite;}
@keyframes pulse{0%,100%{box-shadow:0 0 0 0 rgba(244,67,54,.55);}50%{box-shadow:0 0 0 12px rgba(244,67,54,0);}}
.status-row{display:flex;align-items:center;gap:.75rem;}
.status-dot{width:18px;height:18px;border-radius:50%;flex-shrink:0;}
.status-card.calm  .status-dot{background:#4caf50;box-shadow:0 0 8px #4caf50;}
.status-card.alarm .status-dot{background:#f44336;box-shadow:0 0 12px #f44336;}
.status-text{font-size:1.1rem;font-weight:700;}
.status-sub{font-size:.78rem;color:#aaa;margin-top:.4rem;}

.section{margin:.75rem;border-radius:14px;padding:1rem;background:#13131e;border:1px solid #1e1e2e;}
.section h2{font-size:.78rem;color:#888;text-transform:uppercase;letter-spacing:.06em;margin-bottom:.6rem;}

.live{width:100%;aspect-ratio:4/3;background:#000;border-radius:10px;overflow:hidden;}
.live img{width:100%;height:100%;object-fit:cover;display:block;}

.photos{display:grid;grid-template-columns:repeat(auto-fill,minmax(90px,1fr));gap:.4rem;}
.photos a{display:block;background:#000;aspect-ratio:4/3;border-radius:6px;overflow:hidden;}
.photos img{width:100%;height:100%;object-fit:cover;display:block;}
.photos .empty{display:flex;align-items:center;justify-content:center;color:#444;font-size:.72rem;grid-column:1/-1;padding:1rem;}

.actions{display:flex;flex-direction:column;gap:.5rem;padding:0 .75rem;}
.btn{width:100%;padding:.75rem 1rem;border:none;border-radius:12px;font-size:.95rem;font-weight:600;cursor:pointer;transition:opacity .2s;}
.btn:active{opacity:.7;}
.btn-test  {background:#3a2a0f;color:#ffc107;}
.btn-clear {background:#3a0f0f;color:#ef9a9a;}

.log{font-family:Menlo,Consolas,monospace;font-size:.72rem;color:#aaa;max-height:220px;overflow-y:auto;}
.log .entry{padding:.25rem 0;border-bottom:1px solid #1e1e2e;display:flex;gap:.5rem;}
.log .entry:last-child{border-bottom:none;}
.log .ts{color:#555;flex-shrink:0;min-width:64px;}
.log .empty{color:#444;}
</style>
</head>
<body>

<div class="top">
  <h1>KIZIL ALARM</h1>
  <div class="updated" id="ts">Baglaniyor...</div>
</div>

<div class="status-card calm" id="statusCard">
  <div class="status-row">
    <div class="status-dot"></div>
    <div class="status-text" id="statusText">Sakin</div>
  </div>
  <div class="status-sub" id="statusSub">Alarm sayisi: 0</div>
</div>

<div class="section">
  <h2>Canli Goruntu</h2>
  <div class="live"><img id="live" src="/capture" alt="canli"></div>
</div>

<div class="actions">
  <button class="btn btn-test"  onclick="testAlarm()">Test Alarmi Tetikle</button>
  <button class="btn btn-clear" onclick="clearAlarms()">Alarmlari Temizle</button>
</div>

<div class="section">
  <h2>Son Alarm Fotograflari</h2>
  <div class="photos" id="photos"><div class="empty">Henuz alarm yok</div></div>
</div>

<div class="section">
  <h2>Sistem Logu</h2>
  <div class="log" id="log"><div class="entry empty">Baglaniyor...</div></div>
</div>

<script>
function fmtAgo(now, ts) {
  const diff = Math.max(0, Math.floor((now - ts) / 1000));
  if (diff < 5)    return 'simdi';
  if (diff < 60)   return diff + ' sn once';
  if (diff < 3600) return Math.floor(diff/60) + ' dk once';
  return Math.floor(diff/3600) + ' sa once';
}

async function fetchStatus() {
  try {
    const d = await fetch('/api/status').then(r => r.json());
    const card = document.getElementById('statusCard');
    const text = document.getElementById('statusText');
    const sub  = document.getElementById('statusSub');

    card.className = 'status-card ' + (d.alarm ? 'alarm' : 'calm');
    text.textContent = d.alarm ? 'ALEV ALGILANDI!' : 'Sakin';
    sub.textContent  = 'Alarm sayisi: ' + d.count +
      (d.cooldownMs > 0 ? ' · Cooldown: ' + Math.ceil(d.cooldownMs/1000) + ' sn' : '');

    const ph = document.getElementById('photos');
    if (d.photoCount > 0) {
      let html = '';
      for (let i = 0; i < d.photoCount; i++) {
        html += '<a href="/alarm/' + i + '" target="_blank">' +
                '<img src="/alarm/' + i + '?t=' + Date.now() + '"></a>';
      }
      ph.innerHTML = html;
    } else {
      ph.innerHTML = '<div class="empty">Henuz alarm yok</div>';
    }

    const log = document.getElementById('log');
    if (d.logs && d.logs.length > 0) {
      log.innerHTML = d.logs.map(e =>
        '<div class="entry"><span class="ts">' + fmtAgo(d.now, e.ts) + '</span><span>' + e.msg + '</span></div>'
      ).join('');
    } else {
      log.innerHTML = '<div class="entry empty">Henuz kayit yok</div>';
    }

    document.getElementById('ts').textContent = 'Son guncelleme: ' + new Date().toLocaleTimeString('tr-TR');
  } catch(e) {
    document.getElementById('ts').textContent = 'Baglanti hatasi';
  }
}

function refreshLive() {
  document.getElementById('live').src = '/capture?t=' + Date.now();
}

async function testAlarm() {
  try { await fetch('/api/test', {method:'POST'}); fetchStatus(); } catch(e) {}
}

async function clearAlarms() {
  if (!confirm('Tum alarmlar ve fotograflar silinecek. Devam?')) return;
  try { await fetch('/api/clear', {method:'POST'}); fetchStatus(); } catch(e) {}
}

fetchStatus();
setInterval(fetchStatus, 5000);
setInterval(refreshLive, 1500);
</script>
</body>
</html>
)rawhtml";
