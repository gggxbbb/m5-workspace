#pragma once
#include <Arduino.h>
static const char webPage[] PROGMEM=R"WEB(<!doctype html>
<html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Cardputer-Adv 设置</title>
<style>
:root{color-scheme:dark;--ink:#edf0e5;--muted:#b4bdaf;--line:#424b41;--accent:#d3ed9e;font:16px/1.45 system-ui,sans-serif;background:#161b17;color:var(--ink)}
*{box-sizing:border-box}body{max-width:66rem;margin:auto;padding:1rem clamp(1rem,4vw,3rem) 4rem}header{display:flex;gap:1rem;align-items:baseline;border-bottom:1px solid var(--line);padding:.6rem 0}h1{font-size:1.5rem;letter-spacing:-.04em;margin:.15rem 0}h2{font-size:1.12rem;margin:1.2rem 0 .6rem}nav{display:flex;gap:.35rem;overflow:auto;padding:.9rem 0}button,input,select{font:inherit;color:inherit;border:1px solid var(--line);background:#242b25;border-radius:5px;min-height:2.65rem;padding:.4rem .65rem}button{cursor:pointer}button[aria-current=true],button.primary{background:var(--accent);color:#1b2417}button:focus-visible,input:focus-visible,select:focus-visible{outline:2px solid var(--accent);outline-offset:2px}input:user-invalid{border-color:#f3a093}input[type=checkbox]{width:1.25rem;min-height:auto}label{display:grid;gap:.35rem;margin:.7rem 0;color:var(--muted)}input,select{min-width:0;width:100%}nav button{white-space:nowrap}main{max-width:44rem}fieldset{border:1px solid var(--line);border-radius:6px;margin:1rem 0;padding:.75rem 1rem}legend{padding:0 .3rem}#status{color:var(--accent);min-height:1.5em;margin:.45rem 0}.buttons{display:flex;flex-wrap:wrap;gap:.45rem;margin:.65rem 0}.grid{display:grid;grid-template:repeat(2,1fr)/repeat(2,1fr);background:#0c130f;padding:4px;gap:4px;width:min(100%,32rem);aspect-ratio:236/100}.grid button{overflow:hidden;text-align:left;touch-action:manipulation}.grid .active{border:2px solid var(--accent)}[hidden]{display:none!important}
</style><header><h1>Cardputer-Adv</h1><span>设备设置</span></header>
<p id="status" role="status"></p><form id="pair"><label>机身配对码<input name="code" inputmode="numeric" autocomplete="one-time-code" required pattern="[0-9]{6}" maxlength="6"></label><button class="primary">连接设备</button></form>
<nav id="tabs" aria-label="设置栏目"></nav><main id="main"></main>
<script>
'use strict';
const $=id=>document.getElementById(id),main=$('main'),statusEl=$('status');
let model,cfg,tab='桌面',pageIndex=0,selected='',dirty=false,remoteRevision=0;
function status(s){statusEl.textContent=s}
async function req(path,data){
 const opts=data===undefined?{}:{method:'POST',headers:{'Content-Type':'application/json','X-Cardputer':'1'},body:typeof data==='string'?data:JSON.stringify(data)};
 const res=await fetch(path,opts),out=await res.json();
 if(!res.ok){if(res.status===401){$('pair').hidden=false;main.replaceChildren();$('tabs').replaceChildren();model=null}throw Error(out.message)}
 return out
}
function run(fn){return async function(...args){try{await fn(...args)}catch(e){status(e.message)}}}
function el(tag,text,parent){const n=document.createElement(tag);if(text!==undefined)n.textContent=text;if(parent)parent.append(n);return n}
function button(parent,text,fn){const b=el('button',text,parent);b.type='button';b.addEventListener('click',run(fn));return b}
function buttons(parent){const row=el('div',undefined,parent);row.className='buttons';return row}
function visibility(parent,input){
 const toggle=button(parent,'显示本次输入',()=>{const show=input.type==='password';input.type=show?'text':'password';toggle.textContent=show?'隐藏本次输入':'显示本次输入';toggle.setAttribute('aria-pressed',String(show))});
 toggle.setAttribute('aria-pressed','false')
}
function field(parent,label,val,type,change,attrs={}){
 const wrap=el('label',label,parent),i=document.createElement('input');wrap.append(i);i.type=type;i.name=label;
 if(type==='checkbox')i.checked=val;else i.value=val??'';
 for(const [k,v] of Object.entries(attrs))i.setAttribute(k,v);
 i.oninput=()=>change(type==='checkbox'?i.checked:type==='number'?i.valueAsNumber:i.value);
 return i
}
function select(parent,label,choices,value,change){
 const wrap=el('label',label,parent),s=el('select',undefined,wrap);s.name=label;
 for(const [id,name] of choices){const o=el('option',name,s);o.value=id}s.value=value;s.onchange=()=>change(s.value);return s
}
function edited(){dirty=true;status('有待保存的改动')}
function uid(){const b=new Uint32Array(2);crypto.getRandomValues(b);return Array.from(b,n=>n.toString(16)).join('-')}
async function load(){
 const next=await req('/api');model=next;cfg=next.config;dirty=false;remoteRevision=cfg.revision;
 $('pair').hidden=true;pageIndex=Math.min(pageIndex,cfg.pages.length-1);status('');render()
}
$('pair').onsubmit=run(async e=>{e.preventDefault();await req('/pair',e.target.code.value);e.target.reset();await load()});
function render(){
 main.replaceChildren();const tabs=$('tabs');tabs.replaceChildren();
 for(const name of ['桌面','网络','显示与声音','Minecraft','DeepSeek','风扇','工具']){
  const b=button(tabs,name,()=>{tab=name;render()});b.setAttribute('aria-current',String(tab===name))
 }
 const title=el('h2',tab,main);title.id='section-title';
 const form=el('form',undefined,main);form.setAttribute('aria-labelledby',title.id);
 form.onsubmit=run(async e=>{e.preventDefault();await req('/save',{revision:cfg.revision,config:cfg});await load();status('设置已保存')});
 if(tab==='桌面')desktop(form);
 if(tab==='Minecraft')servers(form);
 if(tab==='风扇')presets(form);
 for(const f of model.fields.filter(f=>f.group===(tab==='桌面'?'桌面与按键':tab))){
  const a=f.kind===1?{min:f.min,max:f.max,step:f.key==='balanceWarn'?'any':1}:f.kind===0?{minlength:f.min,maxlength:f.max}:{};
  if(f.min>0 && f.kind!==2)a.required='';
  field(form,f.label,cfg.settings[f.key],['text','number','checkbox'][f.kind],v=>{cfg.settings[f.key]=v;edited()},a)
 }
 const row=buttons(form),save=el('button','保存设置',row);save.type='submit';save.className='primary';
 button(row,'重新加载',async()=>{if(!dirty||confirm('放弃当前改动？'))await load()});
 if(tab==='网络')network(main);
 if(tab==='DeepSeek')el('p',model.hasKey?'API 密钥已设置':'尚未设置 API 密钥',main);
 if(tab==='DeepSeek'&&model.direct){
  const f=el('form',undefined,main);const key=field(f,model.hasKey?'更换已设置的密钥':'API 密钥','','password',()=>{},{autocomplete:'off',maxlength:256});
  visibility(f,key);
  el('button','保存密钥',f);f.onsubmit=run(async e=>{e.preventDefault();if(!key.value&&!confirm('清除已保存的密钥？'))return;await secret('/key',{value:key.value});key.value=''})
 }
}
async function secret(path,obj){
 if(dirty)throw Error('请先保存或放弃表单改动');
 await req(path,{revision:cfg.revision,...obj});await load();status('操作已受理')
}
function network(parent){
 el('p',model.ssid?'已保存的网络 · '+model.ssid:'尚未保存 Wi-Fi',parent);
 if(!model.direct){el('p','在机身打开直连热点后可修改 Wi-Fi 密码。',parent);return}
 const form=el('form',undefined,parent);
 const name=field(form,'Wi-Fi 名称','','text',()=>{},{required:'',maxlength:32}),pass=field(form,'密码（开放网络留空）','','password',()=>{},{autocomplete:'off',maxlength:63});
 visibility(form,pass);
 button(form,'扫描 Wi-Fi',async()=>{
  let r;do{r=await req('/scan',{revision:cfg.revision});if(r.running)await new Promise(ok=>setTimeout(ok,700))}while(r.running);
  select(form,'附近的网络',[['','选择网络'],...r.networks.filter(n=>n.ssid).map(n=>[n.ssid,n.ssid])],'',v=>{name.value=v})
 });
 el('button','连接网络',form);form.onsubmit=run(async e=>{e.preventDefault();await secret('/wifi',{ssid:name.value,password:pass.value})});
 button(form,'忘记已保存的网络',async()=>{if(confirm('忘记网络？'))await secret('/forget',{})})
}
function servers(form){
 select(form,'默认服务器',[['','未指定'],...cfg.servers.map(s=>[s.id,s.name])],cfg.defaultServer,v=>{cfg.defaultServer=v;edited()});
 for(const s of cfg.servers){
  const fs=el('fieldset',undefined,form);el('legend',s.name,fs);
  for(const [k,l] of Object.entries({name:'名称',host:'握手域名',connectHost:'实际连接域名',port:'端口',protocol:'协议编号',refresh:'刷新秒数',timeout:'超时秒数'})){
   field(fs,l,s[k],typeof s[k]==='number'?'number':'text',v=>{s[k]=v;edited()})
  }
  button(fs,'查询原始响应',async()=>{
   if(dirty)throw Error('请先保存服务器设置');
   await req('/query',{id:s.id,revision:cfg.revision});status('正在查询服务器');
   let r;do{await new Promise(ok=>setTimeout(ok,800));r=await req('/revision')}while(['running','queued'].includes(r.rawState));
   if(r.rawState!=='ready')throw Error(r.rawError||'查询失败');
   const link=el('a','打开原始 JSON',fs);link.href='/raw?id='+encodeURIComponent(s.id);link.target='_blank';link.rel='noopener';status('查询完成')
  });
  button(fs,'删除服务器',()=>{if(!confirm('删除此服务器？'))return;cfg.servers=cfg.servers.filter(t=>t!==s);if(cfg.defaultServer===s.id)cfg.defaultServer='';edited();render()})
 }
 button(form,'添加服务器',()=>{if(cfg.servers.length>=16)throw Error('最多保存 16 个服务器');const id=uid();cfg.servers.push({id,name:'新服务器',host:'',connectHost:'',port:25565,protocol:47,refresh:30,timeout:5});cfg.defaultServer||=id;edited();render()})
}
function presets(form){
 const settings=el('fieldset',undefined,form);el('legend','写入已连接的风扇',settings);
 const actions=[['turbo','Turbo 时长（秒）'],['shutdown','关机延时（秒）'],['geardown','降档模式'],['name','名称后缀'],['out','电源输出'],['in','电源输入'],['high','大功率'],['calibration','四档校准']];
 const action=select(settings,'设备参数',actions,'turbo',()=>{}),value=field(settings,'数值（校准使用四个逗号分隔的百分比）','','text',()=>{});
 button(settings,'写入风扇',async()=>{
  if(dirty)throw Error('请先保存或放弃预设改动');
  const op=action.value;await req('/fan',{op,value:Number(value.value),values:value.value.split(',').map(Number),revision:cfg.revision});status('已提交风扇写入请求')
 });
 for(const p of cfg.presets){
  const fs=el('fieldset',undefined,form);el('legend',p.name,fs);
  for(const [k,l,type] of [['name','名称','text'],['speed','风速','number'],['nature','自然风','checkbox'],['light','灯光档位','number']])field(fs,l,p[k],type,v=>{p[k]=v;edited()});
  button(fs,'移除预设',()=>{cfg.presets=cfg.presets.filter(t=>t!==p);edited();render()})
 }
 button(form,'添加预设',()=>{if(cfg.presets.length>=9)throw Error('最多保存九个风扇预设');cfg.presets.push({name:'风扇预设',speed:30,nature:false,light:0});edited();render()})
}
function desktop(form){
 const p=cfg.pages[pageIndex],pages=cfg.pages.map((p,i)=>[String(i),p.name]);
 select(form,'编辑页面',pages,String(pageIndex),v=>{pageIndex=+v;selected='';render()});
 const grid=el('div',undefined,form);grid.className='grid';
 function put(c,x,y,w,h,target=p){
  if(x<0||y<0||x+w>2||y+h>2)throw Error('卡片超出边界');
  const hit=target.cards.filter(o=>o!==c&&o.x<x+w&&x<o.x+o.w&&o.y<y+h&&y<o.y+o.h);
  if(hit.length){const o=hit[0];if(hit.length!==1||target!==p||o.x!==x||o.y!==y||o.w!==w||o.h!==h||c.w!==w||c.h!==h)throw Error('此位置已占用');o.x=c.x;o.y=c.y}
  if(target!==p){p.cards=p.cards.filter(o=>o!==c);target.cards.push(c)}
  Object.assign(c,{x,y,w,h});edited();render()
 }
 function drop(e,c){const rect=grid.getBoundingClientRect();put(c,Math.min(2-c.w,Number(e.clientX>=rect.left+rect.width/2)),Math.min(2-c.h,Number(e.clientY>=rect.top+rect.height/2)),c.w,c.h)}
 for(const c of p.cards){
  const t=model.types.find(t=>t.id===c.type),name=cfg.servers.find(s=>s.id===c.binding)?.name;
  const b=button(grid,t.name+(name?' · '+name:''),()=>{selected=c.id;render()});
  b.style.gridArea=(c.y+1)+' / '+(c.x+1)+' / span '+c.h+' / span '+c.w;b.classList.toggle('active',selected===c.id);
  b.draggable=true;b.ondragstart=e=>e.dataTransfer.setData('text/plain',c.id);
  let start;b.onpointerdown=e=>{if(e.pointerType==='touch'){start=[e.clientX,e.clientY];b.setPointerCapture(e.pointerId)}};
  b.style.touchAction='none';b.onpointerup=run(e=>{if(start&&Math.hypot(e.clientX-start[0],e.clientY-start[1])>12){start=null;drop(e,c)}else start=null})
 }
 grid.ondragover=e=>e.preventDefault();grid.ondrop=run(e=>{e.preventDefault();const c=p.cards.find(c=>c.id===e.dataTransfer.getData('text/plain'));if(c)drop(e,c)});
 const c=p.cards.find(c=>c.id===selected);
 if(c){
  const t=model.types.find(t=>t.id===c.type),fs=el('fieldset',undefined,form);el('legend',t.name,fs);
  const sizes=t.resize?['1×1','2×1','1×2','2×2']:['1×1'];
  select(fs,'尺寸',sizes.map(s=>[s,s]),c.w+'×'+c.h,run(v=>{const [w,h]=v.split('×').map(Number);put(c,Math.min(c.x,2-w),Math.min(c.y,2-h),w,h)}));
  const positions=buttons(fs);for(let y=0;y<=2-c.h;y++)for(let x=0;x<=2-c.w;x++)button(positions,(y?'下':'上')+(x?'右':'左'),()=>put(c,x,y,c.w,c.h));
  if(c.type==='minecraft')select(fs,'绑定服务器',[['','跟随默认服务器'],...cfg.servers.map(s=>[s.id,s.name])],c.binding||'',v=>{c.binding=v;edited();render()});
  select(fs,'移动到页面',pages,String(pageIndex),run(v=>{const target=cfg.pages[+v];for(let y=0;y<=2-c.h;y++)for(let x=0;x<=2-c.w;x++)if(!target.cards.some(o=>o.x<x+c.w&&x<o.x+o.w&&o.y<y+c.h&&y<o.y+o.h)){put(c,x,y,c.w,c.h,target);return}throw Error('目标页没有足够空间')}));
  button(fs,'移除卡片',()=>{p.cards=p.cards.filter(o=>o!==c);selected='';edited();render()})
 }
 const type=select(form,'添加卡片',model.types.map(t=>[t.id,t.name]),model.types[0].id,()=>{});
 button(form,'放入空位',()=>{for(let y=0;y<2;y++)for(let x=0;x<2;x++)if(!p.cards.some(o=>x>=o.x&&x<o.x+o.w&&y>=o.y&&y<o.y+o.h)){selected=uid();p.cards.push({id:selected,type:type.value,x,y,w:1,h:1});edited();render();return}throw Error('本页已满')});
 field(form,'页面名称',p.name,'text',v=>{p.name=v;edited()},{required:'',maxlength:48});
 select(form,'开机页',cfg.pages.map(p=>[p.id,p.name]),cfg.home,v=>{cfg.home=v;edited()});
 const row=buttons(form);button(row,'新增页面',()=>{if(cfg.pages.length>=12)throw Error('桌面最多 12 页');cfg.pages.push({id:uid(),name:'新页面',cards:[]});pageIndex=cfg.pages.length-1;edited();render()});
 button(row,'页面上移',()=>{if(pageIndex){cfg.pages.splice(pageIndex-1,0,cfg.pages.splice(pageIndex,1)[0]);--pageIndex;edited();render()}});
 button(row,'删除页面',()=>{if(!confirm('删除本页及其卡片？'))return;if(cfg.pages.length===1)p.cards=[];else cfg.pages.splice(pageIndex,1);if(!cfg.pages.some(p=>p.id===cfg.home))cfg.home=cfg.pages[0].id;pageIndex=0;edited();render()})
}
setInterval(run(async()=>{if(!model)return;const r=await req('/revision');if(r.revision!==remoteRevision){remoteRevision=r.revision;if(dirty)status('另一端已保存。请重新加载后编辑。');else await load()}else if(!dirty){if(tab==='网络'&&r.network)status(r.network);if(tab==='风扇'&&r.fanMessage)status(r.fanMessage)}}),3500);
load().catch(e=>status(e.message));
</script></html>)WEB";
