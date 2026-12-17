#include "web_ui.h"

#include <Arduino.h>

static const char kHtml[] PROGMEM = R"HTML(<!doctype html>
<html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Kam32 Settings</title>
<style>
*{box-sizing:border-box}
body{font-family:system-ui,-apple-system,sans-serif;margin:0;background:#111;color:#eee}
header{padding:14px 16px;background:#1b1b1b;border-bottom:1px solid #333}
h1{font-size:18px;margin:0}
nav{display:flex;gap:6px;padding:10px 12px;background:#151515;border-bottom:1px solid #333;flex-wrap:wrap}
nav button{background:#262626;color:#ddd;border:1px solid #3a3a3a;padding:8px 14px;border-radius:8px;font-size:14px}
nav button.active{background:#2d6cdf;border-color:#2d6cdf;color:#fff}
main{max-width:960px;margin:0 auto;padding:14px}
.panel{display:none}
.panel.active{display:block}
section{background:#1b1b1b;border:1px solid #2e2e2e;border-radius:10px;padding:12px;margin-bottom:12px}
h2{font-size:15px;margin:0 0 10px}
label{display:block;font-size:13px;color:#bbb;margin:8px 0 4px}
input,select{background:#0f0f0f;color:#eee;border:1px solid #3a3a3a;border-radius:6px;padding:7px 9px;font-size:14px;max-width:100%}
input[type=checkbox]{width:auto}
button.btn{background:#2d6cdf;color:#fff;border:0;border-radius:7px;padding:8px 14px;font-size:14px;margin-top:10px}
button.danger{background:#b33a3a}
button.ghost{background:#2a2a2a;border:1px solid #444}
table{width:100%;border-collapse:collapse;font-size:13px}
td,th{padding:7px 6px;border-bottom:1px solid #2c2c2c;text-align:left;vertical-align:middle}
img.thumb{width:88px;height:66px;object-fit:cover;border:1px solid #444;background:#000;border-radius:4px}
.row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}
.msg{font-size:13px;margin-top:8px;min-height:18px}
.msg.ok{color:#6fd18a}.msg.err{color:#ff7b7b}
pre{background:#0a0a0a;border:1px solid #2c2c2c;border-radius:6px;padding:10px;overflow:auto;max-height:340px;font-size:12px;white-space:pre-wrap}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(190px,1fr));gap:8px 14px}
small{color:#999}
</style></head><body>
<header><h1>Kam32 Settings</h1></header>
<nav>
<button data-tab="tab-files" class="active">Files</button>
<button data-tab="tab-camera">Camera</button>
<button data-tab="tab-system">System</button>
<button data-tab="tab-status">Status</button>
</nav>
<main>
<div id="tab-files" class="panel active">
<section><h2>Storage</h2><div id="files-gauge" class="grid"><small>Memuat...</small></div></section>
<section><h2>Kebijakan Penyimpanan</h2>
<div class="grid">
<div><label for="files-max">Batas maksimal foto (0 = off)</label><input type="number" id="files-max" min="0" max="9999"></div>
<div><label style="margin-top:26px"><input type="checkbox" id="files-autodel"> Auto-hapus foto tertua saat penuh</label></div>
</div>
<button class="btn" id="files-save-policy">Simpan Kebijakan</button>
<div class="msg" id="files-policy-msg"></div>
</section>
<section><h2>Foto</h2>
<div class="row" style="margin-bottom:8px">
<button class="btn ghost" id="files-refresh">Refresh</button>
<button class="btn danger" id="files-delete-selected">Delete Selected</button>
<label style="margin:0"><input type="checkbox" id="files-selectall"> Select all</label>
</div>
<table><thead><tr><th></th><th>Preview</th><th>File</th><th>Size</th><th>Aksi</th></tr></thead><tbody id="files-body"></tbody></table>
<div class="msg" id="files-msg"></div>
</section>
</div>
<div id="tab-camera" class="panel">
<section><h2>Kamera</h2>
<div class="grid">
<div><label for="cam-film">Efek film</label><select id="cam-film">
<option value="0">Default (B&amp;W Vintage)</option>
<option value="1">Negative</option>
<option value="2">Custom</option>
</select></div>
<div><label for="cam-frame">Resolusi</label><select id="cam-frame">
<option value="0">QVGA (320x240)</option>
<option value="1">CIF (400x296)</option>
<option value="2">VGA (640x480)</option>
</select></div>
<div><label for="cam-quality">Quality (10-63)</label><input type="number" id="cam-quality" min="10" max="63"></div>
</div>
<label><input type="checkbox" id="cam-flash"> Flash LED</label>
<div class="msg" id="cam-msg"></div>
<small>Setting kamera berlaku setelah web ditutup (kamera reinit). Flash langsung aktif.</small>
</section>
<section><h2>Custom Profile (untuk efek Custom)</h2>
<div class="grid">
<div><label for="cam-bri">Brightness (-2..2)</label><input type="number" id="cam-bri" min="-2" max="2"></div>
<div><label for="cam-con">Contrast (-2..2)</label><input type="number" id="cam-con" min="-2" max="2"></div>
<div><label for="cam-sat">Saturation (-2..2)</label><input type="number" id="cam-sat" min="-2" max="2"></div>
</div>
</section>
<section><h2>Display &amp; OSD</h2>
<div class="grid">
<div><label><input type="checkbox" id="cam-osdstor"> OSD storage</label></div>
<div><label><input type="checkbox" id="cam-osdfps"> OSD FPS</label></div>
<div><label><input type="checkbox" id="cam-hint"> Hint bar bawah</label></div>
<div><label for="cam-listrows">List rows (1-19)</label><input type="number" id="cam-listrows" min="1" max="19"></div>
<div><label for="cam-listto">List timeout (2-60 detik)</label><input type="number" id="cam-listto" min="2" max="60"></div>
</div>
</section>
<button class="btn" id="cam-save">Simpan</button>
</div>
<div id="tab-system" class="panel">
<section><h2>Info Perangkat</h2><div id="sys-info" class="grid"><small>Memuat...</small></div></section>
<section><h2>Wi-Fi AP</h2>
<label for="sys-ssid">SSID</label><input id="sys-ssid" maxlength="31">
<label for="sys-pass">Password (8-63 karakter)</label><input id="sys-pass" maxlength="63">
<button class="btn" id="sys-save-ap">Simpan &amp; Reboot</button>
<div class="msg" id="sys-ap-msg"></div>
<small>Perangkat restart otomatis setelah menyimpan; sambungkan ulang ke SSID baru.</small>
</section>
<section><h2>Sistem</h2>
<div class="row">
<button class="btn ghost" id="sys-reboot">Reboot</button>
<button class="btn ghost" id="sys-backup">Backup Settings</button>
<label style="margin:0">Restore: <input type="file" id="sys-restore" accept="application/json"></label>
</div>
<div class="msg" id="sys-msg"></div>
</section>
<section><h2>Storage</h2>
<div class="row">
<button class="btn danger" id="sys-delall">Hapus Semua Foto</button>
<button class="btn danger" id="sys-format">Format LittleFS</button>
</div>
<div class="msg" id="sys-stor-msg"></div>
</section>
</div>
<div id="tab-status" class="panel">
<section><h2>Status Perangkat</h2><div id="status-info" class="grid"><small>Memuat...</small></div></section>
<section><h2>Log</h2>
<div class="row"><button class="btn ghost" id="status-refresh">Refresh</button><button class="btn ghost" id="status-clear">Clear Tampilan</button></div>
<pre id="status-log"></pre>
</section>
</div>
</main>
<script>
function $(id){return document.getElementById(id)}
function esc(s){return String(s).replace(/[&<>"']/g,function(c){return {'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]})}
async function api(path,method,body){
  const opt={method:method||'GET',headers:{}};
  if(body!==undefined){opt.headers['Content-Type']='application/json';opt.body=typeof body==='string'?body:JSON.stringify(body)}
  const r=await fetch(path,opt);
  const t=await r.text();
  let data=null; try{data=t?JSON.parse(t):null}catch(e){data=t}
  if(!r.ok) throw new Error((data&&data.error)?data.error:('HTTP '+r.status));
  return data;
}
function showMsg(el,text,ok){el.textContent=text||'';el.className='msg '+(ok?'ok':'err')}
function fmtBytes(n){n=Number(n)||0;if(n>=1048576)return (n/1048576).toFixed(2)+' MB';if(n>=1024)return (n/1024).toFixed(1)+' KB';return n+' B'}
async function loadSystem(){
  try{
    const st=await api('/api/status');
    $('sys-info').innerHTML=
      '<div><b>Versi</b><br>'+esc(st.version)+'</div>'+
      '<div><b>SSID</b><br>'+esc(st.ap_ssid)+'</div>'+
      '<div><b>IP</b><br>'+esc(st.ip)+'</div>'+
      '<div><b>Storage</b><br>'+esc(st.storage.label)+' '+fmtBytes(st.storage.used)+' / '+fmtBytes(st.storage.total)+' (sisa '+fmtBytes(st.storage.free)+')</div>'+
      '<div><b>Foto</b><br>'+st.storage.photo_count+' foto, '+fmtBytes(st.storage.photo_bytes)+'</div>';
    const s=await api('/api/settings');
    $('sys-ssid').value=s.ap_ssid;$('sys-pass').value=s.ap_pass;
  }catch(e){$('sys-info').innerHTML='<small>'+esc(e.message)+'</small>'}
}
async function loadFiles(){
  try{
    const d=await api('/api/files');
    const st=d.storage;
    const pct=st.total>0?Math.round(st.used*100/st.total):0;
    $('files-gauge').innerHTML=
      '<div><b>Terpakai</b><br>'+fmtBytes(st.used)+' / '+fmtBytes(st.total)+' ('+pct+'%)</div>'+
      '<div><b>Sisa</b><br>'+fmtBytes(st.free)+'</div>'+
      '<div><b>Foto</b><br>'+st.photo_count+' foto, '+fmtBytes(st.photo_bytes)+'</div>';
    let html='';
    d.files.forEach(function(f){
      const n=esc(f.name),u=encodeURIComponent(f.name);
      html+='<tr><td><input type="checkbox" class="file-cb" value="'+n+'"></td>'+
        '<td><a href="/view?name='+u+'" target="_blank"><img class="thumb" loading="lazy" src="/view?name='+u+'" alt="'+n+'"></a></td>'+
        '<td>'+n+'</td><td>'+fmtBytes(f.size)+'</td>'+
        '<td><div class="row"><a href="/download?name='+u+'">Download</a>'+
        '<button class="btn ghost" style="margin:0;padding:5px 8px" onclick="renameFile(\''+n+'\')">Rename</button></div></td></tr>';
    });
    if(!html)html='<tr><td colspan="5"><small>(kosong)</small></td></tr>';
    $('files-body').innerHTML=html;
    $('files-selectall').checked=false;
    const s=await api('/api/settings');
    $('files-max').value=s.max_photos;
    $('files-autodel').checked=!!s.auto_del;
  }catch(e){showMsg($('files-msg'),e.message,false)}
}
window.renameFile=async function(name){
  const to=(prompt('Nama baru (IMG_#####.JPG):',name)||'').trim();
  if(!to||to===name)return;
  const m=$('files-msg');
  try{await api('/api/files/rename','POST',{from:name,to:to});showMsg(m,'Renamed '+name+' -> '+to,true);loadFiles()}catch(e){showMsg(m,e.message,false)}
};
$('files-refresh').onclick=loadFiles;
$('files-selectall').onchange=function(){
  document.querySelectorAll('.file-cb').forEach(function(cb){cb.checked=$('files-selectall').checked});
};
$('files-delete-selected').onclick=async function(){
  const names=[];document.querySelectorAll('.file-cb:checked').forEach(function(cb){names.push(cb.value)});
  const m=$('files-msg');
  if(!names.length){showMsg(m,'Pilih foto dulu.',false);return;}
  if(!confirm('Hapus '+names.length+' foto terpilih?'))return;
  try{const r=await api('/api/files/delete','POST',{names:names});showMsg(m,'Dihapus '+r.deleted+' foto.',true);loadFiles()}catch(e){showMsg(m,e.message,false)}
};
$('files-save-policy').onclick=async function(){
  const m=$('files-policy-msg');
  const v=parseInt($('files-max').value,10);
  if(isNaN(v)||v<0||v>9999){showMsg(m,'max_photos harus 0-9999',false);return;}
  try{await api('/api/settings','POST',{max_photos:v,auto_del:$('files-autodel').checked});showMsg(m,'Kebijakan tersimpan.',true)}catch(e){showMsg(m,e.message,false)}
};
async function loadCamera(){
  try{
    const s=await api('/api/settings');
    $('cam-film').value=String(s.film);
    $('cam-frame').value=String(s.frame);
    $('cam-quality').value=s.quality;
    $('cam-flash').checked=!!s.flash;
    $('cam-bri').value=s.cus_bri;
    $('cam-con').value=s.cus_con;
    $('cam-sat').value=s.cus_sat;
    $('cam-osdstor').checked=!!s.osd_stor;
    $('cam-osdfps').checked=!!s.osd_fps;
    $('cam-hint').checked=!!s.hint;
    $('cam-listrows').value=s.list_rows;
    $('cam-listto').value=s.list_to;
  }catch(e){showMsg($('cam-msg'),e.message,false)}
}
$('cam-save').onclick=async function(){
  const m=$('cam-msg');
  const n=function(id){const v=parseInt($(id).value,10);return isNaN(v)?null:v};
  const payload={
    film:parseInt($('cam-film').value,10),
    frame:parseInt($('cam-frame').value,10),
    quality:n('cam-quality'),
    flash:$('cam-flash').checked,
    cus_bri:n('cam-bri'),cus_con:n('cam-con'),cus_sat:n('cam-sat'),
    osd_stor:$('cam-osdstor').checked,osd_fps:$('cam-osdfps').checked,hint:$('cam-hint').checked,
    list_rows:n('cam-listrows'),list_to:n('cam-listto')
  };
  if(payload.quality===null||payload.cus_bri===null||payload.cus_con===null||payload.cus_sat===null||payload.list_rows===null||payload.list_to===null){
    showMsg(m,'Isi semua angka dengan benar.',false);return;
  }
  try{await api('/api/settings','POST',payload);showMsg(m,'Tersimpan. Setting sensor berlaku setelah web ditutup.',true)}
  catch(e){showMsg(m,e.message,false)}
};
$('sys-save-ap').onclick=async function(){
  const m=$('sys-ap-msg');showMsg(m,'Menyimpan...',true);
  try{const r=await api('/api/settings','POST',{ap_ssid:$('sys-ssid').value,ap_pass:$('sys-pass').value});
    showMsg(m,r.reboot?'Tersimpan. Reboot otomatis — reconnect ke SSID baru.':'Tersimpan.',true);
  }catch(e){showMsg(m,e.message,false)}
};
$('sys-reboot').onclick=async function(){
  if(!confirm('Reboot ESP32 sekarang?'))return;
  const m=$('sys-msg');showMsg(m,'Rebooting...',true);
  try{await api('/api/system/reboot','POST',{})}catch(e){}
};
$('sys-backup').onclick=async function(){
  const m=$('sys-msg');
  try{const s=await api('/api/settings');
    const blob=new Blob([JSON.stringify(s,null,2)],{type:'application/json'});
    const a=document.createElement('a');a.href=URL.createObjectURL(blob);a.download='kam32-settings.json';a.click();
    showMsg(m,'Backup diunduh.',true);
  }catch(e){showMsg(m,e.message,false)}
};
$('sys-restore').onchange=async function(ev){
  const f=ev.target.files[0];if(!f)return;
  const m=$('sys-msg');
  try{const text=await f.text();const r=await api('/api/settings/import','POST',text);
    showMsg(m,r.reboot?'Restore tersimpan. Reboot otomatis — reconnect ke SSID baru.':'Restore tersimpan.',true);
  }catch(e){showMsg(m,e.message,false)}
  ev.target.value='';
};
$('sys-delall').onclick=async function(){
  if(!confirm('Hapus SEMUA foto?'))return;
  const m=$('sys-stor-msg');
  try{const r=await api('/api/storage/delete-all','POST',{});showMsg(m,'Dihapus '+r.deleted+' foto.',true);loadSystem()}catch(e){showMsg(m,e.message,false)}
};
$('sys-format').onclick=async function(){
  if(!confirm('Format LittleFS? Semua foto akan hilang.'))return;
  if(!confirm('Konfirmasi kedua: lanjut format?'))return;
  const m=$('sys-stor-msg');
  try{await api('/api/storage/format','POST',{confirm:true});showMsg(m,'LittleFS diformat.',true);loadSystem()}catch(e){showMsg(m,e.message,false)}
};
let statusTimer=null;
function fmtUptime(ms){
  let s=Math.floor((Number(ms)||0)/1000);
  const d=Math.floor(s/86400);s%=86400;
  const h=Math.floor(s/3600);s%=3600;
  const m=Math.floor(s/60);s%=60;
  return (d?d+'d ':'')+h+'h '+m+'m '+s+'s';
}
async function loadLogs(){
  try{
    const t=await api('/api/logs');
    const pre=$('status-log');pre.textContent=t||'(kosong)';pre.scrollTop=pre.scrollHeight;
  }catch(e){}
}
async function loadStatus(){
  try{
    const st=await api('/api/status');
    const frames=['QVGA','CIF','VGA'];
    $('status-info').innerHTML=
      '<div><b>Versi</b><br>'+esc(st.version)+'</div>'+
      '<div><b>Uptime</b><br>'+fmtUptime(st.uptime_ms)+'</div>'+
      '<div><b>Free heap</b><br>'+fmtBytes(st.heap_free)+'</div>'+
      '<div><b>Free PSRAM</b><br>'+fmtBytes(st.psram_free)+'</div>'+
      '<div><b>Flash size</b><br>'+fmtBytes(st.flash_size)+'</div>'+
      '<div><b>IP</b><br>'+esc(st.ip)+'</div>'+
      '<div><b>SSID</b><br>'+esc(st.ap_ssid)+'</div>'+
      '<div><b>Klien AP</b><br>'+st.ap_clients+'</div>'+
      '<div><b>Status AP</b><br>'+(st.ap_off?'OFF':'ON')+'</div>'+
      '<div><b>Storage</b><br>'+esc(st.storage.label)+' '+fmtBytes(st.storage.used)+' / '+fmtBytes(st.storage.total)+' (sisa '+fmtBytes(st.storage.free)+')</div>'+
      '<div><b>Foto</b><br>'+st.storage.photo_count+' foto, '+fmtBytes(st.storage.photo_bytes)+'</div>'+
      '<div><b>Efek aktif</b><br>'+esc(st.active.film_name)+'</div>'+
      '<div><b>Frame</b><br>'+esc(frames[st.active.frame]||st.active.frame)+'</div>'+
      '<div><b>Quality</b><br>'+st.active.quality+'</div>'+
      '<div><b>Flash</b><br>'+(st.active.flash?'ON':'OFF')+'</div>';
    await loadLogs();
  }catch(e){$('status-info').innerHTML='<small>'+esc(e.message)+'</small>'}
}
$('status-refresh').onclick=loadStatus;
$('status-clear').onclick=function(){$('status-log').textContent=''};
function startStatusTimer(){
  if(statusTimer)return;
  statusTimer=setInterval(function(){
    if($('tab-status').classList.contains('active'))loadStatus();
  },2000);
}
function stopStatusTimer(){if(statusTimer){clearInterval(statusTimer);statusTimer=null}}
document.querySelectorAll('nav button').forEach(function(b){
  b.addEventListener('click',function(){
    document.querySelectorAll('nav button').forEach(function(x){x.classList.remove('active')});
    document.querySelectorAll('.panel').forEach(function(x){x.classList.remove('active')});
    b.classList.add('active');$(b.dataset.tab).classList.add('active');
    if(b.dataset.tab==='tab-files')loadFiles();
    if(b.dataset.tab==='tab-camera')loadCamera();
    if(b.dataset.tab==='tab-system')loadSystem();
    if(b.dataset.tab==='tab-status'){loadStatus();startStatusTimer();}else{stopStatusTimer();}
  });
});
window.addEventListener('load',function(){
  loadFiles();
});
</script>
</body></html>)HTML";

const char* web_ui_html() {
  return kHtml;
}
