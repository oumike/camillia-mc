// SPDX-License-Identifier: GPL-3.0-or-later
// Static assets of the web config page: the stylesheet served at /app.css and
// the script at /app.js. Adapted from camillia-mt's web_app_assets.h (same
// author, GPL-3.0). Both live in flash and go out with send_P(), so neither
// needs a heap copy; the URLs carry webAssetHash() so a browser may cache them.
//
// Colours are CSS variables only. Their values come from the device's theme
// (web_theme.cpp, written inline in the page head); the :root block here is
// Camillia Dark, used when the firmware cannot supply a palette.
#pragma once

static const char kAppFontsLink[] =
    "<link rel='preconnect' href='https://fonts.gstatic.com' crossorigin>"
    "<link rel='stylesheet' href='https://fonts.googleapis.com/css2?family=IBM+Plex+Mono"
    "&family=IBM+Plex+Sans:wght@400;600&family=Martian+Mono:wght@500&display=swap'>";

static const char kAppCss[] = R"CSS(
:root{color-scheme:dark;--bg:#080818;--panel:#100c29;--panel-2:#181439;--panel-3:#2a1d44;--line:#2c2850;
--line-hi:#6a3a5a;--input:#181439;--accent:#de5073;--text:#f4f6fb;--dim:#b0b8c8;--on-accent:#ffffff;
--good:#4ad16b;--warn:#f5c542;--bad:#e8505b;
--text-dim:var(--dim);--accent-ink:var(--on-accent);--muted:var(--dim);
--sans:"IBM Plex Sans",system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;
--mono:"IBM Plex Mono",ui-monospace,SFMono-Regular,Menlo,Consolas,monospace;
--brand:"Martian Mono",ui-monospace,SFMono-Regular,Menlo,monospace;
--rail:200px;--hd:52px;--tabbar:58px}
*,*::before,*::after{box-sizing:border-box}
[hidden]{display:none!important}
html{-webkit-text-size-adjust:100%;text-size-adjust:100%}
body{margin:0;font:15px/1.5 var(--sans);background:var(--bg);color:var(--text)}
a{color:var(--accent)}
:focus-visible{outline:2px solid var(--accent);outline-offset:2px}
h2{font-size:1.15em;font-weight:600;margin:0 0 .15em}
h3{font-size:1em;font-weight:600;margin:1.2em 0 .45em;color:var(--text)}
p{margin:.5em 0}

/* Waiting and refusal pages: a single card. */
.gate{max-width:380px;margin:14vh auto 0;padding:0 16px}
.gate h2{font:500 1.3em var(--brand);color:var(--accent);margin-bottom:.6em}

/* Header */
.app-hd{position:sticky;top:0;z-index:30;height:var(--hd);display:flex;align-items:center;gap:.6em;
padding:0 16px;background:var(--panel);border-bottom:1px solid var(--line)}
.app-hd .nm{font:500 1.05em var(--brand);color:var(--accent);letter-spacing:-.01em}
.app-hd .ln{color:var(--dim);font-size:.9em;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;min-width:0}
.app-hd .chips{margin-left:auto;display:flex;gap:.4em;align-items:center}
.logout{font-size:.88em;color:var(--dim);text-decoration:none;padding:.3em .5em}
.logout:hover{color:var(--accent)}

/* Chips */
.chip,.metric-chip{display:inline-flex;align-items:center;gap:.3em;padding:.2em .65em;border-radius:999px;
background:var(--panel-2);border:1px solid var(--line);color:var(--dim);font:.78em/1.3 var(--mono);white-space:nowrap}
.chip b{font-weight:400;color:var(--text)}
.chip-good,.metric-good{color:var(--good);border-color:var(--good)}
.chip-warn,.metric-warn{color:var(--warn);border-color:var(--warn)}
.chip-bad,.metric-bad{color:var(--bad);border-color:var(--bad)}
.key-chip{cursor:pointer;margin:0}
.key-chip:hover{color:var(--text);border-color:var(--accent)}
.key-chip.copied{color:var(--good);border-color:var(--good)}

/* Frame */
.app-main{padding:16px 16px calc(var(--tabbar) + 88px);max-width:880px;min-width:0}
.app-rail{display:none}
.tabbar{position:fixed;left:0;right:0;bottom:0;z-index:30;height:var(--tabbar);display:flex;
background:var(--panel);border-top:1px solid var(--line);padding-bottom:env(safe-area-inset-bottom)}
.tabbar a,.tabbar button{flex:1;margin:0;padding:6px 0 0;display:flex;flex-direction:column;align-items:center;justify-content:flex-start;gap:2px;
background:none;border:0;border-radius:0;color:var(--dim);font:600 .72em var(--sans);text-decoration:none;cursor:pointer}
.tabbar svg{width:22px;height:22px;stroke:currentColor;fill:none;stroke-width:1.8}
.tabbar .active{color:var(--accent)}
.secbar{position:sticky;top:var(--hd);z-index:20;display:flex;align-items:center;gap:.5em;margin:-16px -16px 12px;
padding:9px 16px;background:var(--panel-2);border-bottom:1px solid var(--line)}
.secbar b{font-weight:600}
.secbar button{margin:0 0 0 auto;padding:.3em .8em}
body:not([data-tab=config]) .secbar{display:none}
@media (min-width:720px){
.app{display:grid;grid-template-columns:var(--rail) minmax(0,1fr)}
.app-rail{display:block;position:sticky;top:var(--hd);height:calc(100vh - var(--hd));overflow:auto;
padding:12px 0 24px;background:var(--panel);border-right:1px solid var(--line)}
.app-rail a{display:block;padding:6px 18px;color:var(--text);font-weight:600;text-decoration:none}
.app-rail a.active{color:var(--accent);box-shadow:inset 3px 0 var(--accent)}
.app-rail .sec-link{padding:4px 18px 4px 30px;color:var(--dim);font-weight:400;font-size:.92em}
.app-rail .sec-link.here{color:var(--accent);box-shadow:inset 3px 0 var(--accent)}
.app-main{padding:20px 28px 96px}
.tabbar,.secbar{display:none}
}
.sec-link.dirty::after{content:"";display:inline-block;width:6px;height:6px;margin-left:.45em;
border-radius:50%;background:var(--accent);vertical-align:middle}

/* Sheets */
.scrim{position:fixed;inset:0;z-index:40;background:rgba(0,0,0,.5);display:none}
.scrim.open{display:block}
.sheet{position:fixed;left:0;right:0;bottom:0;z-index:41;max-height:75vh;overflow:auto;padding:8px 0 calc(16px + env(safe-area-inset-bottom));
background:var(--panel);border-top:1px solid var(--line-hi);border-radius:16px 16px 0 0;transform:translateY(105%);visibility:hidden}
.sheet.open{transform:none;visibility:visible}
.sheet::before{content:"";display:block;width:38px;height:4px;margin:0 auto 8px;border-radius:2px;background:var(--line)}
.sheet a{display:block;padding:12px 22px;color:var(--text);text-decoration:none}
.sheet a.here,.sheet a.active{color:var(--accent);font-weight:600}

