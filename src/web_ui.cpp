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
<div id="tab-files" class="panel active"><section><h2>Files</h2><p><small>Memuat...</small></p></section></div>
<div id="tab-camera" class="panel"><section><h2>Camera</h2><p><small>Memuat...</small></p></section></div>
<div id="tab-system" class="panel"><section><h2>System</h2><p><small>Memuat...</small></p></section></div>
<div id="tab-status" class="panel"><section><h2>Status</h2><p><small>Memuat...</small></p></section></div>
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
document.querySelectorAll('nav button').forEach(function(b){
  b.addEventListener('click',function(){
    document.querySelectorAll('nav button').forEach(function(x){x.classList.remove('active')});
    document.querySelectorAll('.panel').forEach(function(x){x.classList.remove('active')});
    b.classList.add('active');$(b.dataset.tab).classList.add('active');
  });
});
window.addEventListener('load',function(){
  const init=new CustomEvent('tab-files');document.dispatchEvent(init);
});
</script>
</body></html>)HTML";

const char* web_ui_html() {
  return kHtml;
}
