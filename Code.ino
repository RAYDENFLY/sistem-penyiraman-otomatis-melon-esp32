#define SOIL_PIN 34
#define RELAY_PIN 26

#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ESPmDNS.h>

const char* ssid = "ESP32-AzisM";
const char* password = "12345678";

// mDNS / hostname (derived from SSID)
static char mdnsName[33] = {0};

static void buildMdnsNameFromSsid(const char* inSsid){
  // Allowed for hostname label: a-z 0-9 and '-'. Must start with alnum.
  // We'll lowercase and replace unsupported chars with '-'.
  size_t j = 0;
  bool started = false;
  for(size_t i = 0; inSsid && inSsid[i] && j < sizeof(mdnsName) - 1; i++){
    char c = inSsid[i];
    if(c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');

    bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    if(ok){
      mdnsName[j++] = c;
      started = true;
      continue;
    }

    // map spaces/underscore/etc to '-'
    if((c == ' ' || c == '_' || c == '-' || c == '.') && started){
      if(mdnsName[j-1] != '-') mdnsName[j++] = '-';
    }
  }

  // Trim trailing '-'
  while(j > 0 && mdnsName[j-1] == '-') j--;
  mdnsName[j] = '\0';

  if(j == 0){
    strncpy(mdnsName, "esp32", sizeof(mdnsName) - 1);
    mdnsName[sizeof(mdnsName) - 1] = '\0';
  }
}

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");

int dryThreshold = 2600;
int wetThreshold = 2000;

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="id">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width,initial-scale=1">
  <title>Monitoring Kelembaban Tanah Melon</title>
  <!-- NOTE: Google Fonts removed to keep UI reliable when ESP32 runs as SoftAP without internet access. -->
  <style>
    *,*::before,*::after{box-sizing:border-box;margin:0;padding:0}
    :root{
      --bg:#1a2416;--surface:#253020;--card:#2e3d28;--card2:#354535;
      --accent:#7ec850;--accent2:#a8d870;--muted:#8aab78;
      --text:#e8f5df;--subtext:#b0c9a0;
      --dry-color:#f07050;--wet-color:#60b8e0;
      --border:rgba(126,200,80,0.18);--shadow:0 8px 32px rgba(0,0,0,0.35);
    }
    body{
      font-family:system-ui,-apple-system,"Segoe UI",Roboto,"Noto Sans","Helvetica Neue",Arial,sans-serif;
      background:var(--bg);color:var(--text);
      min-height:100vh;display:flex;align-items:flex-start;
      justify-content:center;padding:24px 16px 48px;
    }
    body::before{
      content:'';position:fixed;inset:0;
      background-image:
        linear-gradient(rgba(126,200,80,0.03) 1px,transparent 1px),
        linear-gradient(90deg,rgba(126,200,80,0.03) 1px,transparent 1px);
      background-size:40px 40px;pointer-events:none;z-index:0;
    }
    .wrapper{position:relative;z-index:1;width:100%;max-width:1100px}

    /* HEADER */
    .header{
      text-align:center;margin-bottom:32px;padding:28px 24px 20px;
      background:var(--surface);border-radius:20px;
      border:1px solid var(--border);box-shadow:var(--shadow);
      animation:fadein 0.4s ease both;
    }
    .header-eyebrow{
      font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace;
      font-size:10px;
      letter-spacing:3px;text-transform:uppercase;
      color:var(--accent);margin-bottom:8px;opacity:0.8;
    }
    .header h1{font-size:clamp(20px,4vw,30px);font-weight:800;color:var(--text);line-height:1.2;white-space:normal}
    .header h1 span{color:var(--accent)}

    /* Force 2-line title on narrow-ish screens (e.g. ~452px) */
    @media (max-width: 520px){
      .header h1 span{display:block}
    }
    .live-badge{
      display:inline-flex;align-items:center;gap:6px;margin-top:12px;
      background:rgba(126,200,80,0.12);border:1px solid rgba(126,200,80,0.3);
      border-radius:100px;padding:4px 12px;font-size:11px;
      font-weight:600;color:var(--accent);letter-spacing:1px;
    }
    .live-dot{
      width:7px;height:7px;background:var(--accent);border-radius:50%;
      animation:pulse 1.6s infinite;
    }
    @keyframes pulse{0%,100%{opacity:1;transform:scale(1)}50%{opacity:0.4;transform:scale(0.7)}}

    /* GRID */
    .dashboard-grid{
      display:grid;gap:20px;grid-template-columns:1fr;
      grid-template-areas:"sensor" "status" "config" "conn";
    }
    @media(min-width:700px){
      .dashboard-grid{
        grid-template-columns:1fr 1fr;
        grid-template-areas:"sensor sensor" "status config" "conn conn";
      }
    }
    @media(min-width:960px){
      .dashboard-grid{
        grid-template-columns:2fr 1.2fr 1.2fr;
        grid-template-areas:"sensor status config" "sensor conn conn";
      }
    }

    /* CARD */
    .card{
      background:var(--card);border-radius:18px;border:1px solid var(--border);
      box-shadow:var(--shadow);padding:24px;position:relative;overflow:hidden;
    }
    .card::before{
      content:'';position:absolute;top:0;left:0;right:0;height:2px;
      background:linear-gradient(90deg,transparent,var(--accent),transparent);
      opacity:0.5;
    }
    .card-label{
      font-family:'Space Mono',monospace;font-size:10px;
      letter-spacing:2.5px;text-transform:uppercase;
      color:var(--muted);margin-bottom:16px;
    }

    /* SENSOR CARD */
    .card-sensor{grid-area:sensor}
    .sensor-big{
      font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace;
      font-size:clamp(64px,10vw,100px);
      font-weight:700;color:var(--accent);line-height:1;letter-spacing:-4px;
      text-shadow:0 0 40px rgba(126,200,80,0.35);
      animation:numglow 3s ease-in-out infinite;
      transition:color 0.4s;
    }
    @keyframes numglow{
      0%,100%{text-shadow:0 0 40px rgba(126,200,80,0.35)}
      50%{text-shadow:0 0 60px rgba(126,200,80,0.6)}
    }
    .sensor-unit{font-size:13px;color:var(--subtext);margin-bottom:14px;font-weight:300}
    .progress-wrap{margin-top:20px}
    .progress-labels{
      display:flex;justify-content:space-between;
      font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace;
      font-size:10px;
      color:var(--muted);margin-bottom:8px;
    }
    .progress-track{
      background:rgba(255,255,255,0.07);border-radius:100px;
      height:10px;overflow:hidden;position:relative;
    }
    .progress-fill{
      height:100%;border-radius:100px;width:0%;
      background:linear-gradient(90deg,var(--wet-color),var(--accent),var(--dry-color));
      transition:width 0.5s ease;
    }
    .progress-marker{
      position:absolute;top:0;bottom:0;width:2px;
      background:rgba(255,255,255,0.5);z-index:1;
    }
    .threshold-indicators{display:flex;gap:16px;margin-top:12px;flex-wrap:wrap}
    .t-chip{
      display:flex;align-items:center;gap:6px;font-size:11px;
      font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace;
      color:var(--subtext);
    }

    /* STATUS CARD */
    .card-status{grid-area:status}
    .status-grid{display:grid;grid-template-columns:1fr 1fr;gap:12px}
    @media(min-width:960px){.status-grid{grid-template-columns:1fr}}
    .status-item{
      background:var(--card2);border-radius:12px;
      padding:16px;border:1px solid var(--border);
    }
    .status-item-label{
      font-size:11px;color:var(--muted);font-weight:600;
      letter-spacing:0.5px;margin-bottom:8px;
    }
    .status-item-value{
      font-size:22px;font-weight:800;
      display:flex;align-items:center;gap:8px;
      transition:color 0.4s;
    }
    .status-icon{
      display:inline-flex;align-items:center;justify-content:center;
      width:28px;height:28px;border-radius:8px;flex-shrink:0;
    }

    /* CONFIG CARD */
    .card-config{grid-area:config}
    .config-list{display:flex;flex-direction:column;gap:12px}
    .config-item{
      display:flex;align-items:center;gap:12px;
      background:var(--card2);border-radius:12px;
      padding:14px 16px;border:1px solid var(--border);
    }
    .config-icon{
      width:36px;height:36px;border-radius:10px;
      display:flex;align-items:center;justify-content:center;flex-shrink:0;
    }
    .config-icon.dry{background:rgba(240,112,80,0.15)}
    .config-icon.wet{background:rgba(96,184,224,0.15)}
    .config-name{
      font-size:11px;color:var(--muted);
      font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace;
      margin-bottom:2px;
    }
    .config-val{font-size:18px;font-weight:700;font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace}
    .config-val.dry{color:var(--dry-color)}
    .config-val.wet{color:var(--wet-color)}

    /* CONNECTION CARD */
    .card-conn{grid-area:conn}
    .conn-inner{display:flex;align-items:center;gap:14px;flex-wrap:wrap}
    .conn-icon-wrap{
      width:48px;height:48px;border-radius:14px;
      background:rgba(126,200,80,0.12);border:1px solid rgba(126,200,80,0.25);
      display:flex;align-items:center;justify-content:center;flex-shrink:0;
    }
    .conn-icon-wrap.off{background:rgba(239,68,68,0.12);border-color:rgba(239,68,68,0.25)}
    .conn-label{
      font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace;
      font-size:10px;
      color:var(--muted);letter-spacing:2px;text-transform:uppercase;margin-bottom:4px;
    }
    .conn-value{font-size:16px;font-weight:700;color:var(--accent2)}
    .conn-badge{
      display:flex;align-items:center;gap:6px;
      background:rgba(126,200,80,0.1);border:1px solid rgba(126,200,80,0.2);
      border-radius:100px;padding:5px 12px;font-size:11px;font-weight:700;color:var(--accent);
    }
    .conn-badge.off{
      background:rgba(239,68,68,0.1);border-color:rgba(239,68,68,0.2);color:#ef4444;
    }
    .conn-badge.off .live-dot{background:#ef4444;animation:none}

    /* LAST UPDATE */
    .last-update{
      margin-top:10px;font-size:11px;
      font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace;
      color:var(--muted);
      display:flex;align-items:center;gap:6px;
    }

    /* FOOTER */
    .footer{
      text-align:center;margin-top:28px;font-size:12px;
      color:var(--muted);
      font-family:ui-monospace,SFMono-Regular,Menlo,Monaco,Consolas,"Liberation Mono","Courier New",monospace;
      letter-spacing:1px;opacity:0.7;
    }

    /* ANIMATIONS */
    .card,.header{animation:fadein 0.55s ease both}
    .card:nth-child(2){animation-delay:0.08s}
    .card:nth-child(3){animation-delay:0.16s}
    .card:nth-child(4){animation-delay:0.22s}
    @keyframes fadein{from{opacity:0;transform:translateY(14px)}to{opacity:1;transform:translateY(0)}}
  </style>
</head>
<body>
<div class="wrapper">

  <!-- HEADER -->
  <div class="header">
    <div class="header-eyebrow">IoT Dashboard &bull; ESP32</div>
    <h1>Monitoring Kelembaban <span>Tanah Melon</span></h1>
    <div class="live-badge">
      <span class="live-dot" id="liveDot"></span>
      <span id="liveText">Menghubungkan...</span>
    </div>
  </div>

  <!-- GRID -->
  <div class="dashboard-grid">

    <!-- SENSOR CARD -->
    <div class="card card-sensor">
      <div class="card-label">Kelembaban Tanah</div>
      <div class="sensor-big" id="soilVal">---</div>
      <div class="sensor-unit">Analog Value &nbsp;(0 &ndash; 3000)</div>

      <div class="progress-wrap">
        <div class="progress-labels">
          <span>Basah</span>
          <span>Lembab</span>
          <span>Kering</span>
        </div>
        <div class="progress-track">
          <!-- wetThreshold 2000/3000 = 66.7% -->
          <div class="progress-marker" style="left:66.7%"></div>
          <!-- dryThreshold 2600/3000 = 86.7% -->
          <div class="progress-marker" style="left:86.7%"></div>
          <div class="progress-fill" id="gFill"></div>
        </div>
        <div class="threshold-indicators">
          <div class="t-chip">
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none">
              <path d="M12 2C12 2 5 10.5 5 15a7 7 0 0 0 14 0c0-4.5-7-13-7-13z" fill="var(--wet-color)"/>
            </svg>
            wet = 2000
          </div>
          <div class="t-chip">
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none">
              <path d="M12 2c0 0 4 4.5 4 8a4 4 0 0 1-8 0c0-1.5.7-3 1.5-4C9.5 7.5 8 10 8 12a4 4 0 0 0 8 0c0-4-4-10-4-10z" fill="var(--dry-color)"/>
            </svg>
            dry = 2600
          </div>
        </div>
      </div>

      <div class="last-update">
        <svg width="12" height="12" viewBox="0 0 24 24" fill="none">
          <circle cx="12" cy="12" r="10" stroke="var(--muted)" stroke-width="2"/>
          <polyline points="12 6 12 12 16 14" stroke="var(--muted)" stroke-width="2" stroke-linecap="round"/>
        </svg>
        Update: <span id="lastUp">-</span>
      </div>
    </div>

    <!-- STATUS CARD -->
    <div class="card card-status">
      <div class="card-label">Status</div>
      <div class="status-grid">
        <div class="status-item">
          <div class="status-item-label">Status Tanah</div>
          <div class="status-item-value" id="statusVal" style="color:var(--muted)">
            <span class="status-icon" id="statusIcon" style="background:rgba(255,255,255,0.05)">
              <svg id="statusSvg" width="16" height="16" viewBox="0 0 24 24" fill="none">
                <circle cx="12" cy="12" r="5" fill="var(--muted)"/>
              </svg>
            </span>
            <span id="statusText">Menunggu...</span>
          </div>
        </div>
        <div class="status-item">
          <div class="status-item-label">Pompa Air</div>
          <div class="status-item-value" id="pumpVal" style="color:var(--muted)">
            <span class="status-icon" id="pumpIcon" style="background:rgba(255,255,255,0.05)">
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none">
                <path id="pumpSvgPath" d="M13 2L4.09 12.57A1 1 0 0 0 5 14h6l-2 8 8.91-10.57A1 1 0 0 0 17 10h-6l2-8z" fill="var(--muted)"/>
              </svg>
            </span>
            <span id="pumpText">-</span>
          </div>
        </div>
      </div>
    </div>

    <!-- CONFIG CARD -->
    <div class="card card-config">
      <div class="card-label">Konfigurasi</div>
      <div class="config-list">
        <div class="config-item">
          <div class="config-icon dry">
            <svg width="20" height="20" viewBox="0 0 24 24" fill="none">
              <path d="M12 2c0 0 5 5.5 5 10a5 5 0 0 1-10 0c0-2 1-4 2-5-.5 2 .5 4 1.5 4.5C10 9.5 9 7 12 2z" fill="var(--dry-color)"/>
              <path d="M12 17a2 2 0 0 1-2-2" stroke="var(--dry-color)" stroke-width="1.5" stroke-linecap="round"/>
            </svg>
          </div>
          <div>
            <div class="config-name">dryThreshold</div>
            <div class="config-val dry">2600</div>
          </div>
        </div>
        <div class="config-item">
          <div class="config-icon wet">
            <svg width="20" height="20" viewBox="0 0 24 24" fill="none">
              <path d="M12 2C12 2 5 10.5 5 15a7 7 0 0 0 14 0c0-4.5-7-13-7-13z" fill="var(--wet-color)"/>
            </svg>
          </div>
          <div>
            <div class="config-name">wetThreshold</div>
            <div class="config-val wet">2000</div>
          </div>
        </div>
      </div>
    </div>

    <!-- CONNECTION CARD -->
    <div class="card card-conn">
      <div class="card-label">Koneksi</div>
      <div class="conn-inner">
        <div class="conn-icon-wrap" id="connIconWrap">
          <svg width="24" height="24" viewBox="0 0 24 24" fill="none">
            <path d="M5 12.55a11 11 0 0 1 14.08 0" stroke="var(--accent)" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
            <path d="M1.42 9a16 16 0 0 1 21.16 0" stroke="var(--accent)" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" opacity="0.5"/>
            <path d="M8.53 16.11a6 6 0 0 1 6.95 0" stroke="var(--accent)" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
            <circle cx="12" cy="20" r="1" fill="var(--accent)"/>
          </svg>
        </div>
        <div>
          <div class="conn-label">Terhubung ke</div>
          <div class="conn-value">ESP32-IOT</div>
        </div>
        <div class="conn-badge" id="connBadge">
          <span class="live-dot" id="connDot"></span>
          <span id="connText">Menghubungkan...</span>
        </div>
      </div>
    </div>

  </div><!-- /grid -->

  <div class="footer">&copy; 2026 &mdash; Azis Maulana Suhada</div>
</div>

<script>
  var el = {
    soil: document.getElementById('soilVal'),
    fill: document.getElementById('gFill'),
    statusVal: document.getElementById('statusVal'),
    statusText: document.getElementById('statusText'),
    statusIcon: document.getElementById('statusIcon'),
    statusSvg: document.getElementById('statusSvg'),
    pumpVal: document.getElementById('pumpVal'),
    pumpText: document.getElementById('pumpText'),
    pumpIcon: document.getElementById('pumpIcon'),
    pumpSvgPath: document.getElementById('pumpSvgPath'),
    lastUp: document.getElementById('lastUp'),
    liveDot: document.getElementById('liveDot'),
    liveText: document.getElementById('liveText'),
    connDot: document.getElementById('connDot'),
    connText: document.getElementById('connText'),
    connBadge: document.getElementById('connBadge'),
    connIconWrap: document.getElementById('connIconWrap')
  };

  function pad(n){return n<10?'0'+n:n}

  function updTime(){
    var d = new Date();
    el.lastUp.textContent = pad(d.getHours())+':'+pad(d.getMinutes())+':'+pad(d.getSeconds());
  }

  // SVG templates
  var SVG_SUN = '<circle cx="12" cy="12" r="5" fill="CCC"/><line x1="12" y1="2" x2="12" y2="5" stroke="CCC" stroke-width="2" stroke-linecap="round"/><line x1="12" y1="19" x2="12" y2="22" stroke="CCC" stroke-width="2" stroke-linecap="round"/><line x1="2" y1="12" x2="5" y2="12" stroke="CCC" stroke-width="2" stroke-linecap="round"/><line x1="19" y1="12" x2="22" y2="12" stroke="CCC" stroke-width="2" stroke-linecap="round"/><line x1="4.93" y1="4.93" x2="7.05" y2="7.05" stroke="CCC" stroke-width="2" stroke-linecap="round"/><line x1="16.95" y1="16.95" x2="19.07" y2="19.07" stroke="CCC" stroke-width="2" stroke-linecap="round"/><line x1="4.93" y1="19.07" x2="7.05" y2="16.95" stroke="CCC" stroke-width="2" stroke-linecap="round"/><line x1="16.95" y1="7.05" x2="19.07" y2="4.93" stroke="CCC" stroke-width="2" stroke-linecap="round"/>';
  var SVG_DROP = '<path d="M12 2C12 2 5 10.5 5 15a7 7 0 0 0 14 0c0-4.5-7-13-7-13z" fill="CCC"/>';
  var SVG_CLOUD = '<path d="M18 10h-1.26A8 8 0 1 0 9 20h9a5 5 0 0 0 0-10z" fill="CCC"/>';

  function setSvg(el, template, color){
    el.innerHTML = template.replace(/CCC/g, color);
  }

  function updUI(data){
    var v = data.soil, s = data.status;
    var pct = Math.min(100, Math.max(0, (v/3000)*100));

    el.soil.textContent = v;
    el.fill.style.width = pct + '%';

    var isKering = s.indexOf('KERING') !== -1;
    var isBasah  = s.indexOf('BASAH')  !== -1;
    var pOn      = s.indexOf('Pompa ON') !== -1;

    // Status tanah
    if(isKering){
      el.statusVal.style.color = 'var(--dry-color)';
      el.statusIcon.style.background = 'rgba(240,112,80,0.15)';
      setSvg(el.statusSvg, SVG_SUN, 'var(--dry-color)');
      el.statusText.textContent = 'KERING';
      el.soil.style.color = 'var(--dry-color)';
    } else if(isBasah){
      el.statusVal.style.color = 'var(--wet-color)';
      el.statusIcon.style.background = 'rgba(96,184,224,0.15)';
      setSvg(el.statusSvg, SVG_DROP, 'var(--wet-color)');
      el.statusText.textContent = 'BASAH';
      el.soil.style.color = 'var(--wet-color)';
    } else {
      el.statusVal.style.color = '#eab308';
      el.statusIcon.style.background = 'rgba(234,179,8,0.15)';
      setSvg(el.statusSvg, SVG_CLOUD, '#eab308');
      el.statusText.textContent = 'LEMBAB';
      el.soil.style.color = '#eab308';
    }

    // Pompa air
    if(pOn){
      el.pumpVal.style.color = 'var(--accent)';
      el.pumpIcon.style.background = 'rgba(126,200,80,0.15)';
      el.pumpSvgPath.setAttribute('fill','var(--accent)');
      el.pumpText.textContent = 'Aktif';
    } else {
      el.pumpVal.style.color = 'var(--muted)';
      el.pumpIcon.style.background = 'rgba(255,255,255,0.05)';
      el.pumpSvgPath.setAttribute('fill','var(--muted)');
      el.pumpText.textContent = 'Mati';
    }

    updTime();
  }

  function setConnected(ok){
    if(ok){
      el.liveDot.style.background = 'var(--accent)';
      el.liveText.textContent = 'LIVE';
      el.connDot.style.background = 'var(--accent)';
      el.connDot.style.animation = 'pulse 1.6s infinite';
      el.connText.textContent = 'Terhubung';
      el.connBadge.className = 'conn-badge';
      el.connIconWrap.className = 'conn-icon-wrap';
    } else {
      el.liveDot.style.background = '#ef4444';
      el.liveDot.style.animation = 'none';
      el.liveText.textContent = 'Terputus';
      el.connDot.style.background = '#ef4444';
      el.connDot.style.animation = 'none';
      el.connText.textContent = 'Terputus — menyambung ulang...';
      el.connBadge.className = 'conn-badge off';
      el.connIconWrap.className = 'conn-icon-wrap off';
    }
  }

  function wsConnect(){
    // More robust WS URL building for ESP32 SoftAP / odd host cases
    var scheme = (location.protocol === 'https:') ? 'wss://' : 'ws://';
    var host = location.host;
    if(!host){
      // Fallback (common ESP32 SoftAP default)
      host = '192.168.4.1';
    }

    var socket = new WebSocket(scheme + host + '/ws');

    socket.onopen  = function(){
      console.log('WS open:', scheme + host + '/ws');
      setConnected(true);
    };
    socket.onclose = function(e){
      console.log('WS close:', e && e.code, e && e.reason);
      setConnected(false);
      setTimeout(wsConnect,3000);
    };
    socket.onerror = function(e){
      console.log('WS error:', e);
      socket.close();
    };
    socket.onmessage = function(e){
      try{ updUI(JSON.parse(e.data)) }catch(x){ console.log('WS bad JSON:', x, e && e.data) }
    };
  }

  wsConnect();
</script>
</body>
</html>
)rawliteral";

void notifyClients(int soilValue, String status) {
  String json = "{";
  json += "\"soil\":" + String(soilValue) + ",";
  json += "\"status\":\"" + status + "\"";
  json += "}";

  ws.textAll(json);
}

void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);

  WiFi.softAP(ssid, password);

  // mDNS name derived from SSID (for: http://<name>.local)
  buildMdnsNameFromSsid(ssid);
  if (MDNS.begin(mdnsName)) {
    MDNS.addService("http", "tcp", 80);
    Serial.print("mDNS: http://");
    Serial.print(mdnsName);
    Serial.println(".local");
  } else {
    Serial.println("mDNS start failed");
  }

  ws.onEvent([](AsyncWebSocket *server, AsyncWebSocketClient *client,
                AwsEventType type, void *arg, uint8_t *data, size_t len) {
    if (type == WS_EVT_CONNECT) {
      Serial.println("Client connected");
    }
  });

  server.addHandler(&ws);

  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
  // Sync UI label with SSID and show .local hostname hint
  String html(index_html);
  html.replace("ESP32-IOT", ssid);
  html.replace("IoT Dashboard • ESP32", String("IoT Dashboard • ") + ssid);
  request->send(200, "text/html", html);
  });

  server.begin();
}

void loop() {
  ws.cleanupClients(); // penting!

  int soilValue = analogRead(SOIL_PIN);
  String status;

  if (soilValue > dryThreshold) {
    digitalWrite(RELAY_PIN, HIGH);
    status = "KERING - Pompa ON";
  } 
  else if (soilValue < wetThreshold) {
    digitalWrite(RELAY_PIN, LOW);
    status = "BASAH - Pompa OFF";
  } 
  else {
    status = "LEMBAB";
  }

  Serial.println(status);

  notifyClients(soilValue, status);

  delay(1000);
}
