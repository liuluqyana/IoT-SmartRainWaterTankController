const $ = id => document.getElementById(id);
let current = {mode:0,m1:0,m2:0};
let controlsBusy = false;
function pctLabel(v){return Number(v).toFixed(1)+'%'}
function tankClass(v){return v>=90?'full':v>=80?'warning':''}
function updateTank(n,d,stale){
 const pct=d['l'+n], v=d['valve'+n]===1 || d['valve'+n]===true;
 const valid=pct!==null && pct!==undefined && Number.isFinite(Number(pct));
 const p=valid?Math.max(0,Math.min(100,Number(pct))):0;
 const state=valid?tankClass(p):'error';
 const tank=$('tank'+n);tank.className='tank '+state;
 $('water'+n).style.height=valid?p+'%':'0%';
 $('percent'+n).textContent=valid?pctLabel(p):'ERR';
 $('l'+n).textContent=valid?pctLabel(p):'Sensor error';
 $('h'+n).textContent=valid && d['h'+n]!=null?d['h'+n]+' cm':'—';
 $('vol'+n).textContent=valid && d['vol'+n]!=null?d['vol'+n]+' ml':'—';
 $('sensor'+n).textContent=valid?'Valid':'Tidak valid';
 const status=!valid?'SENSOR ERROR':p>=90?'PENUH ≥90%':p>=80?'PERINGATAN ≥80%':'NORMAL';
 $('chip'+n).textContent=status;$('chip'+n).className='chip '+state;
 $('v'+n).textContent=stale?'DATA LAMA':v?'BUKA':'TUTUP';
 $('v'+n).className=stale?'':v?'on':'off';
 $('badge'+n).textContent=stale?'Belum terkonfirmasi':v?'Relay ON':'Relay OFF';
 $('badge'+n).className='chip '+(stale?'error':v?'':'error');
 // Bubble hanya muncul ketika valve diperintahkan buka dan data terkini valid.
 const filling=valid && !stale && v && p<90;
 tank.classList.toggle('filling',filling);
 $('fill'+n).textContent=!valid?'Sensor tidak valid':stale?'Data tidak terbaru':filling?'● Sedang mengisi':p>=90?'Batas penuh tercapai':'Monitoring level air';
 $('fill'+n).className='filling-note'+(filling?' active':'');
}
async function toggle(key){
 if(controlsBusy)return;
 controlsBusy=true;
 for(const id of ['bm','b1','b2'])$(id).disabled=true;
 try{
  const r=await fetch('/api/control',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({[key]:current[key]?0:1})});
  if(!r.ok)throw new Error('HTTP '+r.status);
  // Biarkan status aktual tetap diperbarui dari /api/status.
  await tick();
 }catch(e){$('statusText').textContent='Perintah kontrol gagal: '+e.message}
 finally{controlsBusy=false;for(const id of ['bm','b1','b2'])$(id).disabled=false}
}
let inFlight=false;
async function tick(){
 if(inFlight)return;
 inFlight=true;
 try{
  const response=await fetch('/api/status',{cache:'no-store'});
  if(!response.ok)throw new Error('HTTP '+response.status);
  const d=await response.json();
  current={...current,...d};
  const age=d.age;
  const stale=(age===null || age===undefined || age>10 || !d.status);
  $('liveLabel').textContent=stale?'Data belum terbaru':'Data sensor aktif';
  $('liveDot').className=stale?'dot err':'dot';
  $('statusText').textContent=d.status||'Menunggu data sensor dari ESP32';
  $('modeView').textContent=d.mode===undefined?'—':d.mode?'MANUAL':'AUTO';
  $('valveSummary').textContent=stale?'Menunggu sinkron':`V1 ${d.valve1?'ON':'OFF'} • V2 ${d.valve2?'ON':'OFF'}`;
  $('ageView').textContent=age===null||age===undefined?'—':Number(age).toFixed(1)+' detik';
  updateTank(1,d,stale);updateTank(2,d,stale);
  $('bm').textContent=d.mode?'MANUAL':'AUTO';$('bm').className=d.mode?'button-manual':'';
  $('b1').textContent=d.m1?'ON':'OFF';$('b1').className=d.m1?'button-on':'button-off';
  $('b2').textContent=d.m2?'ON':'OFF';$('b2').className=d.m2?'button-on':'button-off';
 }catch(e){
  $('liveLabel').textContent='Koneksi Flask terputus';$('liveDot').className='dot err';
  $('statusText').textContent='Gagal mengambil data: '+e.message;
  for(const n of [1,2]){$('tank'+n).classList.remove('filling');$('fill'+n).textContent='Komunikasi terputus'}
 }finally{inFlight=false}
}
setInterval(tick,2000);tick();
