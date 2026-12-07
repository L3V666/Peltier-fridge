"use strict";
const $ = id => document.getElementById(id);
const samples = [];
let state = null, connected = false, busy = false, settingTarget = false, toastTimer;
const steps = new TargetSteps(controls, () => { void poll(); }, toast);
const formatTemp = v => Number.isFinite(v) ? v.toFixed(1).replace('.', ',') : '—';
function controls() {
  const canStep = connected && !settingTarget && Number.isFinite(state?.target);
  const ready = canStep && !busy && !steps.pending;
  // Keep the +/- buttons clickable during network requests. The ESP32 clamps limits.
  $('targetMinus').disabled = !canStep;
  $('targetPlus').disabled = !canStep;
  $('editTarget').disabled = !ready;
  $('targetForm').querySelector('button').disabled = !ready;
  $('targetInput').disabled = !ready;
}
function render() {
  $('airValue').textContent = connected ? formatTemp(state?.air) : '—';
  $('targetValue').textContent = connected ? formatTemp(state?.target) : '—';
  $('connection').textContent = !connected ? 'Нет связи с холодильником' : !Number.isFinite(state?.air) ? 'Температура пока недоступна' : '';
  controls();
}
function toast(text) {
  $('toast').textContent = text;
  $('toast').className = 'toast show error';
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => $('toast').className = 'toast', 3500);
}
async function readState() {
  try {
    const r = await fetch('/api/state', {cache:'no-store'});
    if (!r.ok) throw new Error('HTTP '+r.status);
    state = await r.json(); connected = true;
    samples.push({air:state.air, target:state.target});
    if (samples.length > 180) samples.shift();
    drawChart();
  } catch (e) { connected = false; }
  render();
}
async function poll() {
  if (busy || steps.pending) return;
  busy = true;
  try { await readState(); } finally { busy = false; controls(); }
}
async function setTarget(v) {
  if (!connected || busy || steps.pending || !Number.isFinite(state?.target)) return;
  if (!Number.isFinite(v) || v < 0 || v > 40) return toast('Допустимая температура: 0–40 °C');
  steps.reset(); settingTarget = true; busy = true; controls();
  try {
    const r = await fetch('/api/target', {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body:new URLSearchParams({value:v.toFixed(1)})});
    const j = await r.json();
    if (!r.ok || !j.ok) throw new Error(j.error || 'Не удалось изменить температуру');
    $('targetForm').hidden = true;
    await readState();
  } catch(e) { toast(e.message || 'Ошибка соединения'); await readState(); }
  finally { settingTarget = false; busy = false; controls(); }
}
$('targetMinus').addEventListener('click', () => steps.press(-1));
$('targetPlus').addEventListener('click', () => steps.press(1));
$('editTarget').addEventListener('click', () => {
  const form = $('targetForm'); form.hidden = !form.hidden;
  if (!form.hidden) { $('targetInput').value = state.target.toFixed(1); $('targetInput').focus(); }
});
$('targetForm').addEventListener('submit', e => {
  e.preventDefault(); const raw = $('targetInput').value.trim();
  if (raw === '') return toast('Введите температуру');
  setTarget(Number(raw.replace(',', '.')));
});
function drawChart() {
  const canvas = $('temperatureChart');
  const rect = canvas.getBoundingClientRect();
  if (!rect.width || !rect.height) return;
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  canvas.width = Math.round(rect.width * dpr);
  canvas.height = Math.round(rect.height * dpr);
  const ctx = canvas.getContext('2d');
  ctx.scale(dpr,dpr);
  const w = rect.width, h = rect.height;
  ctx.clearRect(0,0,w,h);
  const left=36, top=14, right=w-10, bottom=h-29;
  const actual = samples.flatMap(x => [x.air,x.target]).filter(Number.isFinite);
  const min = actual.length ? Math.floor((Math.min(...actual)-2)/5)*5 : 0;
  const max = actual.length ? Math.ceil((Math.max(...actual)+2)/5)*5 : 30;
  const lo = min === max ? min - 5 : min, hi = min === max ? max + 5 : max;
  const fy = t => top + (hi-t)/(hi-lo)*(bottom-top);
  ctx.font = '10px system-ui'; ctx.textAlign='right';
  for(let i=0;i<5;i++) {
    const y = top + (bottom-top)*i/4;
    ctx.strokeStyle='#314155';ctx.lineWidth=.6;
    ctx.beginPath();ctx.moveTo(left,y);ctx.lineTo(right,y);ctx.stroke();
    ctx.fillStyle='#849ab4'; ctx.fillText((hi-(hi-lo)*i/4).toFixed(0)+'°',left-8,y+3);
  }
  ctx.fillStyle='#849ab4'; ctx.textAlign='left'; ctx.fillText('Ранее',left,bottom+18);
  ctx.textAlign='right';ctx.fillText('Сейчас',right,bottom+18);
  const colors = {air:'#57d9f9',target:'#ab9fff'};
  Object.keys(colors).forEach(key => {
    ctx.strokeStyle=colors[key];ctx.lineWidth=2;ctx.lineJoin='round';ctx.lineCap='round';
    if(key==='target') ctx.setLineDash([6,5]); else ctx.setLineDash([]);
    ctx.beginPath();let drawing=false;
    samples.forEach((s,i)=>{
      const val=s[key];
      if(!Number.isFinite(val)) {drawing=false;return;}
      const x=left+(samples.length>1 ? i/(samples.length-1):0)*(right-left), y=fy(val);
      if (!drawing) {ctx.moveTo(x,y);drawing=true;} else ctx.lineTo(x,y);
    });
    ctx.stroke();ctx.setLineDash([]);
  });
}
window.addEventListener('resize', drawChart);
poll(); setInterval(poll, 1400);
drawChart();
