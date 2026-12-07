'use strict';
const $ = id => document.getElementById(id);
let state = null;
let toastTimer = null;
let isPolling = false, connected = false, settingTarget = false;
const steps = new TargetSteps(targetControls, () => { void poll(); }, msg => toast(msg, true));
function targetControls() {
  const canStep = connected && !settingTarget && Number.isFinite(state?.target);
  $('targetMinus').disabled = !canStep;
  $('targetPlus').disabled = !canStep;
  $('targetInput').disabled = !canStep || steps.pending;
  $('saveTarget').disabled = !canStep || steps.pending;
}
const samples = [];

function toast(text, error = false) {
  const box = $('toast');
  box.textContent = text;
  box.className = `toast show${error ? ' error' : ''}`;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => box.className = 'toast', 3600);
}
function showTemp(value) { return Number.isFinite(value) ? Number(value).toFixed(1) : '—'; }
function setConnected(ok) {
  connected = ok; targetControls();
  $('connDot').classList.toggle('online', ok);
  $('connection').textContent = ok ? 'ESP32 подключена' : 'Нет связи с ESP32';
}
function stateLabel(status) {
  return ({OFF:'Выключено',READY:'Ожидание',COOLING:'Охлаждение',SENSOR_ERROR:'Ошибка датчика',COLD_LIMIT:'Предел COLD',PWM_ERROR:'Ошибка ШИМ'})[status] || status;
}
function render(s) {
  $('airValue').textContent = showTemp(s.air);
  $('coldValue').textContent = showTemp(s.cold);
  $('targetValue').textContent = showTemp(s.target);
  $('pwmValue').textContent = s.pwm;
  $('pwmBar').style.width = `${s.pwm}%`;
  const pill = $('systemState');
  pill.textContent = stateLabel(s.status);
  pill.className = 'state-pill' + (s.status === 'COOLING' ? ' cooling' : ['SENSOR_ERROR','PWM_ERROR','COLD_LIMIT'].includes(s.status) ? ' problem' : '');
  $('modeBadge').textContent = s.mode === 'pi' ? 'PI' : 'MANUAL';
  $('piMode').classList.toggle('selected', s.mode === 'pi');
  $('manualMode').classList.toggle('selected', s.mode === 'manual');
  $('manualBlock').hidden = s.mode !== 'manual';
  $('manualSlider').max = s.maxPwm;
  $('manualValue').textContent = `${s.manual}%`;
  if (document.activeElement !== $('manualSlider')) $('manualSlider').value = s.manual;
  if (document.activeElement !== $('targetInput')) $('targetInput').value = s.target === null ? '' : s.target.toFixed(1);
  targetControls();
  $('uptime').textContent = formatTime(s.uptime);
  $('lastSeen').textContent = `Последний ответ: ${new Date().toLocaleTimeString('ru-RU')}`;
}
function formatTime(seconds) {
  const h = Math.floor(seconds/3600), m = Math.floor(seconds/60)%60, s = seconds%60;
  return `${String(h).padStart(2,'0')}:${String(m).padStart(2,'0')}:${String(s).padStart(2,'0')}`;
}
async function poll() {
  if (isPolling || steps.pending) return;
  isPolling = true;
  try {
    const response = await fetch('/api/state', {cache:'no-store'});
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    state = await response.json();
    setConnected(true);
    render(state);
    samples.push({air:state.air, cold:state.cold, target:state.target});
    if (samples.length > 180) samples.shift();
    drawChart();
  } catch (error) {
    setConnected(false);
  } finally { isPolling = false; }
}
async function command(path, value) {
  try {
    const body = new URLSearchParams({value:String(value)});
    const response = await fetch(path, {method:'POST', headers:{'Content-Type':'application/x-www-form-urlencoded'}, body});
    const json = await response.json();
    if (!response.ok || !json.ok) throw new Error(json.error || `HTTP ${response.status}`);
    await poll();
  } catch (err) { toast(err.message || 'Ошибка соединения', true); }
}
$('saveTarget').addEventListener('click', () => {
  const v = Number($('targetInput').value.replace(',', '.'));
  if (!Number.isFinite(v) || v < 0 || v > 40 || $('targetInput').value.trim() === '') return toast('TARGET: от 0 до 40 °C',true);
  if (steps.pending || settingTarget || !connected) return;
  steps.reset(); settingTarget = true; targetControls();
  command('/api/target', v.toFixed(1)).finally(() => { settingTarget = false; targetControls(); });
});
$('targetInput').addEventListener('keydown', e => { if(e.key==='Enter'){e.preventDefault();$('saveTarget').click();} });
$('targetPlus').addEventListener('click', () => steps.press(1));
$('targetMinus').addEventListener('click', () => steps.press(-1));
targetControls();
$('piMode').addEventListener('click', () => command('/api/mode', 'pi'));
$('manualMode').addEventListener('click', () => command('/api/mode', 'manual'));
$('manualSlider').addEventListener('input', () => $('manualValue').textContent = `${$('manualSlider').value}%`);
$('saveManual').addEventListener('click', () => command('/api/pwm', $('manualSlider').value));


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
  const actual = samples.flatMap(x => [x.air,x.cold,x.target]).filter(Number.isFinite);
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
  const colors = {air:'#57d9f9',cold:'#68e0be',target:'#ab9fff'};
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
poll();
setInterval(poll, 1400);
drawChart();
