#pragma once
// หน้าเว็บแดชบอร์ด (เสิร์ฟจาก ESP32 โดยตรง ไม่ต้องใช้อินเทอร์เน็ต)
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="th">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>KhaiPum IoT</title>
<style>
  :root{--bg:#f3f7f2;--card:#fff;--ink:#1d2b1f;--mut:#6b7c6d;--ok:#2e7d32;--warn:#e65100;--bad:#c62828;--acc:#43a047}
  *{box-sizing:border-box}body{margin:0;font-family:system-ui,"Noto Sans Thai",sans-serif;background:var(--bg);color:var(--ink)}
  header{background:var(--acc);color:#fff;padding:14px 18px}header h1{margin:0;font-size:1.25rem}
  header small{opacity:.85}main{max-width:960px;margin:auto;padding:14px}
  h2{font-size:1rem;color:var(--mut);margin:18px 4px 8px}
  .grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px}
  .card{background:var(--card);border-radius:12px;padding:12px 14px;box-shadow:0 1px 3px #0001}
  .lbl{font-size:.8rem;color:var(--mut)}.val{font-size:1.6rem;font-weight:600;margin-top:4px}
  .unit{font-size:.85rem;color:var(--mut);font-weight:400}
  .ok{color:var(--ok)}.warn{color:var(--warn)}.bad{color:var(--bad)}
  .dev{display:flex;align-items:center;justify-content:space-between;gap:8px}
  .dot{display:inline-block;width:10px;height:10px;border-radius:50%;background:#bbb;margin-right:6px}
  .dot.on{background:var(--acc);box-shadow:0 0 6px var(--acc)}
  .seg{display:flex;border:1px solid #cfd8cf;border-radius:8px;overflow:hidden}
  .seg button{border:0;background:#fff;padding:6px 10px;cursor:pointer;font:inherit;font-size:.8rem}
  .seg button.sel{background:var(--acc);color:#fff}
  .alerts{list-style:none;padding:0;margin:0}.alerts li{background:#fff3e0;border-left:4px solid var(--warn);padding:8px 12px;border-radius:6px;margin-bottom:6px}
  .btn{background:var(--warn);color:#fff;border:0;border-radius:8px;padding:8px 12px;cursor:pointer;font:inherit}
  footer{color:var(--mut);font-size:.75rem;text-align:center;padding:16px}
</style>
</head>
<body>
<header><h1>🌱 KhaiPum IoT — บ่อเลี้ยงไข่ผำ</h1><small id="time">กำลังโหลด…</small></header>
<main>
  <h2>สภาพแวดล้อม</h2>
  <div class="grid" id="sensors"></div>

  <h2>การแจ้งเตือน</h2>
  <ul class="alerts" id="alerts"></ul>
  <div id="lock" style="display:none;margin-top:6px"><button class="btn" onclick="resetFill()">ปลดล็อกปั๊มเติมน้ำ</button></div>

  <h2>อุปกรณ์</h2>
  <div class="grid" id="devices" style="grid-template-columns:repeat(auto-fill,minmax(280px,1fr))"></div>
</main>
<footer id="foot"></footer>
<script>
const $=id=>document.getElementById(id);
function cls(v,lo,hi,margin){if(v==null)return'bad';if(v<lo||v>hi)return'bad';if(v<lo+margin||v>hi-margin)return'warn';return'ok'}
function card(label,val,unit,c){return `<div class="card"><div class="lbl">${label}</div><div class="val ${c||''}">${val==null?'--':val} <span class="unit">${unit}</span></div></div>`}
function render(d){
  const s=d.sensors,L=d.limits;
  $('time').textContent='อัปเดต '+d.time+' · WiFi '+(d.rssi||'-')+' dBm';
  $('sensors').innerHTML=
    card('อุณหภูมิน้ำ',s.waterTemp,'°C',cls(s.waterTemp,L.tMin,L.tMax,2))+
    card('pH',s.ph,'',cls(s.ph,L.phMin,L.phMax,0.2))+
    card('TDS',s.tds,'ppm',cls(s.tds,L.tdsMin,L.tdsMax,50))+
    card('EC',s.ec,'mS/cm')+
    card('อุณหภูมิอากาศ',s.airTemp,'°C')+
    card('ความชื้นอากาศ',s.humidity,'%')+
    card('ความเข้มแสง',s.lux,'lux')+
    card('ระดับน้ำ',s.waterLow?'ต่ำ':'ปกติ','',s.waterLow?'bad':'ok');
  $('alerts').innerHTML=d.alerts.length?d.alerts.map(a=>`<li>⚠️ ${a}</li>`).join(''):'<li style="background:#e8f5e9;border-color:#2e7d32">✅ ทุกอย่างปกติ</li>';
  $('lock').style.display=d.fillLockout?'block':'none';
  $('devices').innerHTML=d.actuators.map(a=>`<div class="card dev">
    <div><span class="dot ${a.state?'on':''}"></span>${a.name}</div>
    <div class="seg">${['auto','on','off'].map(m=>`<button class="${a.mode==m?'sel':''}" onclick="setMode('${a.id}','${m}')">${{auto:'อัตโนมัติ',on:'เปิด',off:'ปิด'}[m]}</button>`).join('')}</div>
  </div>`).join('');
  $('foot').textContent='uptime '+Math.floor(d.uptime/3600)+' ชม. '+Math.floor(d.uptime%3600/60)+' นาที';
}
async function load(){try{render(await (await fetch('/api/status')).json())}catch(e){$('time').textContent='เชื่อมต่อไม่ได้…'}}
async function setMode(id,m){render(await (await fetch(`/api/set?dev=${id}&mode=${m}`)).json())}
async function resetFill(){render(await (await fetch('/api/reset_fill')).json())}
load();setInterval(load,3000);
</script>
</body>
</html>
)rawliteral";