/* Save bar */
.savebar{position:fixed;left:0;right:0;bottom:var(--tabbar);z-index:25;display:flex;align-items:center;gap:.6em;
padding:10px 16px;background:var(--panel-2);border-top:2px solid var(--accent);transform:translateY(130%);visibility:hidden}
.savebar.show{transform:none;visibility:visible}
.savebar #save-count{margin-right:auto;font-size:.9em}
.savebar button{margin:0}
@media (min-width:720px){.savebar{left:var(--rail);bottom:0}}
@media (prefers-reduced-motion:no-preference){
.sheet,.savebar{transition:transform .2s ease,visibility .2s}}

/* Panes and sections */
.tab-panel{display:none}
.tab-panel.active{display:block}
.tab-pane-center{max-width:none}
.cfg-sec{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:14px 16px;margin:0 0 14px;
scroll-margin-top:calc(var(--hd) + 56px)}
.cfg-sec>h2{margin:0}
.sec-desc{margin:.1em 0 .6em;color:var(--dim);font-size:.88em}
.cfg-sub{font-size:.95em;margin:1.1em 0 .3em;padding-top:.8em;border-top:1px solid var(--line)}
.hint,.gps-hint{font-size:.82em;color:var(--dim);margin:.15em 0 .6em}
.hint-wide{grid-column:1/-1}
.danger-text{color:var(--bad)}
.gps-note{margin:.4em 0;font-size:.9em}
.gps-note button{padding:.2em .8em;font-size:.9em;margin:0 0 0 .4em}
.row2{display:grid;grid-template-columns:1fr 1fr;gap:0 .9em}

/* Fields: a label wraps its control. A text-plus-control label is a row on
   wide screens (the text node is the first grid cell) and stacks on narrow. */
label{display:block;margin:.55em 0 .15em;font-size:.92em}
input[type=text],input[type=number],input[type=password],input[type=email],input[type=url],input[type=search],select,textarea{
width:100%;margin-top:.2em;padding:.5em .6em;font:inherit;font-size:.95em;color:var(--text);background:var(--input);
border:1px solid var(--line);border-radius:8px}
option{background:var(--panel-2);color:var(--text)}
input[readonly]{background:var(--panel);color:var(--dim)}
input[type=range]{width:100%;accent-color:var(--accent)}
.changed{border-color:var(--accent)!important;box-shadow:0 0 0 2px color-mix(in srgb,var(--accent) 30%,transparent)}
@media (min-width:720px){@supports selector(:has(*)){
.cfg-sec label:has(>input:not([type=checkbox],[type=radio],[type=hidden]),>select,>textarea){
display:grid;grid-template-columns:minmax(9em,38%) minmax(0,1fr);align-items:center;gap:0 12px}
.cfg-sec label:has(>input:not([type=checkbox],[type=radio],[type=hidden]),>select,>textarea)>*{margin-top:0}
.cfg-sec .row2 label:has(>input,>select){grid-template-columns:minmax(6em,40%) minmax(0,1fr)}
.cfg-sec label:has(>output):has(>input[type=range]){grid-template-columns:minmax(9em,38%) 2.6em minmax(0,1fr)}}}

/* Checkbox as a toggle. Still a real checkbox: same name, same POST. */
input[type=checkbox]{appearance:none;-webkit-appearance:none;flex:none;width:34px;height:20px;margin:0 .55em 0 0;
vertical-align:middle;position:relative;border-radius:10px;background:var(--panel-3);border:1px solid var(--line);cursor:pointer}
input[type=checkbox]::after{content:"";position:absolute;top:2px;left:2px;width:14px;height:14px;border-radius:50%;
background:var(--dim)}
input[type=checkbox]:checked{background:var(--accent);border-color:var(--accent)}
input[type=checkbox]:checked::after{left:16px;background:var(--on-accent)}
label:has(>input[type=checkbox]){display:flex;align-items:center}

/* Buttons. An unclassed button is a primary one, so markup that predates the
   classes still looks right. */
