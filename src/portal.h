#pragma once
#include <Arduino.h>
const char html[] PROGMEM=R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Widget settings</title>
<style>
body{background:#0b1624;color:#e4edf7;font:16px system-ui;margin:24px auto;padding:0 16px;max-width:520px}
h1{letter-spacing:-1px}h2{margin:0 0 14px;font-size:19px;color:#65e9cf}
section{background:#142638;padding:20px;margin:14px 0;border-radius:18px}
label{display:block;margin:12px 0}select,input,button{font:inherit;accent-color:#65e9cf}
select,input:not([type=checkbox]){display:block;width:100%;box-sizing:border-box;border:1px solid #42596e;background:#0b1624;color:white;border-radius:8px;padding:10px;margin-top:6px}
small,p{color:#b4cadb}button{background:#65e9cf;border:none;color:#102134;border-radius:12px;width:100%;padding:15px;font-weight:bold}
fieldset{border:0;margin:0;padding:0;min-width:0}
:disabled{opacity:.65}#status{color:#65e9cf}#status.error{color:#ffb3ad}
</style>
<h1>Widget settings</h1>
<p>Saving restarts the display.</p>
<form method="post" action="/save" id="settings">
<fieldset disabled>
<input type="hidden" name="token">
<section><h2>Wi-Fi</h2>
<label>Nearby networks<select id="nearby"><option value="">Enter manually below</option></select></label>
<label>2.4 GHz network name<input required maxlength="32" name="ssid"></label>
<label>Password<input name="pass" type="password" autocomplete="new-password" maxlength="64" placeholder="Leave blank to keep saved password"></label>
<label><input type="checkbox" name="open"> Open network &middot; erase saved password</label>
</section>
<section><h2>Display</h2>
<label><input type="checkbox" name="Clock" checked> Clock</label>
<label><input type="checkbox" name="Weather"> Weather</label>
<label><input type="checkbox" name="Stock"> Stock</label>
<label><input type="checkbox" name="Network" checked> Network status</label>
<label>Screen on startup<select name="startup">
<option value="">First enabled screen</option>
<option>Clock</option><option>Weather</option><option>Stock</option><option value="Network">Network status</option>
</select></label>
<label>Time zone (POSIX)<input name="tz" required list="zones" maxlength="64" value="UTC0"></label>
<datalist id="zones"><option value="UTC0">UTC</option><option value="EST5EDT,M3.2.0,M11.1.0">New York</option><option value="PST8PDT,M3.2.0,M11.1.0">Los Angeles</option><option value="GMT0BST,M3.5.0/1,M10.5.0">London</option><option value="CET-1CEST,M3.5.0,M10.5.0/3">Paris</option><option value="IST-5:30">India</option><option value="JST-9">Tokyo</option></datalist>
</section>
<section><h2>Weather</h2>
<small>Open-Meteo uses coordinates. The name is a display label only.</small>
<label>Location name<input name="city" maxlength="24" value="London"></label>
<label>Latitude<input type="number" step="any" min="-90" max="90" required name="lat" value="51.5072"></label>
<label>Longitude<input type="number" step="any" min="-180" max="180" required name="lon" value="-0.1276"></label>
<label><input type="checkbox" name="fahrenheit"> Fahrenheit instead of Celsius</label>
</section>
<section><h2>Stock</h2>
<label>US ticker (USD)<input name="symbol" value="AAPL" maxlength="12" pattern="[A-Za-z0-9.\-]+"></label>
<label>Finnhub API key<input type="password" name="key" maxlength="64" autocomplete="new-password" placeholder="Leave blank to keep saved key"></label>
<label><input type="checkbox" name="clear"> Erase saved API key</label>
</section>
<p id="status" role="status" aria-live="polite">Loading settings...</p>
<button>Save and restart</button></fieldset></form>
<script>
const form=document.querySelector('form');
const nearby=document.querySelector('#nearby');
const field=name=>form.elements.namedItem(name);
const ssid=field('ssid'), stock=field('Stock'), key=field('key');
const panel=form.querySelector('fieldset'), feedback=document.querySelector('#status');
let saved='', hasKey=false;
function report(message,error=false){
 feedback.classList.toggle('error',error);
 feedback.textContent=message;
}
function validate(){
 const startup=field('startup');
 for(const option of startup.options){
   if(option.value)option.disabled=!field(option.value).checked;
 }
 if(startup.selectedOptions[0]?.disabled || startup.selectedIndex<0)startup.value='';
 field('pass').disabled=field('open').checked;
 key.disabled=field('clear').checked;
 field('symbol').required=stock.checked;
 if(ssid.value!==saved && !field('pass').disabled && !field('pass').value)
   return 'Enter the new network password or select Open network.';
 if(!['Clock','Weather','Stock','Network'].some(k=>field(k).checked))
   return 'Enable at least one screen.';
 if(stock.checked && key.disabled)
   return 'Disable Stock before erasing the API key.';
 if(stock.checked && !hasKey && !key.value.trim())
   return 'Enter a Finnhub API key to enable Stock.';
 for(const name of ['ssid','city','tz','pass','key']){
   const input=field(name);
   if(!input.disabled && new TextEncoder().encode(input.value).length>input.maxLength)
     return input.labels[0].textContent.trim()+' exceeds '+input.maxLength+' bytes.';
 }
 return '';
}
function update(){
 const message=validate();
 report(message,!!message);
 return !message;
}
form.oninput=update;
ssid.oninput=()=>nearby.value='';
nearby.onchange=()=>{if(nearby.value)ssid.value=nearby.value;update();};
fetch('/networks').then(r=>r.json()).then(names=>{
 for(const name of names)nearby.add(new Option(name,name));
}).catch(()=>nearby.disabled=true);
form.onsubmit=async event=>{
 event.preventDefault();
 if(panel.disabled || !update())return;
 field('symbol').value=field('symbol').value.toUpperCase();
 const body=new URLSearchParams(new FormData(form));
 panel.disabled=true;
 report('Saving...');
 try{
   const response=await fetch('/save',{method:'POST',body});
   const message=await response.text();
   if(!response.ok)panel.disabled=false;
   report(message,!response.ok);
 }catch{
   panel.disabled=false;
   report('Could not confirm the save. Check the display and reconnect if it restarted.',true);
 }
};
fetch('/settings').then(r=>r.json()).then(values=>{
 if(!values.token)throw Error();
 for(const [name,value] of Object.entries(values)){
   const input=field(name);
   if(!input)continue;
   if(input.type==='checkbox')input.checked=value;
   else input.value=value;
 }
 saved=ssid.value;
 hasKey=!!values.hasKey;
 panel.disabled=false;
 update();
}).catch(()=>report('Could not load settings. Check the device address and reload.',true));
</script></html>)HTML";
