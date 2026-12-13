#pragma once

const char PAGE_START[] PROGMEM = R"HTML(<!doctype html>
<html lang="sv"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Fläktstyrning · Terrassvägen</title><style>
*{box-sizing:border-box}body{margin:0;background:#f6f5ef;color:#202e28;font:1rem/1.5 system-ui,sans-serif}
main{width:min(100%,62rem);margin:clamp(1rem,6vh,4rem) auto;padding:0 clamp(1rem,3vw,1.25rem)}
main:not(.developer) .dev-only{display:none}
.appbar{display:flex;align-items:center;justify-content:space-between}.appbar button{min-width:46px;font-family:monospace}
header{border-top:4px solid #285742;padding:1rem 0}header p{margin:0}
h1{font-size:clamp(2rem,8vw,3.8rem);line-height:1.1;margin:.3rem 0 .75rem}
#fans{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,18rem),1fr));gap:1.5rem;margin-top:.75rem}
section{border-top:1px solid #adb8ad;padding-top:.75rem}h2{font-size:1.4rem;margin:0;overflow-wrap:anywhere}
.mode{display:block;color:#285742;margin-top:.4rem}.status{margin:.25rem 0 .8rem}.controls{display:grid;grid-template-columns:repeat(6,minmax(0,1fr));gap:4px}
button{color:inherit;background:#fff;border:1px solid #86958a;border-radius:5px;min-height:46px;font:600 1.1rem system-ui;cursor:pointer}
button[aria-pressed=true]{color:white;background:#285742;border-color:#285742}
button:focus-visible,input:focus-visible{outline:3px solid #9a500b;outline-offset:2px}
.manual-note{margin:.5rem 0 .75rem;padding:.65rem .85rem;border-left:3px solid #99600f;background:#fbefd8;color:#4a3513}
#event-log{max-height:20rem;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere}
button:disabled{opacity:.55;cursor:default}aside{margin-top:1.4rem;font-size:.95rem}label{cursor:pointer}
</style><main><header><div class="appbar"><p>Terrassvägen</p><button id="developer" type="button" aria-label="Utvecklarläge" title="Utvecklarläge" aria-pressed="false">&lt;/&gt;</button></div><h1>Fläktstyrning</h1>
<p>Vid appstyrning väljer du hastighet här. Vid manuell styrning väljer du hastighet med vredet.</p></header>
<div id="fans">)HTML";

const char LOG_PANEL[] PROGMEM = R"HTML(<section class="dev-only" aria-labelledby="log-title">
<h2 id="log-title">Händelselogg</h2>
<p>Tid sedan start. De senaste 100 händelserna sparas tills styrenheten startas om.</p>
<pre id="event-log" tabindex="0">Läser loggen…</pre>
</section>)HTML";

const char PAGE_END[] PROGMEM = R"HTML(
<noscript>Aktivera JavaScript för att använda reglagen.</noscript></main>
<script>
const developerButton = document.querySelector('#developer');
const eventLog = document.querySelector('#event-log');
let logLoading = false;
async function refreshLog() {
  if (!eventLog || logLoading || document.hidden || developerButton.getAttribute('aria-pressed') !== 'true') return;
  logLoading = true;
  try {
    const response = await fetch('/api/log', {cache:'no-store'});
    if (!response.ok) throw Error();
    eventLog.textContent = (await response.text()) || 'Inga händelser än.';
  } catch {
    eventLog.textContent = 'Kan inte läsa loggen.';
  } finally {
    logLoading = false;
  }
}
if (eventLog) {
  setInterval(refreshLog, 5000);
  window.addEventListener('focus', refreshLog);
}
developerButton.onclick = () => {
  const enabled = document.querySelector('main').classList.toggle('developer');
  developerButton.setAttribute('aria-pressed', String(enabled));
  if (enabled) refreshLog();
};
async function requestSpeed(id, speed) {
  const options = {cache:'no-store', headers:{'X-Fan-Status':'2'}};
  if (speed !== undefined) {
    options.method = 'POST';
    options.body = new URLSearchParams({speed});
    options.headers['X-Fan-Control'] = '1';
  }
  const response = await fetch('/api/' + id, options);
  if (!response.ok && response.status !== 409) throw Error();
  const result = await response.text();
  if (!/^[0-5](,[01],[01](,[MA?])?)?$/.test(result)) throw Error();
  const [speedValue, high, appBranch, selector] = result.split(',');
  return {speed:Number(speedValue), high, appBranchEnabled:appBranch === '1', selector};
}
for (const section of document.querySelectorAll('#fans section')) {
  const controls = document.createElement('div');
  controls.className = 'controls';
  section.append(controls);
  const status = section.querySelector('[role=status]');
  const mode = document.createElement('strong');
  mode.className = 'mode';
  mode.textContent = 'Läser läge…';
  const relay = document.createElement('small');
  relay.className = 'dev-only';
  status.before(mode, relay);
  const notice = document.createElement('p');
  notice.className = 'manual-note';
  notice.hidden = true;
  notice.textContent = 'Vredet står i manuellt läge. Vrid det till appstyrning för att ändra hastigheten här.';
  controls.before(notice);
  let manual = false;
  let busy = false;
  async function update(speed) {
    if (busy || (manual && speed !== undefined)) return;
    busy = true;
    const buttons = Array.from(controls.children);
    for (const button of buttons) button.disabled = true;
    try {
      const {speed:confirmed, high, appBranchEnabled, selector} = await requestSpeed(section.id, speed);
      manual = selector === 'M';
      notice.hidden = !manual;
      if (manual) mode.textContent = 'Manuell styrning';
      else if (selector === 'A' || appBranchEnabled) mode.textContent = 'Appstyrning';
      else mode.textContent = 'Vredläge okänt';
      relay.textContent = 'Relä 8 · D8 ' + (high === undefined ? 'okänd' : high === '1' ? 'HIGH' : 'LOW');
      status.textContent = 'Senaste kommando · ' + (confirmed ? 'Hastighet ' + confirmed : 'Av');
      for (const button of buttons) button.setAttribute('aria-pressed', Number(button.value) === confirmed);
    } catch {
      mode.textContent = 'Vredläge okänt';
      relay.textContent = 'Relä 8 · D8 okänd';
      status.textContent = speed === undefined ? 'Kan inte nå styrenheten' : 'Kommandot kunde inte bekräftas';
      for (const button of buttons) button.removeAttribute('aria-pressed');
    } finally {
      for (const button of buttons) button.disabled = manual;
      busy = false;
    }
  }
  for (let speed = 0; speed <= 5; speed++) {
    const button = document.createElement('button');
    button.value = speed;
    button.textContent = speed || 'Av';
    button.onclick = () => update(speed);
    controls.append(button);
  }
  update();
  setInterval(() => { if (!document.hidden) update(); }, 10000);
  window.addEventListener('focus', () => update());
}
</script></html>)HTML";