button,.btn{display:inline-flex;align-items:center;justify-content:center;gap:.4em;margin:.8em .4em 0 0;padding:.55em 1.2em;
font:600 .92em var(--sans);color:var(--on-accent);background:var(--accent);border:1px solid var(--accent);border-radius:8px;
cursor:pointer;text-decoration:none}
button:disabled{opacity:.55;cursor:default}
.btn-2{color:var(--text);background:transparent;border-color:var(--line)}
.btn-2:hover{border-color:var(--accent)}
.btn-danger{color:#fff;background:var(--bad);border-color:var(--bad)}
.notice,.msg{margin:.6em 0;padding:.55em .8em;border-radius:8px;border:1px solid var(--accent);background:var(--panel-2)}
.notice-err,.err{margin:.6em 0;padding:.55em .8em;border-radius:8px;border:1px solid var(--bad);color:var(--text);
background:color-mix(in srgb,var(--bad) 14%,var(--panel))}
details{border:1px solid var(--line);border-radius:8px;margin:.8em 0;padding:0 .8em;background:var(--panel-2)}
details[open]{padding-bottom:.8em}
summary{font-weight:600;cursor:pointer;padding:.5em 0}

/* Nodes and map */
.map-wrap,.live-wrap{margin-top:.6em;border:1px solid var(--line);border-radius:12px;background:var(--panel);padding:.6em}
.map-canvas{display:block;width:100%;height:340px;border-radius:8px;overflow:hidden;isolation:isolate;background:#08141f}
.map-controls{display:flex;gap:.45em;flex-wrap:wrap;margin:.15em 0 .45em}
/* Nodes tab: the dropdown's filters, then the search's matches. */
.node-filters{display:flex;flex-wrap:wrap;gap:0 1.4em;margin:.2em 0}
.node-filters label{margin:.3em 0;font-size:.9em}
.node-results{margin:.35em 0 .5em;max-height:15em;overflow-y:auto;border:1px solid var(--line);border-radius:8px;background:var(--panel)}
.node-results button{display:flex;width:100%;justify-content:space-between;align-items:baseline;gap:.6em;margin:0;
padding:.45em .7em;border:0;border-bottom:1px solid var(--line);border-radius:0;background:transparent;color:var(--text);
text-align:left;font-size:.92em;cursor:pointer}
.node-results button:last-child{border-bottom:0}
.node-results button:hover,.node-results button.active{background:var(--panel-2)}
.node-results .nr-id{color:var(--dim);font-family:monospace;font-size:.9em;white-space:nowrap}
.node-results .nr-more{padding:.45em .7em;color:var(--dim);font-size:.85em}
.map-mini-btn{margin:0;padding:.35em .8em;font-size:.82em;background:var(--panel-2);color:var(--text);border-color:var(--line);border-radius:999px}
.map-mini-right{margin-left:auto}
.map-mini-btn.active{background:var(--accent);color:var(--on-accent);border-color:var(--accent)}
.map-legend{display:flex;justify-content:space-between;gap:.5em;font-size:.8em;color:var(--dim);margin-top:.35em}
.node-list{margin-top:.8em;display:grid;gap:.5em}
.node-card{border:1px solid var(--line);border-radius:10px;background:var(--panel);padding:.6em .75em}
.node-head{display:flex;align-items:flex-start;justify-content:space-between;gap:.6em}
.node-title{font-weight:600;color:var(--accent);margin-bottom:.2em}
.node-meta{font-size:.84em;color:var(--dim);margin:.15em 0;word-break:break-word}
.node-meta b{color:var(--text);font-weight:600}
.fav-tag{margin-left:.4em;font-weight:600;font-size:.78em;color:var(--dim)}
.fav-btn{flex:none;white-space:nowrap}
.fav-btn[data-fav='1']{border-color:var(--accent);color:var(--accent)}
.leaflet-container{font:12px/1.2 var(--sans)}
.leaflet-control-attribution{font-size:.65em}

/* Chat */
.chat-feed{margin-top:.6em;height:min(60vh,420px);overflow:auto;border:1px solid var(--line);border-radius:12px;
background:var(--bg);padding:.6em;display:flex;flex-direction:column;gap:.45em}
.chat-msg{border:1px solid var(--line);border-radius:10px;background:var(--panel);padding:.45em .6em;max-width:88%}
.chat-msg.mine{align-self:flex-end;background:var(--panel-2);border-color:var(--accent)}
.chat-msg.flash{outline:2px solid var(--accent)}
.chat-sys{align-self:center;font-size:.8em;font-style:italic;color:var(--dim);text-align:center}
.chat-quote{margin-bottom:.3em;padding:.1em .5em;border-left:3px solid var(--accent);font-size:.8em;color:var(--dim);
cursor:pointer;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.chat-chips{margin-top:.3em;display:flex;flex-wrap:wrap;gap:.6em}
.chat-chip{font-size:.8em}
.chat-body{font-size:.92em;white-space:pre-wrap;word-break:break-word}
.chat-react{font-size:.85em;margin-top:.2em;white-space:pre-wrap}
.chat-actions{margin-top:.3em;display:flex;flex-wrap:wrap;gap:.25em;align-items:center}
.chat-tap,.chat-mini{margin:0;padding:.1em .5em;font-size:.8em;font-weight:400;background:var(--panel-2);color:var(--text);
border-color:var(--line);border-radius:999px}
.chat-reply{margin-top:.5em;display:flex;align-items:center;gap:.5em;font-size:.84em;color:var(--dim);
border-left:3px solid var(--accent);padding:.25em .55em;background:var(--panel)}
.chat-reply span{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.chat-compose{margin-top:.5em;display:flex;flex-direction:column;gap:.45em}
.chat-compose textarea{min-height:4.8em;resize:vertical;line-height:1.35}
.chat-compose-foot{display:flex;align-items:center;gap:.5em}
.chat-char-count{font-size:.78em;color:var(--dim);margin-right:auto}
.chat-compose button{margin:0}

/* Live feed and charts. The line colours encode packet types, not theme. */
.live-toolbar{display:flex;justify-content:space-between;align-items:center;gap:.5em;margin-bottom:.45em}
.live-toolbar span{font-size:.72em;color:var(--dim)}
.live-feed{height:min(60vh,420px);overflow:auto;border:1px solid var(--line);border-radius:8px;background:var(--bg)}
.chart-wrap{margin-top:.6em;display:grid;gap:.7em}
.chart-box{border:1px solid var(--line);border-radius:12px;background:var(--panel);padding:.6em .75em}
.chart-head{display:flex;justify-content:space-between;align-items:baseline;gap:.5em;margin-bottom:.35em;font-size:.86em}
.chart-stats{font:.74em var(--mono);color:var(--dim)}
.chart-canvas{width:100%;height:180px;display:block;background:var(--bg);border:1px solid var(--line);border-radius:8px}
.chart-legend{margin-top:.3em;font-size:.74em;color:var(--dim)}
.chart-legend .swatch{display:inline-block;width:.8em;height:.8em;margin-right:.25em;vertical-align:middle;border-radius:2px}
.sw-chutil{background:#67d8ff}.sw-airutil{background:#ffd56b}.sw-snr{background:#9ceadf}.sw-rssi{background:#f7b46d}
@media (max-width:719px){
.row2{grid-template-columns:1fr}
button,.btn,.tabbar a{min-height:40px}
.app-hd{overflow:hidden}
.app-hd .ln,.app-hd .key-chip,.app-hd .logout{display:none}}

/* Theme picker */
.theme-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:8px;margin:.4em 0}
.theme-card{display:flex;align-items:center;gap:8px;margin:0;padding:7px 9px;justify-content:flex-start;
border:1px solid var(--line);border-radius:8px;background:var(--panel-2);color:var(--text);font-weight:400}
.theme-card.sel{border-color:var(--accent);box-shadow:inset 0 0 0 1px var(--accent)}
.theme-sws{display:flex;gap:3px;flex:none}
.theme-sw{width:16px;height:16px;border-radius:3px;border:1px solid rgba(0,0,0,.25)}
.theme-name{font-size:.86em;line-height:1.15;text-align:left}
.theme-filter{display:flex;align-items:center;gap:8px}
.theme-filter input{flex:1;margin:0}
.theme-filter span{font-size:.8em;color:var(--dim);white-space:nowrap}

/* Shared bits of the extra pages */
.page-head{display:flex;align-items:center;gap:.6em;flex-wrap:wrap;margin-bottom:.4em}
.page-head h2{margin:0;margin-right:auto}
.stat-grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(130px,1fr));gap:.5em;margin:.6em 0}
.stat{border:1px solid var(--line);border-radius:10px;background:var(--panel);padding:.45em .7em}
.stat span{display:block;font-size:.75em;color:var(--dim)}
.stat b{font:500 1.05em var(--mono)}
.list{border:1px solid var(--line);border-radius:10px;background:var(--panel);overflow:hidden}
.list-row{display:flex;justify-content:space-between;gap:.6em;padding:.45em .7em;border-bottom:1px solid var(--line);font-size:.9em}
.list-row:last-child{border-bottom:0}
.list-row .sub{color:var(--dim);font:.85em var(--mono);white-space:nowrap}
.empty{padding:.7em;color:var(--dim);font-size:.9em}
.chat-top{display:flex;gap:.5em;align-items:center}
.chat-top select{flex:1;margin:0}
.chat-who{font-size:.78em;color:var(--dim);margin-bottom:.1em}
.chat-who b{color:var(--accent);font-weight:600}
.ack{margin-left:.4em}.rpt{margin-left:.4em;color:var(--dim);cursor:help}.ack-ok{color:var(--good)}.ack-bad{color:var(--bad)}
.tool-card{border:1px solid var(--line);border-radius:12px;background:var(--panel);padding:14px 16px;margin:0 0 14px}
.tool-card h3{margin:0 0 .2em}
.note{font-size:.85em;color:var(--dim)}
.ok-text{color:var(--good)}.bad-text{color:var(--bad)}
)CSS";

static const char kAppJs[] = R"JS(
(function(){
var W=window,D=document;
function all(s,r){return Array.prototype.slice.call((r||D).querySelectorAll(s));}
function byId(i){return D.getElementById(i);}
function el(tag,cls,text){var e=D.createElement(tag);if(cls)e.className=cls;if(text!==undefined)e.textContent=text;return e;}
function ss(v){try{if(v===undefined)return sessionStorage.getItem('wcLoc');
if(v===null)sessionStorage.removeItem('wcLoc');else sessionStorage.setItem('wcLoc',v);}catch(e){}return null;}
function setHash(h){if(location.hash!==h){try{history.replaceState(null,'',h);}catch(e){}}}
var calm=W.matchMedia&&W.matchMedia('(prefers-reduced-motion: reduce)').matches;
function tok(){var t=D.querySelector('input[name=tok]');return t?t.value:'';}

/* Requests. A browser the device has forgotten gets 403: say so once. */
function api(url,post){
var o={cache:'no-store'};
if(post){o.method='POST';o.headers={'Content-Type':'application/x-www-form-urlencoded'};
var b='tok='+encodeURIComponent(tok());for(var k in post)b+='&'+k+'='+encodeURIComponent(post[k]);o.body=b;}
return fetch(url,o).then(function(r){
if(r.status===403){var n=byId('gone');if(n)n.hidden=false;throw new Error('403');}
if(!r.ok)return r.text().then(function(t){throw new Error(t||r.status);});
return r.json();});
}
function ago(s){if(s==null||s<0)return '';if(s<60)return s+'s';if(s<3600)return Math.floor(s/60)+'m';
if(s<86400)return Math.floor(s/3600)+'h';return Math.floor(s/86400)+'d';}
var TYPES=['?','Chat','Repeater','Room','Sensor'];
function typeName(t){return TYPES[t]||'?';}
function hopsText(h){return h==null||h<0?'flood':(h===0?'direct':h+' hop'+(h>1?'s':''));}

/* Tabs: the rail and the phone tab bar both carry data-tab. Pages that poll
   start when shown and stop when left. */
var pages={};
W.appTab=function(tab){
if(!byId('tab-'+tab))tab='config';
var prev=D.body.getAttribute('data-tab');
if(prev&&prev!==tab&&pages[prev]&&pages[prev].hide)pages[prev].hide();
D.body.setAttribute('data-tab',tab);
all('a[data-tab],button[data-tab]').forEach(function(e){
var on=e.getAttribute('data-tab')===tab;e.classList.toggle('active',on);
if(on)e.setAttribute('aria-current','page');else e.removeAttribute('aria-current');});
all('.tab-panel').forEach(function(p){p.classList.toggle('active',p.id==='tab-'+tab);});
if(tab!=='config'||location.hash.indexOf('#config')!==0)setHash('#'+tab);
if(pages[tab]&&pages[tab].show)pages[tab].show();
};
function go(tab){W.appTab(tab);}

W.appOpenSheet=function(id){var s=byId(id);if(!s)return;W.appCloseSheets();
s.classList.add('open');var c=byId('scrim');if(c)c.classList.add('open');};
W.appCloseSheets=function(){all('.sheet.open,.scrim.open').forEach(function(e){e.classList.remove('open');});};

/* Section nav, built from the Config pane's sections. */
function cfgSecs(){return all('#tab-config .cfg-sec');}
function slugOf(sec){return sec.id.replace(/^sec-/,'');}
function buildSectionNav(){
['rail-secs','sheet-secs'].forEach(function(id){var box=byId(id);if(!box)return;box.textContent='';
cfgSecs().forEach(function(sec){var h=sec.querySelector('h2');var a=el('a','sec-link',h?h.textContent:slugOf(sec));
a.href='#config/'+slugOf(sec);a.setAttribute('data-sec',slugOf(sec));box.appendChild(a);});});
}
function markHere(slug){
all('.sec-link').forEach(function(a){a.classList.toggle('here',a.getAttribute('data-sec')===slug);});
var sec=byId('sec-'+slug),cur=byId('sec-current'),h=sec&&sec.querySelector('h2');
if(cur&&h)cur.textContent=h.textContent;
}
function showSec(slug,smooth){
var sec=byId('sec-'+slug);if(!sec)return;
if(D.body.getAttribute('data-tab')!=='config')go('config');
sec.scrollIntoView({behavior:smooth&&!calm?'smooth':'auto',block:'start'});
markHere(slug);setHash('#config/'+slug);
}
function spy(){
if(!('IntersectionObserver' in W))return;
var io=new IntersectionObserver(function(es){
if(D.body.getAttribute('data-tab')!=='config')return;
es.forEach(function(e){if(e.isIntersecting){var s=slugOf(e.target);markHere(s);setHash('#config/'+s);}});
},{rootMargin:'0px 0px -70% 0px'});
cfgSecs().forEach(function(s){io.observe(s);});
}
D.addEventListener('click',function(e){
var a=e.target.closest&&e.target.closest('a.sec-link,a[data-tab],button[data-tab]');
if(!a)return;
e.preventDefault();W.appCloseSheets();
if(a.classList.contains('sec-link'))showSec(a.getAttribute('data-sec'),true);
else{go(a.getAttribute('data-tab'));W.scrollTo(0,0);}
});
D.addEventListener('keydown',function(e){if(e.key==='Escape')W.appCloseSheets();});
function restoreLocation(){
var loc=ss()||location.hash||'';ss(null);
var m=/^#([a-z]+)(?:\/([a-z0-9-]+))?/.exec(loc);
if(!m){go('config');return;}
go(m[1]);
if(m[1]==='config'&&m[2])setTimeout(function(){showSec(m[2],false);},0);
}

/* Unsaved changes: every named control in the form against its loaded value. */
var F=null,count=0;
function tracked(el){if(!el.name||el.name==='tok')return false;
var t=(el.type||'').toLowerCase();return t!=='submit'&&t!=='button'&&t!=='reset';}
function snap(el){var t=(el.type||'').toLowerCase();
if(t==='checkbox'||t==='radio')return el.checked?'1':'0';
if(el.tagName==='SELECT')return String(el.selectedIndex);return el.value;}
function controls(){return F?Array.prototype.filter.call(F.elements,tracked):[];}
function recount(){
if(!F)return;var dirty={};count=0;
controls().forEach(function(el){var ch=snap(el)!==el._wcBase;
if(el.type!=='hidden')el.classList.toggle('changed',ch);
if(ch){count++;var s=el.closest('.cfg-sec');if(s)dirty[slugOf(s)]=1;}});
all('.sec-link').forEach(function(a){a.classList.toggle('dirty',!!dirty[a.getAttribute('data-sec')]);});
var bar=byId('savebar'),n=byId('save-count');
if(n)n.textContent=count===1?'1 unsaved change':count+' unsaved changes';
if(bar)bar.classList.toggle('show',count>0);
}
function trackForm(f){
F=f;if(!F)return;
controls().forEach(function(el){el._wcBase=snap(el);});
F.addEventListener('input',recount);F.addEventListener('change',recount);
F.addEventListener('submit',function(){count=0;ss(location.hash||'#config');});
var d=byId('save-discard');
if(d)d.addEventListener('click',function(){
controls().forEach(function(el){if(snap(el)===el._wcBase)return;
var t=(el.type||'').toLowerCase();
if(t==='checkbox'||t==='radio')el.checked=el._wcBase==='1';
else if(el.tagName==='SELECT')el.selectedIndex=+el._wcBase;
else el.value=el._wcBase;});
themeSelect(byId('theme-in').value,false);recount();pickSync();});
}
W.addEventListener('beforeunload',function(e){if(count>0){e.preventDefault();e.returnValue='';}});

/* Public key chip: copies the whole key. */
W.copyKey=function(b){var k=b.getAttribute('data-key');
function done(){b.classList.add('copied');setTimeout(function(){b.classList.remove('copied');},1200);}
if(navigator.clipboard&&W.isSecureContext)navigator.clipboard.writeText(k).then(done);
else{var t=el('textarea');t.value=k;D.body.appendChild(t);t.select();try{D.execCommand('copy');done();}catch(e){}t.remove();}};

/* Theme picker. THEMES rows: [key, name, bg, panel, panelAlt, accent, light]. A pick
   previews on the page at once; Save applies it to the device. */
function themeSelect(k,preview){
var inp=byId('theme-in');if(!inp)return;inp.value=k;
all('#theme-grid .theme-card').forEach(function(c){c.classList.toggle('sel',c.getAttribute('data-k')===k);});
if(preview===false)return;
var t=null;(W.THEMES||[]).forEach(function(r){if(r[0]===k)t=r;});if(!t)return;
var r=D.documentElement.style,L=!!t[6];
r.setProperty('--bg',t[2]);r.setProperty('--panel',t[3]);r.setProperty('--panel-2',t[4]);r.setProperty('--panel-3',t[4]);
r.setProperty('--input',t[4]);r.setProperty('--accent',t[5]);r.setProperty('--line-hi',t[5]);
r.setProperty('--text',L?'#1e242c':'#f3f6fa');r.setProperty('--dim',L?'#5e6876':'#b7c0cc');
r.setProperty('--line',L?'#c2c9d0':'#3a4150');r.setProperty('--on-accent',L?'#ffffff':'#080d14');
r.colorScheme=L?'light':'dark';
}
function buildThemes(){
var grid=byId('theme-grid'),fbox=byId('theme-filter'),cnt=byId('theme-count');if(!grid)return;
function build(){
grid.textContent='';var f=(fbox.value||'').trim().toLowerCase(),shown=0;
(W.THEMES||[]).forEach(function(t){
if(f&&t[1].toLowerCase().indexOf(f)<0)return;shown++;
var c=el('button','theme-card');c.type='button';c.setAttribute('data-k',t[0]);
var sw=el('span','theme-sws');[t[2],t[4],t[5]].forEach(function(col){var s=el('span','theme-sw');s.style.background=col;sw.appendChild(s);});
c.appendChild(sw);c.appendChild(el('span','theme-name',t[1]));
c.addEventListener('click',function(){themeSelect(t[0]);recount();});
grid.appendChild(c);});
cnt.textContent=shown+' of '+(W.THEMES||[]).length;
themeSelect(byId('theme-in').value,false);
}
fbox.addEventListener('input',build);build();
}

/* Charts: a canvas per chart, lines over a grid, newest on the right. */
function drawChart(cv,series,lo,hi,unit){
if(!cv)return;var dpr=W.devicePixelRatio||1,w=cv.clientWidth,h=cv.clientHeight;
cv.width=w*dpr;cv.height=h*dpr;var g=cv.getContext('2d');g.scale(dpr,dpr);
var cs=getComputedStyle(D.documentElement),line=cs.getPropertyValue('--line').trim(),dim=cs.getPropertyValue('--dim').trim();
var padL=38,padR=8,padT=8,padB=14,pw=w-padL-padR,ph=h-padT-padB;
g.font='10px monospace';g.fillStyle=dim;g.strokeStyle=line;g.lineWidth=1;
for(var i=0;i<=4;i++){var y=padT+ph*i/4,v=hi-(hi-lo)*i/4;
g.beginPath();g.moveTo(padL,y);g.lineTo(w-padR,y);g.stroke();g.fillText(Math.round(v)+unit,2,y+3);}
series.forEach(function(s){var d=s.d||[];if(!d.length)return;
g.strokeStyle=s.c;g.lineWidth=2;g.beginPath();
var n=60,off=n-d.length;
d.forEach(function(v,i){var x=padL+pw*(off+i)/(n-1),y=padT+ph*(1-(Math.max(lo,Math.min(hi,v))-lo)/(hi-lo));
if(i)g.lineTo(x,y);else g.moveTo(x,y);});g.stroke();});
}
function stats(d){if(!d||!d.length)return '-';var s=0,mn=d[0],mx=d[0];
d.forEach(function(v){s+=v;if(v<mn)mn=v;if(v>mx)mx=v;});
return 'avg '+(s/d.length).toFixed(1)+' min '+mn.toFixed(1)+' max '+mx.toFixed(1);}

/* Live */
var liveTimer=null,liveData=null;
function liveDraw(){var j=liveData;if(!j)return;
drawChart(byId('cv-util'),[{d:j.ch,c:'#67d8ff'},{d:j.air,c:'#ffd56b'}],0,100,'%');
drawChart(byId('cv-sig'),[{d:j.snr,c:'#9ceadf'}],-20,20,'');
drawChart(byId('cv-rssi'),[{d:j.rssi,c:'#f7b46d'}],-130,-30,'');}
function liveTick(){
api('/api/live').then(function(j){liveData=j;var s=j.s,box=byId('live-stats');box.textContent='';
[['Received',s.rx],['Sent',s.tx],['Errors',s.err],['Flood in / out',s.frx+' / '+s.ftx],
['Direct in / out',s.drx+' / '+s.dtx],['Noise floor',s.nf+' dBm'],['Last RSSI',s.rssi+' dBm'],['Last SNR',s.snr+' dB'],
['Air time TX',(s.txair/1000).toFixed(1)+' s'],['Air time RX',(s.rxair/1000).toFixed(1)+' s']].forEach(function(p){
var c=el('div','stat');c.appendChild(el('span','',p[0]));c.appendChild(el('b','',String(p[1])));box.appendChild(c);});
byId('st-util').textContent='ChUtil '+stats(j.ch);byId('st-sig').textContent='SNR '+stats(j.snr);
byId('st-rssi').textContent='RSSI '+stats(j.rssi);liveDraw();
var hl=byId('live-heard');hl.textContent='';
if(!j.h.length)hl.appendChild(el('div','empty','Nothing heard yet.'));
j.h.forEach(function(n){var r=el('div','list-row');r.appendChild(el('span','',n.n+(n.a?'':' (not added)')));
r.appendChild(el('span','sub',typeName(n.t)+' · '+hopsText(n.hp)+' · '+ago(n.ago)));hl.appendChild(r);});
}).catch(function(){});}
pages.live={show:function(){liveTick();if(!liveTimer)liveTimer=setInterval(liveTick,2000);},
hide:function(){clearInterval(liveTimer);liveTimer=null;}};
W.addEventListener('resize',liveDraw);

/* Chat */
var chat={k:null,timer:null,sig:''};
function chatThreads(){
return api('/api/threads').then(function(list){
var sel=byId('chat-sel'),cur=chat.k;sel.textContent='';
list.forEach(function(t){var o=el('option','',(t.c?'# ':t.x?'> ':'@ ')+t.n+(t.u?' ('+t.u+')':''));o.value=t.k;sel.appendChild(o);});
if(cur&&!list.some(function(t){return t.k===cur;})){var o=el('option','','@ '+(chat.name||cur));o.value=cur;sel.appendChild(o);}
if(!cur&&list.length)cur=list[0].k;chat.k=cur;if(cur)sel.value=cur;});
}
function chatMsgs(){
if(!chat.k)return;
var feed=byId('chat-feed'),k=chat.k;
api('/api/msgs?k='+encodeURIComponent(k)).then(function(j){
if(k!==chat.k)return;
byId('chat-cap').setAttribute('data-cap',j.cap);byId('chat-text').maxLength=j.cap;chatCount();
var sig=k+':'+j.m.map(function(m){return m.q+'/'+m.a+'/'+(m.r||0)+'/'+(m.x||[]).join('/');}).join(',');
if(sig===chat.sig)return;chat.sig=sig;
var atEnd=feed.scrollTop+feed.clientHeight>=feed.scrollHeight-30;feed.textContent='';
if(!j.m.length)feed.appendChild(el('div','chat-sys','No messages yet.'));
j.m.forEach(function(m){var c=el('div','chat-msg'+(m.o?' mine':''));
var who=el('div','chat-who');var b=el('b','',m.o?'me':(m.s||'?'));who.appendChild(b);
who.appendChild(D.createTextNode(' '+(m.ts?new Date(m.ts*1000).toLocaleString():'')));
if(m.o){var a=el('span','ack'+(m.a===2?' ack-ok':m.a===3?' ack-bad':''),m.a===2?'✓':m.a===3?'✗':m.a===1?'…':'');who.appendChild(a);}
if(m.o&&m.r){var rp=el('span','rpt',' ↻'+m.r);var more=m.r-(m.rn||[]).length;rp.title='Repeaters heard: '+(m.rn||[]).join(', ')+(more>0?' and '+more+' more':'');who.appendChild(rp);}
if(m.h>0&&!m.o)who.appendChild(D.createTextNode(' · '+hopsText(m.h)));
c.appendChild(who);c.appendChild(el('div','chat-body',m.t));
if(m.x)c.appendChild(el('div','chat-react',m.x.map(function(r){return r[1]>1?r[0]+' '+r[1]:r[0];}).join('  ')));
feed.appendChild(c);});
if(atEnd||chat.shown!==k)feed.scrollTop=feed.scrollHeight;chat.shown=k;
}).catch(function(){});
}
function chatCount(){var t=byId('chat-text'),c=byId('chat-cap');
var n=new TextEncoder().encode(t.value).length,cap=+c.getAttribute('data-cap')||0;
c.textContent=n+' / '+cap+' bytes';c.classList.toggle('bad-text',cap&&n>cap);}
function chatTick(){chatThreads().then(chatMsgs).catch(function(){});}
W.openChat=function(k,name){chat.k=k;chat.name=name;chat.sig='';go('chat');};
pages.chat={show:function(){chatTick();if(!chat.timer)chat.timer=setInterval(chatTick,3000);},
hide:function(){clearInterval(chat.timer);chat.timer=null;}};
function chatInit(){
var sel=byId('chat-sel');if(!sel)return;
sel.addEventListener('change',function(){chat.k=sel.value;chat.sig='';chatMsgs();});
var t=byId('chat-text'),st=byId('chat-status');
t.addEventListener('input',chatCount);
t.addEventListener('keydown',function(e){if(e.key==='Enter'&&!e.shiftKey){e.preventDefault();byId('chat-send').click();}});
byId('chat-send').addEventListener('click',function(){
var v=t.value.trim();if(!v||!chat.k)return;st.textContent='Sending…';
api('/api/send',{k:chat.k,t:v}).then(function(){t.value='';chatCount();st.textContent='';chat.sig='';chatMsgs();})
.catch(function(e){st.textContent='Not sent: '+e.message;});});
}

/* Nodes */
var nodes={d:null,map:null,layer:null};
function nodesRender(){
var j=nodes.d;if(!j)return;var q=(byId('nf-q').value||'').trim().toLowerCase();
var want={};all('.nf-type').forEach(function(c){want[c.value]=c.checked;});
var fav=byId('nf-fav').checked,loc=byId('nf-loc').checked,heard=byId('nf-heard').checked;
var list=j.c.concat(heard?j.h:[]).filter(function(n){
if(!want[n.t>=1&&n.t<=4?n.t:0])return false;if(fav&&!n.f)return false;if(loc&&!(n.lat||n.lon))return false;
if(q&&n.n.toLowerCase().indexOf(q)<0&&n.k.indexOf(q)<0)return false;return true;});
list.sort(function(a,b){return (a.ago==null?1e12:a.ago)-(b.ago==null?1e12:b.ago);});
var box=byId('node-list');box.textContent='';byId('node-count').textContent=list.length+' shown';
if(!list.length)box.appendChild(el('div','empty','No nodes match.'));
list.slice(0,200).forEach(function(n){
var c=el('div','node-card'),hd=el('div','node-head'),left=el('div');
var tt=el('div','node-title',n.n||n.k);if(n.f)tt.appendChild(el('span','fav-tag','★'));left.appendChild(tt);
left.appendChild(el('div','node-meta',typeName(n.t)+' · '+n.k+' · '+hopsText(n.hp)+(n.ago!=null?' · heard '+ago(n.ago)+' ago':'')));
if(n.lat||n.lon)left.appendChild(el('div','node-meta',(n.lat/1e6).toFixed(5)+', '+(n.lon/1e6).toFixed(5)));
hd.appendChild(left);
if(n.a&&(n.t===1||n.t===3)){var b=el('button','btn-2 fav-btn','Message');b.type='button';
b.addEventListener('click',function(){W.openChat('d'+n.k,n.n);});hd.appendChild(b);}
if(!n.a)hd.appendChild(el('span','chip','not added'));
c.appendChild(hd);box.appendChild(c);});
mapDraw(list);
}
function mapDraw(list){
if(!nodes.map||!W.L)return;var L=W.L;
if(nodes.layer)nodes.layer.remove();nodes.layer=L.layerGroup().addTo(nodes.map);
var pts=[],acc=getComputedStyle(D.documentElement).getPropertyValue('--accent').trim()||'#de5073';
list.forEach(function(n){if(!(n.lat||n.lon))return;var ll=[n.lat/1e6,n.lon/1e6];pts.push(ll);
L.circleMarker(ll,{radius:6,color:acc,weight:2,fillOpacity:.6}).bindTooltip(n.n||n.k).addTo(nodes.layer);});
var s=nodes.d&&nodes.d.self;
if(s&&(s.lat||s.lon)){var me=[s.lat/1e6,s.lon/1e6];pts.push(me);
L.circleMarker(me,{radius:7,color:'#4ad16b',weight:3,fillOpacity:.9}).bindTooltip('This node').addTo(nodes.layer);}
if(pts.length&&!nodes.fitted){nodes.map.fitBounds(pts,{maxZoom:13,padding:[20,20]});nodes.fitted=true;}
}
/* Leaflet, fetched by the browser the first time a map is wanted. A failed load
   is forgotten, so opening the map again tries again. */
var leaf=null;
function leafLoad(){
if(leaf)return leaf;
return leaf=new Promise(function(ok,no){
var css=el('link');css.rel='stylesheet';css.href='https://unpkg.com/leaflet@1.9.4/dist/leaflet.css';D.head.appendChild(css);
var s=el('script');s.src='https://unpkg.com/leaflet@1.9.4/dist/leaflet.js';
s.onload=function(){ok(W.L);};s.onerror=function(){leaf=null;css.remove();s.remove();no();};D.head.appendChild(s);});
}
function leafMap(id){
var L=W.L,m=L.map(id,{zoomControl:true}).setView([20,0],2);
L.tileLayer('https://{s}.tile.openstreetmap.org/{z}/{x}/{y}.png',{maxZoom:18,
attribution:'&copy; OpenStreetMap contributors'}).addTo(m);return m;
}
function leafFail(note){note.hidden=false;note.textContent='The map needs internet access; it could not load.';}
function mapInit(){
if(nodes.map)return;var note=byId('map-note');
leafLoad().then(function(){if(nodes.map)return;nodes.map=leafMap('node-map');note.hidden=true;nodesRender();},
function(){leafFail(note);});
}

/* Manual position picker: a tap or a dragged pin fills the two fields, and
   typing in them moves the pin. Nothing is stored until Save. */
var pick={map:null,pin:null};
function pickField(n){return D.querySelector('#cfg-form input[name='+n+']');}
function pickRead(){
var a=pickField('mlat').value.trim(),o=pickField('mlon').value.trim();if(!a||!o)return null;
a=+a;o=+o;return a>=-90&&a<=90&&o>=-180&&o<=180?[a,o]:null;
}
function pickSet(ll){
ll=ll.wrap();var a=pickField('mlat'),o=pickField('mlon');
a.value=ll.lat.toFixed(6);o.value=ll.lng.toFixed(6);
pickSync();a.dispatchEvent(new Event('input',{bubbles:true}));
}
function pickSync(){
if(!pick.map)return;var p=pickRead();
if(!p){if(pick.pin){pick.pin.remove();pick.pin=null;}return;}
if(pick.pin){pick.pin.setLatLng(p);return;}
pick.pin=W.L.marker(p,{draggable:true}).addTo(pick.map);
pick.pin.on('dragend',function(){pickSet(pick.pin.getLatLng());});
}
function pickOpen(){
var note=byId('pick-note');note.hidden=false;note.textContent='Loading the map…';
leafLoad().then(function(){
note.textContent='Tap the map or drag the pin, then Save.';
if(!pick.map){pick.map=leafMap('pick-map');pick.map.on('click',function(e){pickSet(e.latlng);});}
pick.map.invalidateSize();pickSync();
var p=pickRead();if(p){pick.map.setView(p,13);return;}
/* Nothing entered yet: start where the device last knew it was. */
api('/api/nodes').then(function(j){var s=j.self;
if(s&&(s.lat||s.lon)&&!pickRead())pick.map.setView([s.lat/1e6,s.lon/1e6],13);}).catch(function(){});
},function(){leafFail(note);});
}
function pickInit(){
var b=byId('pick-go'),box=byId('pick-box');if(!b)return;
b.addEventListener('click',function(){box.hidden=!box.hidden;
b.setAttribute('aria-expanded',String(!box.hidden));b.textContent=box.hidden?'Pick on map':'Hide map';
if(!box.hidden)pickOpen();});
['mlat','mlon'].forEach(function(n){pickField(n).addEventListener('change',function(){
pickSync();var p=pickRead();if(p&&pick.map)pick.map.panTo(p);});});
}
function nodesLoad(){api('/api/nodes').then(function(j){nodes.d=j;nodesRender();}).catch(function(){});}
pages.map={show:function(){nodesLoad();mapInit();if(nodes.map)setTimeout(function(){nodes.map.invalidateSize();},50);}};
function nodesInit(){
if(!byId('node-list'))return;
all('#tab-map .node-filters input,#nf-q').forEach(function(i){i.addEventListener('input',nodesRender);i.addEventListener('change',nodesRender);});
byId('node-refresh').addEventListener('click',nodesLoad);
}

/* Channels: saved one at a time through /api/channels, apart from the form. */
var chan={list:[],max:0,at:-1,cur:null},CKIND=['Public','Hashtag','Private'];
function chanSay(t,bad){var s=byId('ch-status');s.textContent=t||'';s.style.color=bad?'var(--bad)':'';}
function chanLoad(){
return api('/api/channels').then(function(j){
chan.list=j.c;chan.max=j.max;var box=byId('ch-list');box.textContent='';
if(!j.c.length)box.appendChild(el('div','empty','No channels.'));
j.c.forEach(function(c){var r=el('div','list-row'),l=el('span');l.appendChild(el('div','',c.n));
l.appendChild(el('div','sub',CKIND[c.t]+(c.t===2?' · AES-'+c.b:'')));r.appendChild(l);
var b=el('button','btn-2','Edit');b.type='button';b.setAttribute('aria-label','Edit '+c.n);
b.addEventListener('click',function(){chanEdit(c);});r.appendChild(b);box.appendChild(r);});
byId('ch-add').disabled=j.c.length>=j.max;
}).catch(function(e){chanSay('The channels could not be read: '+e.message,true);});
}
function chanKind(){
var t=+byId('ch-type').value,keep=chan.cur&&chan.cur.t===2;
byId('ch-keyrow').hidden=t!==2;byId('ch-key').placeholder=keep?'Leave empty to keep the saved key':'16 or 32 bytes';
byId('ch-hint').textContent=t===0?'The standard MeshCore channel, with the key every device knows.':
t===1?'The key comes from the name: anyone using the same #name hears it.':
'Everyone on it needs the same key. '+(keep?'The saved key is not shown here; it is on the device, in the channel editor.':'Copy a generated key before saving: it is not shown here again.');
}
function chanEdit(c){
chan.cur=c;chan.at=c?c.i:-1;chanSay('');
byId('ch-title').textContent=c?'Edit '+c.n:'New channel';
byId('ch-type').value=String(c?c.t:1);byId('ch-name').value=c?c.n:'';byId('ch-key').value='';
byId('ch-del').hidden=!c||chan.list.length<2;chanKind();
byId('ch-edit').hidden=false;byId('ch-name').focus();
}
function chanClose(){byId('ch-edit').hidden=true;byId('ch-key').value='';chan.cur=null;}
function chanSend(p,done){
var bs=all('#ch-edit button');bs.forEach(function(b){b.disabled=true;});chanSay('Saving…');p.i=chan.at;
api('/api/channels',p).then(function(){chanClose();return chanLoad().then(function(){chanSay(done);});})
.catch(function(e){chanSay(e.message==='403'?'The page has expired; reload it.':e.message,true);})
.then(function(){bs.forEach(function(b){b.disabled=false;});});
}
function chanSave(){chanSend({t:byId('ch-type').value,n:byId('ch-name').value,k:byId('ch-type').value==='2'?byId('ch-key').value:''},'Channel saved.');}
function chanInit(){
if(!byId('ch-list'))return;
byId('ch-add').addEventListener('click',function(){chanEdit(null);});
byId('ch-cancel').addEventListener('click',function(){chanClose();chanSay('');});
byId('ch-type').addEventListener('change',function(){
/* A # name on another kind of channel would read as a hashtag. */
var n=byId('ch-name');if(this.value!=='1')n.value=n.value.replace(/^#+/,'');chanKind();});
byId('ch-gen').addEventListener('click',function(){
var k=new Uint8Array(16),s='';crypto.getRandomValues(k);k.forEach(function(x){s+=String.fromCharCode(x);});
byId('ch-key').value=btoa(s);byId('ch-key').select();});
byId('ch-save').addEventListener('click',chanSave);
byId('ch-del').addEventListener('click',function(){
if(confirm('Delete '+chan.cur.n+' and its messages?'))chanSend({del:1},'Channel deleted.');});
/* Enter here saves the channel, not the whole settings form. */
['ch-name','ch-key'].forEach(function(id){byId(id).addEventListener('keydown',function(e){
if(e.key==='Enter'){e.preventDefault();if(!byId('ch-save').disabled)chanSave();}});});
chanLoad();
}

/* Utilities */
var disc={timer:null,until:0};
function discPoll(){
api('/api/discover').then(function(j){var box=byId('disc-list');box.textContent='';
if(!j.r.length)box.appendChild(el('div','empty',Date.now()<disc.until?'Listening…':'No replies.'));
j.r.forEach(function(r){var row=el('div','list-row');row.appendChild(el('span','',(r.n||r.k)+' · '+typeName(r.t)));
row.appendChild(el('span','sub','them '+r.them.toFixed(1)+' dB / us '+r.us.toFixed(1)+' dB'));box.appendChild(row);});
if(Date.now()>=disc.until){clearInterval(disc.timer);disc.timer=null;byId('disc-go').disabled=false;
byId('disc-status').textContent=j.r.length+' repl'+(j.r.length===1?'y':'ies')+'.';}
}).catch(function(){});
}
function utilsInit(){
if(!byId('tab-utils'))return;
all('[data-advert]').forEach(function(b){b.addEventListener('click',function(){var st=byId('advert-status');st.textContent='Sending…';
api('/api/advert',{f:b.getAttribute('data-advert')}).then(function(){st.textContent=(b.getAttribute('data-advert')==='1'?'Flood':'Zero-hop')+' advert sent.';})
.catch(function(e){st.textContent='Not sent: '+e.message;});});});
byId('disc-go').addEventListener('click',function(){var b=this;b.disabled=true;byId('disc-status').textContent='Listening for 12 s…';
api('/api/discover',{go:1}).then(function(){disc.until=Date.now()+12000;discPoll();if(!disc.timer)disc.timer=setInterval(discPoll,1000);})
.catch(function(e){b.disabled=false;byId('disc-status').textContent='Could not start: '+e.message;});});
byId('reboot-go').addEventListener('click',function(){if(!confirm('Restart the device now?'))return;
api('/api/reboot',{go:1}).then(function(){byId('reboot-status').textContent='Restarting. Reload this page in a minute.';})
.catch(function(e){byId('reboot-status').textContent='Failed: '+e.message;});});
}

D.addEventListener('DOMContentLoaded',function(){
var c=byId('scrim');if(c)c.addEventListener('click',W.appCloseSheets);
buildSectionNav();buildThemes();chatInit();nodesInit();pickInit();chanInit();utilsInit();
trackForm(byId('cfg-form'));
restoreLocation();spy();
});
})();
)JS";
