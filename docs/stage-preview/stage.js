(()=>{
const $=s=>document.querySelector(s), $$=s=>[...document.querySelectorAll(s)]
const icons={
 copy:'M9 9h11v12H9zM15 6V3H4v12h2',
 reset:'M3 11a9 9 0 1 1 2 7M3 5v6h6',
 clock:'M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0M12 7v5l3 2',
 box:'M12 2 3 7v10l9 5 9-5V7zM3 7l9 5 9-5m-9 5v10M7.5 4.5l9 5',
 right:'M9 6l6 6-6 6',
 release:'M12 16V3m-5 5 5-5 5 5M4 15v4a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-4',
 locate:'M20 12a8 8 0 1 1-16 0 8 8 0 1 1 16 0M12 2v5m0 10v5M2 12h5m10 0h5',
 grid:'M3 3h7v7H3zM14 3h7v7h-7zM3 14h7v7H3zM14 14h7v7h-7z',
 sliders:'M4 4v9m0 5v2M12 4v2m0 5v9M20 4v9m0 5v2M1.5 13h5v5h-5zM9.5 6h5v5h-5zM17.5 13h5v5h-5z',
 sound:'M3 9h4l5-5v16l-5-5H3z M16 8q4 4 0 8M19 5q7 7 0 14',
 mute:'M3 9h4l5-5v16l-5-5H3zM16 9l6 6m0-6l-6 6',
 camera:'M4 6h10a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2zM16 10l6-4v12l-6-4',
 wave:'M3 10v4M7.5 5v14M12 2v20M16.5 6v12M21 9v6',
 arrow:'M4 12h16m-7-7 7 7-7 7',up:'M5 19 19 5M6 5h13v13',
 play:'M6 4.5q0-1.5 1.4-.7l12 7.4q1.3.8 0 1.6l-12 7.4Q6 21 6 19.5z',
 pause:'M5.5 4H10v16H5.5zM14 4h4.5v16H14z',search:'M18 10.5a7.5 7.5 0 1 1-15 0 7.5 7.5 0 0 1 15 0M16 16l5 5',
 list:'M3 5h2M9 5h12M3 12h2M9 12h12M3 19h2M9 19h12',
 filter:'M3 7h3m4 0h11M3 17h11m4 0h3M10 7a2 2 0 1 1-4 0 2 2 0 0 1 4 0M18 17a2 2 0 1 1-4 0 2 2 0 0 1 4 0',
 sun:'M17 12a5 5 0 1 1-10 0 5 5 0 0 1 10 0M12 1v2m0 18v2M1 12h2m18 0h2M4 4l1.5 1.5m13 13L20 20M4 20l1.5-1.5m13-13L20 4',
 moon:'M21 14A9 9 0 0 1 10 3 9.2 9.2 0 1 0 21 14Z',
 download:'M12 3v12m-5-5 5 5 5-5M4 15v5h16v-5',close:'M5 5l14 14M5 19 19 5',
 check:'M4 12l5 5L20 6',next:'M5 5l11 7-11 7zM19 5v14',prev:'M19 5 8 12l11 7zM5 5v14',
 loop:'M4 11V9a3 3 0 0 1 3-3h13l-3-3m0 6 3-3M20 13v2a3 3 0 0 1-3 3H4l3-3m0 6-3-3',
 person:'M16 7a4 4 0 1 1-8 0 4 4 0 0 1 8 0M4 21a8 7 0 0 1 16 0',
 mic:'M9 6a3 3 0 0 1 6 0v6a3 3 0 0 1-6 0zM5 11a7 7 0 0 0 14 0M12 18v4',
 track:'M3 5h18v14H3zM3 10h18M3 14h18M9 5v5M15 10v4M7 14v5',
 toTop:'M5 4h14M12 20V8m-6 6 6-6 6 6',
 down:'M6 9l6 6 6-6', folder:'M2 6q0-2 2-2h6l3 3h7q2 0 2 2v9q0 2-2 2H4q-2 0-2-2zM2 10h20',
 minus:'M4 12h16',plus:'M4 12h16M12 4v16',cc:'M4 4h16q2 0 2 2v12q0 2-2 2H4q-2 0-2-2V6q0-2 2-2M10 10H7v4h3m7-4h-3v4h3',
 layers:'M2 7l10-5 10 5-10 5zM2 12l10 5 10-5M2 17l10 5 10-5',
 heart:'M12 21 3.8 13C-2 6.6 6 0 12 6.5 18 0 26 6.6 20.2 13Z'
}
const I=(k,n=18)=>`<svg width="${n}" height="${n}" viewBox="0 0 24 24" aria-hidden="true" fill="${['play','pause'].includes(k)?'currentColor':'none'}" stroke="currentColor" stroke-linecap="round" stroke-linejoin="round" stroke-width="1.8"><path d="${icons[k]}"/></svg>`
const esc=t=>String(t??'').replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;')
const btn=(a,t,c='',title='')=>`<button data-do="${a}" class="${c}" ${title?'title="'+esc(title)+'" aria-label="'+esc(title)+'"':''}>${t}</button>`
const ib=(a,k,title,c='')=>btn(a,I(k),'icon '+c,title)
const S={view:'library',source:0,cat:0,query:'',list:false,active:64,scene:true,camera:false,ids:false,pos:42,loop:true,sort:'默认顺序',avail:'全部状态',page:0,slot:0,volume:80,playing:false}
const prefs={},versions={},covers={}, saved=new Set(),download=new Set([5,7,13,17,22,40,45,49,54,58,66,69])
stages.push({id:'meni-shuki-rush-scene.bundle',displayName:'Meni Shuki Rush',external:true,builtin:true,duration:128})
const cats=['全部','全员 Live','角色个人曲','组合曲','独立舞台','结局舞台']
const category=x=>x.external?x.builtin?'内置':'已导入':x.category.replace(/(.+)舞台$/,(_,s)=>['结局','独立'].includes(s)?s+'舞台':s.trim())
const title=x=>x.musicTitle||x.displayName
const artist=x=>x.category==='角色个人曲舞台'?x.displayName.split(' #')[0]:category(x)
const fmt=t=>[Math.floor(t/60),Math.floor(t%60)].map(v=>String(v).padStart(2,'0')).join(':')
const art=(i,kind='live')=>{
 const x=stages[i],key=covers[i]||versions[i]||''
 if(!x.art?.includes(kind))return ''
 return '../../frontend/covers/'+x.id+'_'+(key&&x.art.includes(key+'_'+kind)?key+'_':'')+kind+'.webp'
}
const picture=(i,k='live')=>art(i,k)?`<img alt="" loading="lazy" data-art="${i}" data-kind="${k}" width="${k==='live'?2:1}" height="1" src="${art(i,k)}">`:`<div class="placeholder p${i%3}">${I(stages[i].external?'layers':'sun',40)}</div>`
const current=()=>stages[S.active]
const day=x=>x.timeOfDay?I(x.timeOfDay==='夜晚'?'moon':'sun',14)+x.timeOfDay:''
const meta=(x,card=false)=>`<span class="meta">${esc(artist(x))}${day(x)?'<em></em>'+day(x):''}${card&&x.duration?'<em></em><time>'+fmt(x.duration)+'</time>':''}</span>`
const dialog=$('dialog')
function modal(t,body,foot='',wide=false){
 dialog.className=wide?'wide':''
 dialog.innerHTML=`<div class="heading"><h2 id="dialog-title">${esc(t)}</h2>${ib('close','close','关闭')}</div><div class="inside">${body}</div>${foot?'<footer>'+foot+'</footer>':''}`
 if(!dialog.open)dialog.showModal()
}
function top(){
 $('nav').innerHTML=[['library','grid','舞台库'],['console','sliders','控制台']].map(([a,k,t])=>btn(a,I(k,17)+t,a===S.view?'selected':'')).join('')
 if(!$('#switches').childElementCount){
  $('#switches').innerHTML=sw('scene','屏蔽场景音乐',S.scene)+sw('camera','自由视角')+sw('ids','显示资产 ID')
  $('#maintenance').innerHTML=btn('cache',I('download',15)+'检查缓存','','检查并补齐游戏缓存')
 }
}
// Only the front notice is shown. Moving a notice keeps its progress and disclosure state.
const tray=$('#notifications'),stack=$('#notices'),nextNotice=$('#nextNotice')
const notifications=new Map()
function syncNotices(){
 const latest=stack.lastElementChild
 tray.hidden=!latest
 for(const card of stack.children)card.hidden=card!==latest
 nextNotice.hidden=stack.childElementCount<2
 nextNotice.textContent='另有 '+(stack.childElementCount-1)+' 条'
}
function dismiss(key=stack.lastElementChild?.dataset.notice){
 const card=notifications.get(key)
 if(!card)return
 clearTimeout(card.timeout)
 notifications.delete(key)
 card.remove()
 syncNotices()
}
function expire(card,ms){
 clearTimeout(card.timeout)
 const tick=()=>{
  if(card.hidden||dialog.open||tray.matches(':hover,:focus-within'))card.timeout=setTimeout(tick,1000)
  else dismiss(card.dataset.notice)
 }
 card.timeout=setTimeout(tick,ms)
}
function showNotice(key,icon,heading,body='',tone='normal',sample=false){
 let card=notifications.get(key)
 if(!card){
  card=document.createElement('section')
  notifications.set(key,card)
  card.dataset.notice=key
 }
 clearTimeout(card.timeout)
 card.className='message '+tone
 card.innerHTML=`<div class="symbol">${I(icon,18)}</div><div class="messageBody"><h3>${esc(heading)}${sample?'<small>示例</small>':''}</h3>${body}</div>`
 stack.append(card)
 syncNotices()
 return card
}
function toast(t){
 expire(showNotice('toast','check',t,'','success'),3200)
}
function cameraNotice(enabled){
 if(!enabled){dismiss('camera');return}
 expire(showNotice('camera','camera','自由视角已开启','<p id="cameraHelp">WASD 移动，方向键转向，空格 / Ctrl 升降，Q / E 调整视野，F 切换模式。</p>'),9000)
}
function updateNotice(){
 const currentVersion=$('.version').textContent
 showNotice('update','release','发现新版本 v1.4.1',
  '<p>当前版本 '+esc(currentVersion)+' · 预览未联网</p><a class="releaseLink" href="https://github.com/54yq/GakuStage/releases/latest" target="_blank" rel="noopener">查看发布页 '+I('up',14)+'</a>','release',true)
}
let cacheTask
function checkCache(){
 const files=stages.filter(x=>x.musicTitle).slice(0,3)
 const card=showNotice('cache','download','检查游戏缓存',
  '<p id="cacheState">正在校验 · 模拟</p><div class="meter"><progress aria-label="缓存检查进度" id="cacheProgress" max="100" value="0"></progress><output>0%</output></div><details><summary>校验记录 '+I('down',14)+'</summary><pre id="cacheLog"></pre></details>')
 const meter=card.querySelector('progress'),percent=card.querySelector('output'), log=card.querySelector('pre')
 clearInterval(cacheTask)
 let v=0
 cacheTask=setInterval(()=>{
  v+=4
  meter.value=v
  percent.textContent=v+'%'
  log.textContent=files.map(({id},n)=>(v>=100*(n+1)/files.length?'已补齐':v>100*n/files.length?'正在校验':'待检查')+'  '+id).join('\n')
  if(v<100)return
  clearInterval(cacheTask)
  card.classList.add('success')
  card.querySelector('.symbol').innerHTML=I('check')
  card.querySelector('h3').textContent='缓存检查完成'
  card.querySelector('#cacheState').textContent='模拟完成 · 3 项成功，0 项失败'
  card.querySelector('.meter').remove()
 },100)
}
const hero=()=>{
 const x=current()
 if(!x)return '<div class="notice">未接入舞台 · 选择下方舞台后即可打开控制台</div>'
 return `<section class="hero"><div class="visual">${picture(S.active)}</div>
 <div class="heroText"><div class="eyebrow">${I('wave',19)}当前舞台<small>预览</small></div>
 <div class="heroTitle"><h1 class="stageTitle">${esc(title(x))}</h1>${detailButton(S.active)}</div>
 <div class="sub">${x.musicTitle?esc(artist(x))+'<em></em>':''}${x.external?'外部舞台':x.category==='角色个人曲舞台'?'角色个人曲':x.musicTitle?'内置舞台':category(x)}${day(x)?'<em></em>'+day(x):''}</div>
 <div class="row">${btn('console','进入控制台'+I('arrow',16),'primary')+btn('locate',I('locate',16)+'定位当前舞台','soft locateStage')}</div></div>
 ${x.duration?btn('play','<span class="playIcon"></span><span class="now"></span><span class="separator">/</span>'+fmt(x.duration)+'<b id="shortBar"></b>','mini','播放或暂停'):''}</section>`
}
const search=(id,placeholder,value='')=>`<label class="search">${I('search',17)}<input type="search" id="${id}" aria-label="${placeholder}" placeholder="${placeholder}" value="${esc(value)}">${id==='query'?'<kbd>/</kbd>':''}</label>`
function stageAction(i){
 const name=title(stages[i])
 if(S.active===i)return btn('unmount','卸载','go removeStage','卸载 '+name)
 if(download.has(i))return btn('download:'+i,'下载','go','下载舞台 '+name)
 return btn('mount:'+i,'接入','go','接入 '+name)
}
function library(){
 const ext=S.source, filters=ext?['全部','内置','已导入']:cats
 const count=stages.filter(x=>!!x.external===!!ext).length
 $('main').innerHTML=hero()+`<section class="shelf">
 <div class="bar"><div class="sources">${['内置舞台','外部舞台'].map((t,i)=>btn('source:'+i,t+(i===ext?'<small>'+count+'</small>':''),i===ext?'sel':'')).join('')}</div>
 <div class="actions">${search('query',ext?'搜索名称或文件名':'搜索曲名、角色或 ID',S.query)}
 ${ib('filter','filter','筛选与排序',S.avail!=='全部状态'||S.sort!=='默认顺序'?'on':'')}
 <div class="seg">${ib('grid','grid','网格视图',S.list?'':'on')+ib('list','list','列表视图',S.list?'on':'')}</div></div></div>
 <div class="filters">${ext?'':'<div class="row quick">'+ib('toTop','toTop','回到顶部','fav')+ib('saved','heart',S.saved?'显示全部舞台':'仅看收藏',S.saved?'liked fav':'fav')+'</div>'}<div class="chips">${filters.map((t,i)=>btn('cat:'+i,t+'<span class="count">'+stages.filter(x=>!!x.external===!!ext&&(!i||category(x)===t)).length+'</span>',S.cat===i?'chosen':'')).join('')}</div>
 ${ext?'<div class="row">'+ib('folder','folder','打开目录')+btn('import',I('plus',16)+'导入舞台包','soft')+'</div>':''}</div></section>
 <div id="cards"></div>`
 cards()
}
function cards(){
 const result=stages.map((x,i)=>i).filter(i=>{
  const x=stages[i]
  return !!x.external===!!S.source&&(!S.cat||category(x)===(S.source?['全部','内置','已导入']:cats)[S.cat])&&(!S.saved||saved.has(i))&&
  (!S.query||[title(x),x.displayName,x.association,x.id,x.musicId,artist(x)].join(' ').toLowerCase().includes(S.query.trim().toLowerCase()))&&
  (S.avail==='全部状态'||(S.avail==='需下载'?download.has(i):!download.has(i)&&!x.referenceOnly))
 })
 if(S.sort==='按曲名')result.sort((i,j)=>title(stages[i]).localeCompare(title(stages[j]),'zh'))
 if(S.sort==='按时长')result.sort((i,j)=>(stages[j].duration||0)-(stages[i].duration||0))
 $('#cards').className=S.list?'rows':'tiles'
 $('#cards').innerHTML=result.map(i=>{
  const x=stages[i],active=S.active===i, need=download.has(i)
  return `<article class="${active?'active':''}" id="card${i}">
   <div class="tile">
   <span class="pic">${picture(i)}${active?btn('console:'+i,I('wave',14)+'已接入'+I('right',12),'badge activeLink','打开控制台'):x.referenceOnly?'<span class="badge">待核对</span>':need?'<span class="badge">需下载</span>':''}${!x.external&&art(i,'jacket')?'<span class="cardJacket">'+picture(i,'jacket')+'</span>':''}</span>
   <span class="caption"><span class="cardName"><strong title="${esc(title(x))}">${esc(title(x))}</strong>${detailButton(i,'cardDetail')}</span>${meta(x,true)}${!x.musicTitle&&!x.external?'<small class="capability">'+(x.motionDuration?'角色动作轨':x.venueAudio?'摄影站位 · 原版音源':'摄影站位')+'</small>':''}<code class="asset">${esc(x.id)}</code></span></div>
   ${x.versions?.length||x.coverOptions?'<div class="pick">'+I(x.coverOptions?'layers':'mic',15)+(voice(i,true)||options(i,true))+'</div>':x.musicTitle?'<div class="pick staticPick">'+I('mic',14)+'原版音源<span>'+x.slots+' 个角色位</span></div>':''}
   ${ib('save:'+i,'heart',saved.has(i)?'取消收藏':'收藏 '+title(x),'save '+(saved.has(i)?'liked':''))}
   ${x.referenceOnly?'':stageAction(i)}
  </article>`
 }).join('')||`<div class="empty">${I(S.saved?'heart':'search',34)}<h2>${S.saved&&!saved.size?'还没有收藏舞台':'没有匹配的舞台'}</h2>${btn('reset','查看全部舞台','soft')}</div>`
}
const select=(k,t,opts,v,compact=false)=>`<label class="field">${compact?'':t}<select data-key="${k}" aria-label="${t}">${opts.map(o=>{const [a,b]=Array.isArray(o)?o:[o,o];return '<option value="'+esc(a)+'" '+(a==v?'selected':'')+'>'+esc(b)+'</option>'}).join('')}</select></label>`
const sw=(k,t,v=false)=>`<label class="switch"><span>${t}</span><input type="checkbox" data-key="${k}" ${(prefs[k]??v)?'checked':''}></label>`
const num=(k,t,v=0,step=0.01)=>`<label class="field">${t}<input data-key="${k}" type="number" value="${prefs[k]??v}" step="${step}"></label>`
const people=['不绑定角色',...Object.values(stageCharacters)]
const voice=(i,compact=false)=>stages[i].versions?.length?select('voice:'+i,'演出音源',[['',compact?'自动匹配音源':'自动匹配人物音源'],...stages[i].versions.map(k=>[k,stageCharacters[k]||k])],versions[i]||'',compact):''
function options(i,compact=false){
 const x=stages[i]
 if(x.coverOptions)return select('cover:'+i,'封面',x.coverOptions.map(o=>[o.id,o.label]),covers[i]||'',compact)
 const portraits=Object.entries(stageCharacters).filter(([id])=>id!=='cmmn'&&x.art?.includes(id+'_live'))
 if(!portraits.length)return ''
 return select('cover:'+i,'封面',[['',x.versions.length?'跟随音源':'默认封面'],...portraits],covers[i]||'',compact)
}
async function copyAsset(button){
 const code=button.previousElementSibling
 try{
  await navigator.clipboard.writeText(code.textContent)
  button.innerHTML=I('check',16)
  button.title='已复制'
  setTimeout(()=>{button.innerHTML=I('copy',16);button.title='复制资产 ID'},1400)
 }catch{
  const range=document.createRange(),selection=getSelection()
  range.selectNodeContents(code)
  selection.removeAllRanges();selection.addRange(range)
  button.title='已选中，请按 Ctrl+C 复制'
 }
}
function details(i){
 const x=stages[i],active=S.active===i
 const fact=(icon,key,value)=>`<div><dt>${I(icon,14)}${key}</dt><dd>${value}</dd></div>`
 const facts=[
  x.duration&&fact('clock','时长',fmt(x.duration)),
  x.slots&&fact('person','站位',x.slots+' 位'),
  x.sizeBytes&&fact('box','舞台包',(x.sizeBytes/1048576).toFixed(1)+' MB'),
  x.dependencyCount!=null&&fact('layers','依赖',x.dependencyCount+' 项')
 ].filter(Boolean)
 const status=active?'已接入':x.referenceOnly?'待核对':download.has(i)?'需下载':'已就绪'
 const footer=active?(S.view==='library'?ib('locate','locate','定位当前舞台','soft')+btn('unmount','卸载舞台','danger','卸载并还原背景')+btn('console','进入控制台','primary'):'')
  :x.referenceOnly?'':btn('close','取消','soft')+(download.has(i)?btn('download:'+i,I('download')+'下载舞台','primary'):btn('mount:'+i,'接入当前摄影'+I('arrow',16),'primary'))
 modal('舞台详情',`<div class="preview stageArt">${picture(i)}
  <span class="stageState">${I(active?'wave':download.has(i)?'download':'layers',15)}${status}</span>
  ${ib('save:'+i,'heart',saved.has(i)?'取消收藏':'收藏','starStage '+(saved.has(i)?'liked':''))}
 </div>
 <div class="row detailName">${art(i,'jacket')?'<div class="jacket">'+picture(i,'jacket')+'</div>':''}
 <div class="break"><h3>${esc(title(x))}</h3><p>${esc(x.musicTitle?x.displayName:category(x))}</p></div></div>
 ${facts.length?'<dl class="stageFacts">'+facts.join('')+'</dl>':''}
  ${options(i)}
 ${x.referenceOnly?'<p>结局版本待核对，暂时无法接入。</p>':''}
  <div class="assetId"><span>资产 ID</span><code>${esc(x.id)}</code>${ib('copyAsset','copy','复制资产 ID')}</div>`,footer)
 dialog.classList.add('stageDetails')
}
const transfers=new Map()
function cancelTransfer(i){
 clearInterval(transfers.get(i)?.clock)
 transfers.delete(i)
 dismiss('download'+i)
}
function progress(i){
 if(dialog.open)dialog.close()
 const x=stages[i],key='download'+i
 const job=transfers.get(i)||{value:0}
 const card=showNotice(key,'download','正在下载舞台',
  '<p>'+esc(title(x))+' · 模拟</p><div class="meter"><progress aria-label="舞台下载进度" max="100" value="0"></progress><output></output></div>'+btn('abort:'+i,'取消下载','messageAction'))
 function refresh(){
  card.querySelector('progress').value=job.value
  card.querySelector('output').textContent=job.value+'%'
 }
 refresh()
 if(job.clock)return
 transfers.set(i,job)
 job.clock=setInterval(()=>{
  job.value+=4
  refresh()
  if(job.value<100)return
  clearInterval(job.clock);transfers.delete(i);download.delete(i)
  const tile=$('#card'+i)
  if(tile){
   tile.querySelector('.badge')?.remove()
   tile.querySelector('.go').outerHTML=stageAction(i)
  }
  const button=dialog.querySelector('[data-do="download:'+i+'"]')
  if(button)button.outerHTML=btn('mount:'+i,'接入当前摄影'+I('arrow',16),'primary')
  if(!card.isConnected)return
  card.classList.add('success')
  card.querySelector('.symbol').innerHTML=I('check')
  card.querySelector('.messageBody').innerHTML='<h3>舞台已就绪</h3><p>'+esc(title(x))+' · 模拟下载完成</p>'+btn('attach:'+i,'接入当前摄影'+I('arrow',14),'messageAction')
  expire(card,8500)
 },100)
}
const range=(id,min,max,v,label,step=1)=>`<input id="${id}" type="range" min="${min}" max="${max}" step="${step}" value="${v}" aria-label="${label}" style="--fill:${max>min?100*(v-min)/(max-min):0}%">`
function timePair(t){
 const ticks=Math.round(t*100)
 return [fmt(ticks/100)+'.'+String(ticks%100).padStart(2,'0'),(ticks/100).toFixed(2)+' 秒']
}
function fillRange(el){
 const min=Number(el.min),span=Number(el.max)-min
 el.style.setProperty('--fill',(span>0?100*(el.valueAsNumber-min)/span:0)+'%')
}
function timeline(id,duration,pos,label,step){
 const total=timePair(duration)
 return `<div class="timeline row">
  <span class="reading"><span></span><span class="seconds"></span></span>
  ${range(id,0,duration,pos,label,step)}
  <span class="reading"><span>${total[0]}</span><span class="seconds">${total[1]}</span></span>
 </div>`
}
function setClock(el,t){
 const [clock,seconds]=timePair(t)
 const reading=el.previousElementSibling
 reading.firstElementChild.textContent=clock
 reading.lastElementChild.textContent=seconds
 el.setAttribute('aria-valuetext',clock+'，'+seconds)
 el.value=t
 fillRange(el)
}
function detailButton(i,kind='detailCue'){
 return btn('detail:'+i,'详情'+I('right',13),kind,title(stages[i])+' · 查看舞台详情')
}
function lyricPanel(){
 return `<section class="liveLyrics" aria-label="歌词">
  <div class="lyricBar">
   ${sw('original',I('cc',17)+'歌词',true)}
   ${sw('overlay','画面叠加')}
   <button class="styleButton" data-do="lyrics" aria-label="设置叠加歌词样式" aria-haspopup="dialog">${I('sliders',15)}样式</button>
  </div>
  <div class="lyricsarea" aria-label="控制台歌词"></div>
 </section>`
}
function volumePanel(){
 return `<div class="volume" role="group" aria-label="音量控制">
  ${ib('mute','sound','静音')}${range('volume',0,100,S.volume,'歌曲音量')}<output for="volume"></output>
 </div>`
}
function syncVolume(){
 const slider=$('#volume')
 if(!slider)return
 const silent=prefs.mute||S.volume===0
 const button=$('[data-do="mute"]')
 button.innerHTML=I(silent?'mute':'sound')
 button.title=silent?'取消静音':'静音'
 button.setAttribute('aria-label',button.title)
 slider.closest('.volume').classList.toggle('silent',silent)
 slider.value=silent?0:S.volume
 fillRange(slider)
 slider.nextElementSibling.textContent=silent?'0%':S.volume+'%'
 slider.setAttribute('aria-valuetext',silent?'静音，音量 '+S.volume+'%':S.volume+'%')
}
function transport(){
 const x=current()
 const expanded=x.duration&&!S.fold
 return `<section class="panel dock${expanded&&x.cues?.length?' withLyrics':''}">
 <div class="player">
 <div class="nowPlaying">
 <div class="jacket">${picture(S.active,'jacket')}</div>
 <div class="dockIdentity"><div class="trackTitle"><h2 class="stageTitle">${esc(title(x))}</h2>${detailButton(S.active)}</div>
 <div class="trackMeta">${meta(x)}<div id="moduleSummary"></div></div>
 <code class="asset">${esc(x.id)}</code></div>
 ${btn('unmount','卸载舞台','danger push','卸载舞台并还原背景')}${x.duration?ib('fold','down',S.fold?'展开播控台':'收起播控台',S.fold?'':'upside'):''}</div>
 ${expanded?`${timeline('position',x.duration,S.pos,'舞台进度',1/60)}
 <div class="row controls"><div class="transportKeys">${ib('prev','prev','上一帧')+btn('play','<span class="playIcon"></span>','primary round','播放或暂停')+ib('next','next','下一帧')+ib('loop','loop','循环播放',S.loop?'on':'')}
 </div>
 <div class="fps"><small>模拟</small><span>镜头 <b>60</b> FPS</span><span>Live 出画 <b>60</b> FPS</span></div>
 ${x.musicTitle||x.venueAudio?volumePanel():''}</div>`:''}</div>
 ${expanded&&x.cues?.length?lyricPanel():''}</section>`
}
const grouped=(t,c,open=false)=>`<details ${open?'open':''}><summary>${t}${I('down',16)}</summary><div>${c}</div></details>`
const chosenActor=s=>prefs['actor'+s]??(!s&&current().category==='角色个人曲舞台'?artist(current()):people[1+s])
function placementField(key,label,yaw){
 const limit=yaw?360:100,step=yaw?1:0.01
 const nudge=(dir,icon)=>`<button type="button" data-nudge="${dir}" aria-label="${dir<0?'减小':'增大'}${label}">${I(icon,14)}</button>`
 return `<div class="field placement"><label for="${key}">${label}</label>
 <div class="positionValue">${nudge(-1,'minus')}
 <input id="${key}" data-key="${key}" type="number" min="-${limit}" max="${limit}" step="${step}" value="${(prefs[key]??0).toFixed(yaw?1:2)}" title="左右拖动调整，单击输入。按住 Shift 精调，Ctrl 或 Alt 加速">
 ${nudge(1,'plus')}</div></div>`
}

function bindPlacement(input){
 const box=input.parentElement,key=input.dataset.key,step=+input.step,decimals=step===1?1:2
 const currentValue=()=>prefs[key]??0
 const clamp=value=>Math.max(+input.min,Math.min(+input.max,value))
 const format=value=>clamp(value).toFixed(decimals)
 function commit(value){
  prefs[key]=Number(format(Number.isFinite(value)?value:currentValue()))
  input.value=format(currentValue())
 }
 box.querySelectorAll('button').forEach(button=>{
  button.onclick=()=>commit(currentValue()+step*Number(button.dataset.nudge))
 })
 input.onblur=()=>commit(input.valueAsNumber)
 input.onkeydown=e=>{
  if(e.key==='Escape')input.value=format(currentValue())
  if(e.key==='Escape'||e.key==='Enter'){e.preventDefault();input.blur()}
 }
 input.onpointerdown=e=>{
  if(e.button!==0||!e.isPrimary)return
  e.preventDefault()
  document.activeElement.blur()
  const start=currentValue()
  let moved=false,lastX=e.clientX,value=start
  input.setPointerCapture(e.pointerId)
  function finish(cancel){
   input.onpointermove=input.onpointerup=input.onpointercancel=input.onlostpointercapture=null
   window.removeEventListener('blur',abort)
   window.removeEventListener('keydown',escape)
   if(input.hasPointerCapture(e.pointerId))input.releasePointerCapture(e.pointerId)
   box.classList.remove('dragging')
   if(cancel)input.value=format(start)
   else if(moved)commit(input.valueAsNumber)
   else{input.focus({preventScroll:true});input.select()}
  }
  const abort=()=>finish(true),escape=event=>{if(event.key==='Escape')abort()}
  input.onpointermove=event=>{
   if(event.pointerId!==e.pointerId)return
   const dx=event.clientX-lastX
   if(!moved&&Math.abs(dx)<3)return
   if(!moved)box.classList.add('dragging')
   moved=true
   lastX=event.clientX
   // Apply modifiers only to new movement so switching speed never shifts the current position.
   const speed=event.shiftKey?0.1:event.ctrlKey||event.altKey?5:1
   value=clamp(value+dx*step*speed/2)
   input.value=format(value)
  }
  input.onpointerup=event=>{if(event.pointerId===e.pointerId)finish(false)}
  input.onpointercancel=input.onlostpointercapture=abort
  window.addEventListener('blur',abort)
  window.addEventListener('keydown',escape)
 }
}
function cast(){
 const x=current(),s=S.slot,k='actor'+s,actor=chosenActor(s),bound=actor!==people[0]
 const occupied=people.map((name,n)=>{
  const slot=n?Array.from({length:x.slots},(_,j)=>chosenActor(j)).indexOf(name):-1
  return [name,n===0?'不使用动作预设':name+(slot>=0&&slot!==s?'　· 角色位 '+(slot+1):'')]
 })
 const faceId=versions[S.active]
 const faces=[['auto',faceId?'跟随音源 · '+stageCharacters[faceId]:'自动匹配摄影角色'],['none','沿用该角色位原版表情'],...x.faces[s].map(id=>[id,stageCharacters[id]||id])]
 const drops=x.drops.filter(d=>d[0]===s).map(d=>d.slice(1))
 return `${x.slots>1?'<div class="seg castSlots">'+Array.from({length:x.slots},(_,i)=>btn('slot:'+i,'角色位 '+(i+1),s===i?'on':'')).join('')+'</div>':''}
 <div class="pair">${select(k,'绑定摄影角色',occupied,actor)+select(k+'face','表情与口型',faces,prefs[k+'face']||'auto')}</div>
 ${bound?'<div class="positionHead"><h3>站位调整<small>左右拖动数值</small></h3>'+btn('restore',I('reset',14)+'还原站位','restore')+'</div><div class="four">'+['X 左右 (m)','Y 高度 (m)','Z 前后 (m)','转向 (°)'].map((t,i)=>placementField(k+i,t,i===3)).join('')+'</div>':''}
 <div class="castFlags">${(bound?sw(k+'layout','跟随原演出站位',true):'')+sw('hide','隐藏未接管角色',true)+(s===1&&x.id.includes('all011-')?sw('digital','数码特效',true):'')}</div>
 ${s===1&&x.musicTitle==='Roar'&&bound&&(prefs[k+'layout']??true)?'<p>角色位 2 开场在舞台下方，随后会按原站位轨道出现。</p>':''}
 ${bound?grouped('人物表现微调',sw(k+'f0','适配演出人物比例 <small id="proportion"></small>',true)+sw(k+'f1','瞳孔跟随舞台动作',true)+sw(k+'f2','暂停时定格头部、眼睛和嘴巴',true)
 +(x.sweat.includes(s)?sw(k+'f4','使用原演出出汗曲线',true):'')
 +(drops.length?sw(k+'f5','使用特殊掉落道具',true)+select(k+'drop','特殊掉落道具',drops,prefs[k+'drop']):x.props.includes(s)?sw(k+'f3','使用原演出角色道具',true):''),true):'<p>选择摄影角色后可调整站位与人物表现。</p>'}`
}
function venue(){
 const x=current(),field=(t,opts=people)=>select(t,t,opts,prefs[t])
 if(x.motionDuration)return `<div class="pair">${select('摄影角色','摄影角色',people,prefs['摄影角色']??people[1])+field('动作槽',Array.from('ABCD',c=>'循环待机 '+c))+field('角色站位',['舞台中央','舞台站位 01','舞台站位 02','舞台站位 03','舞台站位 04'].slice(0,x.marks))+num('offset','跟随偏移（秒，正值提前）')}</div><div>${sw('follow','跟随舞台时间轴',true)+sw('nativecam','使用对应原生镜头')+sw('microphone','使用原生麦克风',true)}</div>${timeline('motion',x.motionDuration,S.motionPos||0,'角色动作进度',.001)}${btn('motion',S.motion?'暂停动作':'播放动作','soft')}`
 return ['舞台中央','左侧站位','右侧站位'].map(t=>field(t)).join('')
}
function updateMotion(){
 const el=$('#motion'),d=current()?.motionDuration
 if(!el||!d)return
 const follow=prefs.follow??true
 if(follow)S.motionPos=((S.pos+(prefs.offset||0))%d+d)%d
 el.disabled=follow||prefs['摄影角色']===people[0]
 setClock(el,S.motionPos||0)
 $('[data-key="offset"]').disabled=!follow
 $('[data-do="motion"]').hidden=follow
 $('[data-do="motion"]').disabled=el.disabled
}
function moduleStates(){
 updateSummary()
 const x=current()
 for(const el of $$('[data-key^="light"]'))el.disabled=!!prefs.conflict0
 for(const el of $$('[data-key^="group"]'))el.disabled=!x.groups?.includes(+el.dataset.key.slice(5))
 const k='actor'+S.slot
 if($('#proportion'))$('#proportion').textContent=(prefs[k+'f0']??true)?'模拟 ×1.000':'未应用'
 if($('#heightDelta'))$('#heightDelta').textContent=prefs.cam1?'模拟 ΔY +2.0 cm':'未应用'
 if($('[data-key="'+k+'drop"]'))$('[data-key="'+k+'drop"]').disabled=prefs[k+'f5']===false
 if($('#lightsTotal'))$('#lightsTotal').textContent=lightingGroups.filter((_,i)=>prefs['light'+i]!==false).length+' / '+lightingGroups.length+' 灯组开启'
 if($('#tracksTotal'))$('#tracksTotal').textContent=(x.groups||[]).filter(i=>prefs['group'+i]!==false).length+' 条轨道运行'
 syncVolume()
 updateMotion()
}
const camera=()=>'<div class="cameraOptions">'+['使用场景预设镜头','原曲镜头高度校正','使用原 Live 景深','使用原 Live 镜头倍率','显示上下黑边','隔离原摄影背景碰撞'].map((t,i)=>sw('cam'+i,t+(i===1?' <small id="heightDelta"></small>':''),[0,2,3,5].includes(i))).join('')+'</div>'
const lights=()=>grouped('光影冲突处理',['屏蔽导入舞台自带的灯效','屏蔽原摄影场景的外部光（对场景）','屏蔽原摄影场景的外部光（对人物）'].map((t,i)=>sw('conflict'+i,t,i>0)).join(''),true)+grouped('灯光分组 <small id="lightsTotal"></small>',lightingGroups.map((t,i)=>sw('light'+i,t,true)).join(''),true)+grouped('原生舞台轨道 <small id="tracksTotal"></small>',trackMatrix.map(({track,label})=>sw('group'+track,label,true)).join(''),true)
const sound=()=> (voice(S.active)||'<p>使用当前舞台的默认音源</p>')+sw('auto','选人时自动切换音源',true)
let inspector=null,trackData=null
const inspect=()=>current().total?'<div id="console-groups"></div>':'<p>此舞台有演出时间轴，但本地没有对应的原生轨道清单。</p>'
async function loadTrackData(id){
 const x=current()
 if(trackData?.stage===id)return {ok:true,json:()=>trackData}
 if(location.protocol!=='file:'){
  try{
   const res=await fetch('../../data/native-track-catalogs/'+encodeURIComponent(id)+'.tracks.json')
   if(res.ok){const data=await res.json();if(current()===x)trackData=data;return {ok:true,json:()=>data}}
  }catch{}
 }
 return {ok:true,json:()=>({stage:id,version:1,tracks:x.samples,sample:true})}
}
function updateInspector(){
 if(!inspector)return
 const x=current(),mask=(x.groups||[]).reduce((m,k)=>m|(1<<k),0)
 const enabled=trackMatrix.reduce((m,{track})=>(prefs['group'+track]??true)?m|1<<track:m,0)
 inspector.render({activeStageId:x.id,duration:x.duration,time:S.pos,availableStageTracks:mask,enabledTracks:enabled,
  cameraPresetReady:true,audioReady:!!(x.musicTitle||x.venueAudio),actorPresetReady:true,subtitlesReady:!!x.cues.length,
  gobo02TrackAvailable:true,gobo02TrackEnabled:!!prefs.gobo,
  actorFineTuning:Array.from({length:x.slots},(_,i)=>({actorSweatEnabled:prefs['actor'+i+'f4']??true,actorSweatReady:x.sweat.includes(i)}))},true,false)
 const slider=$('#track-detail-position')
 if(slider)fillRange(slider)
}
function startInspector(){
 inspector=createPreviewInspector(loadTrackData)({
  seek(t){S.playing=false;S.pos=Math.min(current().duration,t);sync()},
  settings(key,v,group){
   if(key==='jump'){
    if(v==='stage-subtitles'||v==='stage-mute'){
     if(S.fold){S.fold=false;render()}
     const control=$(v==='stage-mute'?'#volume':'.liveLyrics [data-key="original"]')
     control?.scrollIntoView({block:'center'});control?.focus({preventScroll:true});return
    }
    S.page=v==='performance-camera'?1:0
    if(S.page===0)S.slot=Math.min(current().slots-1,Number(v.split('-').pop())||0)
    render();$('.group').scrollIntoView({block:'nearest'});return
   }
   prefs[key==='gobo02Track'?'gobo':'group'+group]=v;updateInspector()
  },
  setSweat(slot,v){prefs['actor'+slot+'f4']=v;updateInspector()}
 })
 updateInspector()
}
function updateSummary(){
 const summary=$('#moduleSummary')
 if(!summary)return
 const x=current(),labels=[]
 const add=(icon,label)=>labels.push('<span>'+I(icon,14)+label+'</span>')
 if(x.slots)add('person',Array.from({length:x.slots},(_,s)=>chosenActor(s)).filter(v=>v!==people[0]).length+' 人')
 if(x.musicTitle)add('camera',prefs.cam0===false?'预设已关':'预设镜头')
 if(x.venueAudio)add('sound','原版音源')
 if(S.fold&&(x.musicTitle||x.venueAudio))add(prefs.mute||!S.volume?'mute':'sound',prefs.mute||!S.volume?'已静音':S.volume+'%')
 if(x.motionDuration)add('wave',(prefs.follow??true)?'动作跟随舞台':'独立动作')
 if(x.builtin&&prefs.followMotion)add('wave','由 Motion 控制')
 if(!x.duration)add('layers','仅场景')
 summary.innerHTML=labels.join('')
}
function consolePage(){
 const x=current()
 if(!x){$('main').innerHTML='<div class="empty">'+I('layers',38)+'<h2>尚未接入舞台</h2>'+btn('library','前往舞台库','primary')+'</div>';return}
 const groups=x.musicTitle?[['person','演出与站位',cast],['camera','镜头与光学',camera],['sun','灯光与舞台环境',lights],['sound','音源',sound],['track','原生轨道检查器',inspect]]:[
  ...(x.builtin?[['sliders','动作与舞台定位',meni]]:[]),...(x.external?[['person','演出与站位',()=>'<p>此舞台没有可用的原生演出动作预设。</p>'],['camera','镜头与光学',()=>'<p>此舞台没有原生预设镜头，可使用自由视角。</p>'+sw('cam5','隔离原摄影背景碰撞',true)]]:[]),...(!x.external?[['person',x.motionDuration?'角色动作轨':'摄影站位',venue]]:[]),['sun','灯光与舞台环境',lights],...(x.duration&&!x.external?[['track','原生轨道检查器',inspect]]:[])]
 const tabs=groups.map(([k,t],i)=>{
  const short=({person:x.musicTitle?'站位':'角色',camera:'镜头',sun:'灯光',sound:'音源',track:'轨道',sliders:'定位'})[k]
  return btn('page:'+i,I(k,17)+'<span>'+t+'</span><span class="compact">'+short+'</span>',S.page===i?'on':'',t)
 }).join('')
 $('main').innerHTML=transport()+'<section class="desk panel"><div class="menu" aria-label="控制台分组">'+tabs+'</div><section class="group" aria-label="'+groups[S.page][1]+'">'+groups[S.page][2]()+'</section></section>'
 if($('#console-groups'))startInspector()
 $('.menu .on')?.setAttribute('aria-current','true')
}
function meni(){
 return sw('followMotion','跟随 Motion 动作')+'<p>'+(prefs.followMotion?'等待 Motion 加载动作，时间轴由 Motion 控制。':'使用舞台时间轴独立播放。')+'</p><div class="row"><h3>舞台定位</h3>'+btn('place','恢复初始位置','soft push')+'</div><div class="four">'+['X (cm)','Y (cm)','Z (cm)','朝向 (°)'].map((t,i)=>num('place'+i,t,0,1)).join('')+'</div><p>Y 正值升高，负值降低。</p>'+sw('grade','舞台调色')+'<div class="row"><input type="color" aria-label="舞台色调" data-key="tint" value="'+(prefs.tint||'#e0b8d6')+'">强度'+range('strength',0,200,prefs.strength??100,'调色强度')+'<output>'+(prefs.strength??100)+'%</output></div><div class="row flex">'+btn('gradeSave','保存调色','soft')+btn('gradeRead','读取调色','soft')+btn('gradeReset','恢复原色','soft')+'</div>'
}
const initial=()=>[{...defaults,y:22},{...defaults,y:8,size:34,characterSpacing:2}]
let styles=initial(),draft,lyricPrefs,lang=0,grade
function resetLyricDraft(){
 draft=structuredClone(styles)
 lyricPrefs={zh:prefs.zh??true,keep:prefs.keep??false}
}
function lyrics(){
 const line=draft[lang]
 const field=([k,t,type,min,max,step])=>{
  const id='ly:'+k, v=line[k]
  if(Array.isArray(type))return select(id,t,type,v)
  if(type==='checkbox')return sw(id,t,v)
  return `<label class="field">${t}<input type="${type}" data-key="${id}" value="${v}" ${type==='number'?'min="'+min+'" max="'+max+'" step="'+step+'"':''}></label>`
 }
 const editing=dialog.open&&dialog.classList.contains('styleDialog')
 const expanded=editing?$$('.styleForm details[open]').map(el=>el.querySelector('summary').textContent):[]
 const section=(title,items)=>grouped(title,'<div class="pair">'+items.map(field).join('')+'</div>',expanded.includes(title))
 const form=`<div class="row languageChoice"><div class="seg">${btn('lang:0','原文',lang?'':'on')+btn('lang:1','中文译文',lang?'on':'')}</div>${btn('resetLine',I('reset',14)+'恢复本行','restore push')}</div>
  <div class="pair">${fields.slice(0,6).map(field).join('')}</div>
  ${section('排版、颜色与描边',[...fields.slice(6,12),...fields.slice(19)])}
  ${section('投影',fields.slice(12,19))}`
 if(!editing){
  modal('叠加歌词样式',`<div class="stylePreview">
   <div class="sample"><div class="lyricsarea"></div><span>实时预览</span></div>
  </div>
  <div class="lyricOptions">${sw('lyrics:zh','叠加中文译文',lyricPrefs.zh)+sw('lyrics:keep','切换舞台时自动叠加',lyricPrefs.keep)}</div>
  <div class="styleForm">${form}</div>`,
  btn('originalStyle','恢复默认','restore')+btn('undoStyle','撤销更改','restore')+btn('close','取消','soft push')+btn('applyStyle','保存并应用','primary'),true)
  dialog.classList.add('styleDialog')
 }else{
  const focus=document.activeElement?.dataset.do
  $('.styleForm').innerHTML=form
  for(const k of ['zh','keep'])$('[data-key="lyrics:'+k+'"]').checked=lyricPrefs[k]
  if(focus)dialog.querySelector('[data-do="'+focus+'"]')?.focus({preventScroll:true})
 }
 paint()
}
let lastLine
function currentLine(){
 return current()?.cues?.find(c=>c[0]<=S.pos&&S.pos<c[1])
}
function paint(){
 lastLine=currentLine()
 const readout=$('.liveLyrics .lyricsarea')
 if(readout){
  readout.hidden=prefs.original===false
  readout.replaceChildren()
  if(!readout.hidden){
   const jp=document.createElement('div'),zh=document.createElement('div')
   jp.lang='ja'
   if(lastLine){
    jp.textContent=lastLine[2]
    zh.textContent=lastLine[3]||''
    readout.append(jp,zh)
   }else{
    const cues=current().cues
    jp.lang='zh-CN';jp.className='instrumental'
    jp.textContent=S.pos<cues[0][0]?'前奏':S.pos>=cues.at(-1)[1]?'尾奏':'间奏'
    readout.append(jp)
   }
  }
 }
 const box=$('dialog[open] .stylePreview .lyricsarea')
 if(!box)return
 const line=lastLine||current()?.cues?.find(c=>c[0]>S.pos)||current()?.cues?.at(-1)
 box.replaceChildren()
 if(!line||!box.clientWidth)return
 draft.forEach((s,i)=>{
   if(i&&!lyricPrefs.zh)return
   if(i&&!line?.[3])return
   const text=document.createElement('div')
   text.textContent=line?.[i+2]||'…'
   const face=fonts.find(f=>f[0]===s.font)?.[1]
   const factor=Math.max(.29,Math.min(box.clientWidth/1300,box.clientHeight/480))
   Object.assign(text.style,{fontFamily:s.font&&s.font!=='native'?'"'+face+'",sans-serif':'inherit',fontSize:s.size*factor+'px',letterSpacing:s.characterSpacing*factor+'px',lineHeight:Math.max(1,s.size*1.35+s.lineSpacing)*factor+'px',textAlign:s.alignment,color:s.color,opacity:s.opacity/100,fontWeight:s.bold?'bold':'normal',fontStyle:s.italic?'italic':'normal',webkitTextStroke:(s.outlineWidth*3)+'px '+s.outline,paintOrder:'stroke fill',textShadow:s.shadowEnabled?[s.shadowOffsetX*7+'px',s.shadowOffsetY*7+'px',s.shadowSoftness*6+'px',s.shadowColor+Math.round(s.shadowOpacity*2.55).toString(16).padStart(2,'0')].join(' '):'none'})
   Object.assign(text.style,{position:'absolute',left:s.x+'%',bottom:s.y+'%',width:s.width+'%',transform:'translateX(-50%)',filter:s.shadowEnabled?'drop-shadow(0 0 '+(s.shadowDilate+1)+'px '+s.shadowColor+')':''})
   box.append(text)
  })
}
window.addEventListener('resize',()=>{if(dialog.open&&dialog.classList.contains('styleDialog'))paint()})
// 吸顶区只占用原有页头与筛选栏的高度，切换视图或缩放时重新测量。
let pinTop=0, shelf=null
function syncShelf(){
 if(shelf)shelf.classList.toggle('pinned',shelf.getBoundingClientRect().top<=pinTop+.5)
}
function measureShelf(){
 shelf=$('.shelf')
 const header=$('header')
 pinTop=getComputedStyle(header).position==='sticky'?header.offsetHeight:0
 document.documentElement.style.setProperty('--header-height',pinTop+'px')
 document.documentElement.style.setProperty('--shelf-height',(shelf?.offsetHeight||0)+'px')
 syncShelf()
}
function firstResult(){
 if(shelf?.classList.contains('pinned'))window.scrollBy(0,$('#cards').getBoundingClientRect().top-pinTop-shelf.offsetHeight)
}
window.addEventListener('resize',measureShelf)
window.addEventListener('scroll',syncShelf,{passive:true})
function locateStage(){
 const id='#card'+S.active
 if(dialog.open)dialog.close()
 if(!$(id)){
  reset();S.source=Number(!!current().external)
  render()
 }
 const card=$(id),box=card.getBoundingClientRect(),inset=pinTop+shelf.offsetHeight
 const target=scrollY+box.top-inset-Math.max(0,(innerHeight-inset-box.height)/2)
 const top=Math.max(0,Math.min(target,document.documentElement.scrollHeight-innerHeight))
 const reduce=matchMedia('(prefers-reduced-motion: reduce)').matches
 card.querySelector('.cardDetail').focus({preventScroll:true})
 const highlight=()=>{
  if(!card.isConnected)return
  card.getAnimations().filter(a=>a.id==='locate').forEach(a=>a.cancel())
  card.animate([{boxShadow:'0 0 0 2px #91caff,0 0 24px #4097ff75'},{}],
   {id:'locate',duration:reduce?0:1250,easing:'ease-out'})
 }
 if(reduce||Math.abs(scrollY-top)<1){
  window.scrollTo(0,top);highlight();return
 }
 const start=performance.now()
 function onArrival(){
  if(!card.isConnected)return
  if(Math.abs(scrollY-top)<1)highlight()
  else if(performance.now()-start<2500)requestAnimationFrame(onArrival)
 }
 window.scrollTo({top,behavior:'smooth'})
 requestAnimationFrame(onArrival)
}
function render(scroll=false){
 inspector=null;top()
 if(S.view==='library')library()
 else{
  consolePage()
  $$('.placement input').forEach(bindPlacement)
 }
 moduleStates();sync();paint()
 if(scroll)window.scrollTo(0,0)
 measureShelf()
}
function sync(){
 const x=current()
 if(!x?.duration)return
 updateInspector();updateMotion();if(currentLine()!==lastLine)paint()
 const locked=x.builtin&&prefs.followMotion
 $$('.now').forEach(e=>{const value=fmt(S.pos);if(e.textContent!==value)e.textContent=value})
 $$('.playIcon').forEach(e=>{
  const state=S.playing?'pause':'play'
  if(e.dataset.state===state)return
  e.dataset.state=state
  e.innerHTML=I(state,e.closest('.mini')?14:18)
  e.closest('button').setAttribute('aria-label',S.playing?'暂停':'播放')
 })
 const position=$('#position')
 if(position){setClock(position,S.pos);position.disabled=!!locked}
 if($('#shortBar'))$('#shortBar').style.width=100*S.pos/x.duration+'%'
 $$('[data-do="play"],[data-do="prev"],[data-do="next"]').forEach(e=>{e.disabled=!!locked;if(locked)e.title='由 Motion 控制'})
 if($('[data-do="play"]')&&!locked)$('[data-do="play"]').title=S.playing?'暂停':'播放'
}
let then=performance.now()
setInterval(()=>{
 const now=performance.now(),dt=(now-then)/1000;then=now
 if(S.playing&&current()?.duration){
  S.pos+=dt
  if(S.pos>=current().duration){if(S.loop)S.pos%=current().duration;else{S.pos=current().duration;S.playing=false}}
  sync()
 }
 if(S.motion&&current()?.motionDuration&&prefs.follow===false){
  S.motionPos=((S.motionPos||0)+dt)%current().motionDuration;updateMotion()
 }
},80)
function reset(){Object.assign(S,{query:'',cat:0,saved:false,avail:'全部状态',sort:'默认顺序'})}
function navigate(view){
 if(dialog.open)dialog.close()
 S.view=view
 render(true)
}
document.addEventListener('click',e=>{
 if(e.target===dialog){const b=dialog.getBoundingClientRect();if(e.clientX<b.left||e.clientX>b.right||e.clientY<b.top||e.clientY>b.bottom)dialog.close()}
 const target=e.target.closest('[data-do]')
 if(!target)return
 const [a,n]=target.dataset.do.split(':'), i=Number(n)
 switch(a){
  case 'close':dialog.close();return
  case 'library':case 'console':navigate(a);return
  case 'dismiss':dismiss();return
  case 'cycleNotice':stack.prepend(stack.lastElementChild);syncNotices();return
  case 'update':updateNotice();return
  case 'abort':cancelTransfer(i);return
  case 'refresh':location.reload();return
  case 'source':S.source=i;reset();break
  case 'reset':reset();break
  case 'cat':S.cat=i;break
  case 'toTop':window.scrollTo({top:0,behavior:matchMedia('(prefers-reduced-motion: reduce)').matches?'instant':'smooth'});return
  case 'saved':S.saved=!S.saved;break
  case 'save':saved.has(i)?saved.delete(i):saved.add(i);if(dialog.open)details(i);if($('#cards'))cards();return
  case 'list':case 'grid':S.list=a==='list';break
  case 'filter':modal('筛选与排序',select('sort','排序方式',['默认顺序','按曲名','按时长'],S.sort)+select('avail','舞台状态',['全部状态','已就绪','需下载'],S.avail),btn('clear','恢复默认','soft')+btn('close','完成','primary'));return
  case 'clear':reset();dialog.close();break
  case 'detail':details(i);return
  case 'copyAsset':copyAsset(target);return
  case 'mute':
   if(!S.volume){S.volume=S.lastVolume||80;prefs.mute=false}
   else prefs.mute=!prefs.mute
   syncVolume();return
  case 'locate':locateStage();return
  case 'cache':checkCache();return
  case 'download':progress(i);return
  case 'folder':modal('舞台包目录','<code>GakuLoader / plugins / GakuStage / ExternalStage</code><p>预览仅展示目录和模拟导入的文件。</p>'+stages.filter(x=>x.external).map(x=>'<code>'+esc(x.id)+'</code>').join(''),btn('close','关闭','soft'));return
  case 'import':modal('导入舞台包','<p>输入示例文件名即可预览导入后的列表，不会读取本机文件。</p><input id="file" aria-label="舞台包文件名" value="Studio.bundle"><p id="error"></p>',btn('close','取消','soft')+btn('importDone','模拟导入','primary'));return
  case 'importDone':{
   const id=$('#file').value.trim()
   if(!/^[^\\/:*?"<>|]+\.(bundle|unity3d)$/i.test(id)||stages.some(x=>x.id===id)){$('#error').textContent='请使用未重复的 .bundle 或 .unity3d 文件名';return}
   stages.push({id,displayName:id.replace(/\.[^.]+$/,''),external:true});reset();dialog.close();toast('已添加示例舞台');break
  }
  case 'attach':case 'unmount':case 'mount':
   Object.assign(S,{active:a==='unmount'?-1:i,playing:false,pos:0,page:0,slot:0,fold:false,tq:'',motion:false,motionPos:0})
   prefs.original=true
   prefs.overlay=!!(current()?.cues?.length&&prefs.keep)
   dismiss('download'+i);trackData=null
   for(const key of Object.keys(prefs))if(/^(actor\d|group\d|gobo|角色站位|offset|follow$|摄影角色)/.test(key))delete prefs[key]
   navigate(a==='unmount'?'library':'console');toast(a==='unmount'?'已模拟还原摄影背景':'已模拟接入舞台');return
  case 'play':if(S.pos>=current().duration)S.pos=0;S.playing=!S.playing;sync();return
  case 'prev':case 'next':case 'seek':S.playing=false;S.pos=Math.max(0,Math.min(current().duration,a==='seek'?i:S.pos+(a==='next'?1:-1)/60));sync();return
  case 'fold':case 'loop':case 'motion':S[a]=!S[a];break
  case 'page':case 'slot':S[a]=i;break
  case 'restore':case 'place':for(let j=0;j<4;j++)delete prefs[(a==='place'?'place':'actor'+S.slot)+j];break
  case 'gradeSave':grade={grade:prefs.grade,tint:prefs.tint,strength:prefs.strength};toast('已保存到本次预览');return
  case 'gradeRead':if(!grade){toast('还没有保存的调色');return}Object.assign(prefs,grade);break
  case 'gradeReset':Object.assign(prefs,{grade:false,strength:100,tint:'#e0b8d6'});break
  case 'lyrics':resetLyricDraft();lang=0;lyrics();return
  case 'lang':lang=i;lyrics();return
  case 'resetLine':draft[lang]=initial()[lang];lyrics();return
  case 'undoStyle':resetLyricDraft();lyrics();return
  case 'originalStyle':draft=initial();lyrics();return
  case 'applyStyle':
   styles=draft;Object.assign(prefs,lyricPrefs)
   dialog.close();toast('叠加样式已保存到本次预览');return
 }
 render()
 if(['source','reset','cat','saved','list','grid','clear'].includes(a))firstResult()
})
document.addEventListener('input',e=>{
 const el=e.target,{id,value:v}=el,key=el.dataset.key
 if(el.closest('.placement'))return
 if(id==='query'){S.query=v;cards();firstResult();return}
 if(el.type==='range')fillRange(el)
 if(el.closest('#stage-track-inspector'))return
 if(el.type==='range'){
  if(id==='position'){S.pos=+v;sync()}
  else if(id==='motion'){S.motionPos=+v;updateMotion()}
  else if(id==='volume'){
   S.volume=+v
   if(S.volume)S.lastVolume=S.volume
   prefs.mute=false;syncVolume()
  }else{prefs[id]=+v;el.nextElementSibling.textContent=v+'%'}
  return
 }
 if(!key)return
 const [k,param]=key.split(':'),val=el.type==='checkbox'?el.checked:el.type==='number'?Math.max(+el.min||-Infinity,Math.min(+el.max||Infinity,+v)):v
 if(k==='lyrics'){lyricPrefs[param]=val;paint();return}
 if(k==='ly'){if(el.validity.valid){draft[lang][param]=val;paint()}return}
 if(k==='cover'||k==='voice'){
  (k==='cover'?covers:versions)[param]=v
  // 只更新对应封面，保持鼠标焦点、选择框和滚动位置不变。
  $$('img[data-art="'+param+'"]').forEach(img=>{
   const src=art(+param,img.dataset.kind)
   if(img.getAttribute('src')!==src)img.src=src
  })
  $$('select[data-key="'+key+'"]').forEach(select=>{select.value=v})
  return
 }
 if(['sort','avail','ids','scene','camera'].includes(k))S[k]=val
 prefs[key]=val
 if(k==='scene')return
 if(k==='camera'){cameraNotice(val);return}
 if(k==='ids'){document.body.classList.toggle('showIds',val);return}
 if(k==='tint'){prefs.grade=true;$('[data-key="grade"]').checked=true}
 if(k==='followMotion'&&val){S.playing=false;S.pos=0}
 if(k==='follow'||k==='摄影角色')S.motion=false
 if(/^actor\d$/.test(k)&&val!==people[0])for(let n=0;n<current().slots;n++)if('actor'+n!==k&&chosenActor(n)===val)prefs['actor'+n]=people[0]
 moduleStates()
 if(/^actor\d$/.test(k)&&(prefs.auto??true)&&current().versions?.length){
  const id=Object.keys(stageCharacters).find(id=>stageCharacters[id]===val)
  versions[S.active]=current().versions.includes(id)?id:''
  render();return
 }
 if(['sort','avail','followMotion'].includes(k)||/^actor\d(layout)?$/.test(k)){render();firstResult()}
 if(k==='original'||k==='overlay'){
  if(k==='original'&&!val){prefs.overlay=false;$('.liveLyrics [data-key="overlay"]').checked=false}
  if(k==='overlay'&&val){prefs.original=true;$('.liveLyrics [data-key="original"]').checked=true}
  paint()
 }
})
document.addEventListener('keydown',e=>{
 if(dialog.open||e.target.matches('input,select'))return
 if(e.key==='/'&&$('#query')){e.preventDefault();$('#query').focus()}
})
render()
})()

