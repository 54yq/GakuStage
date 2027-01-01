const path=require('path'),fs=require('fs'),assert=require('assert')
const {chromium}=require(process.env.PLAYWRIGHT_CORE||'playwright-core')
const root=path.resolve(process.argv[2]),installed=path.resolve(process.argv[3]||root),out=process.argv[4]
const data=JSON.parse(fs.readFileSync(root+'/native_live_stages.json'))
const rooms=[0,1,2,3].map(i=>'env_3d_prod_audition-0'+i+'-00-noon')
for(const id of rooms)if(!data.stages.some(x=>x.id===id))data.stages.push({id})
;(async()=>{
const {sharesEndingPerformance}=await import('../frontend/ending-session.js')
const choices=data.endings.flatMap(c=>c.endingChoices.map(v=>({...v,number:c.id})))
let shared=0, separate=0
for(const a of choices)for(const b of choices){
 if(a===b)continue
 const sameSong=a.number===b.number&&a.artId===b.artId
 const reuse=sharesEndingPerformance(a,b)
 assert.equal(reuse,sameSong&&a.timeline===b.timeline,a.version+' -> '+b.version)
 if(reuse)shared++
 else if(sameSong)separate++
}
assert.deepEqual([shared,separate],[494,546])
console.log('PASS ending singer pairs',shared,separate)
const browser=await chromium.launch({executablePath:'C:/Program Files/Google/Chrome/Application/chrome.exe',headless:true})
try{
const page=await browser.newPage({viewport:{width:1200,height:1020}})
page.setDefaultTimeout(6000)
const errors=[];page.on('pageerror',e=>errors.push(e.message))
await page.route('**/*',r=>{
 const url=new URL(r.request().url()), f=decodeURIComponent(url.pathname)
 const p=[root,installed].map(x=>x+f).find(x=>fs.existsSync(x)&&fs.statSync(x).isFile())
 return p?r.fulfill({path:p}):r.abort()
})
const urlFor=await require('./mock_stage_covers.cjs')(page,data)
await page.addInitScript(ids=>{
 let cb,state={mountStatus:0,sourceKind:0,timelinePreparation:true,performers:[]}
 window.calls=[]
 window.ops=[]
 window.read=()=>state
 window.setState=fields=>Object.assign(state,fields)
 window.chrome.webview={addEventListener:(n,f)=>{if(n==='message')cb=f},postMessage:({id,method,params})=>{
 if(method==='stage.mountNative'){window.calls.push(params);state={...state,mountStatus:1,sourceKind:1,activeStageId:params.id,examMusic:params.examMusic,examMusicDuration:params.examMusic?153:0,audioTime:91,performanceVersion:params.version,nativeTimeline:true,duration:80,endingCameraCount:params.version.startsWith("ending-001")?0:6,endingCameraIndex:0,cameraPresetReady:true,
   performers:[{id:101,label:'mdl_chr_ttmr-base-0000_face'},{id:102,label:'hski'},{id:103,label:'unknown'}],
   time:0,playing:false,performancePlacements:[{ready:false,hasLayout:true,followLayout:true}],presetCast:[0,0,0],
   enabledTracks:7,availableStageTracks:7,availableLightingGroups:7,enabledLightingGroups:7,
   autoVocalActor:true,audioReady:true,actorPresetReady:true,performanceActorSlots:[true,false,false]}}
 if(method==='stage.performance.set'){
  window.ops.push(params)
  if(params.target==='vocalVersion')state.performanceVersion=params.version
  if(params.target==='examMusic'){state.examMusic=params.version;state.audioReady=!!params.version;state.audioTime=0;state.examMusicDuration=params.version?135:0}
  if(params.target==='actor'){state.presetCast[0]=params.actor;state.performancePlacements[0].ready=!!params.actor}
  if(params.target==='placement')Object.assign(state.performancePlacements[0],params)
  if(params.target==='autoVocalActor')state.autoVocalActor=params.enabled
 }
 if(method==='stage.console.settings'&&params.value===false)state[params.key==='track'?'enabledTracks':'enabledLightingGroups']&=~(1<<params.track)
 if(method==='stage.native.transport'){
  if(params.operation==='seekMusic'&&params.examMusic===state.examMusic)state.audioTime=params.seconds
  if(params.operation==='seek'){state.time=params.seconds;state.playing=!params.pause}
  if(params.operation==='play')state.playing=params.value
 }
 if(method==='stage.performance.set' && params.target==='endingCamera'){window.sel=params.index;state.endingCameraIndex=params.index}
 if(method==='stage.cache.prepare'){window.prepared=params;state.failed=[]}
 if(method==='stage.status' && params.coverKeys)state.coverUpdates=window.coverReply(params.coverKeys)
 const result=method==='stage.native.available'?{ids}:state
 setTimeout(()=>cb({data:{id,type:'response',ok:true,result}}),0)
 }}
},data.stages.map(v=>v.id).concat(data.endings.flatMap(c=>c.endingChoices.map(v=>v.scene))))
// Native availability lists physical scenes. Card indices include the virtual exam entries.
const {songCatalog}=await import('../frontend/ending-songs.js')
data.stages=songCatalog(data)
await page.goto('https://local.test/index.html')

await page.locator('#cards article .cardJacket').first().waitFor()
const art=JSON.parse(fs.readFileSync(path.join(__dirname,'../frontend/stage-art.json')))
const badges=await page.locator('#cards article').evaluateAll(cards=>cards.map(c=>[c.id,c.querySelector('.pic .liveDuration')?.textContent]))
let timed=0
for(const [id,text] of badges){
 const stage=data.stages[Number(id.slice(4))]
 const seconds=stage.duration??art[stage.id]?.duration
 if(seconds)timed++
 assert.equal(text,seconds?[Math.floor(seconds/60),Math.floor(seconds%60)].map(v=>String(v).padStart(2,'0')).join(':'):null,id)
}
assert(timed>1)
console.log('PASS cover durations',timed)
const order=page.getByRole('group',{name:'排序',includeHidden:true})
await order.getByText('按时长',{exact:true}).evaluate(b=>b.click())
const secondsById=id=>{
 const stage=data.stages[Number(id.slice(4))]
 return stage.duration??art[stage.id]?.duration??0
}
const sorted=badges.map(([id])=>id).sort((a,b)=>secondsById(b)-secondsById(a))
await page.waitForFunction(ids=>JSON.stringify([...document.querySelectorAll('#cards article')].map(c=>c.id))===JSON.stringify(ids),sorted,{timeout:3000})
await order.getByText('默认顺序',{exact:true}).evaluate(b=>b.click())
console.log('PASS duration sort')

async function verifyCover(ext){
 const link=page.getByRole('button',{name:'下载背景图',exact:true})
 await link.waitFor()
 const src=await page.locator('dialog .stageArt img').getAttribute('src')
 assert(src.endsWith(ext))
 const [file]=await Promise.all([page.waitForEvent('download'),link.click()])
 assert(file.suggestedFilename().endsWith(path.parse(src).name+'.png'))
 const png=fs.readFileSync(await file.path())
 assert.equal(png.subarray(0,8).toString('hex'),'89504e470d0a1a0a')
 const w=await page.locator('dialog .stageArt img').evaluate(im=>im.naturalWidth)
 assert.equal(png.readUInt32BE(16),w)
 assert.equal(png.readUInt32BE(20),w*9/16)
 if(out)fs.writeFileSync(path.join(out,'background-'+w+'.png'),png)
 assert(await page.locator('dialog.stageDetails').isVisible())
 console.log('Background PNG OK',file.suggestedFilename())
}
const atbm=data.stages.findIndex(s=>s.id==='env_3d_live_atbm001-00-noon')
await page.locator('#card'+atbm+' .cardDetail').click()
await verifyCover('.png')
if(out)await page.locator('dialog.stageDetails').screenshot({path:path.join(out,'cover-detail.png')})
await page.keyboard.press('Escape')
await page.locator('[data-category="结局舞台"]').click()

const tab=name=>page.locator('[data-category="'+name+'"]').click()
const all=()=>tab('ALL'), endings=()=>tab('结局舞台')
const modes=page.locator('#cards select[data-key^="mode:"]')
const defaults=async expected=>{
 assert.equal(await modes.count(),17)
 assert(await modes.evaluateAll((xs,v)=>xs.every(x=>x.value===v),expected))
}
const snap=async name=>{
 if(!out)return
 await page.evaluate(()=>Promise.all([...document.querySelectorAll('#cards img')].filter(im=>im.getBoundingClientRect().top<innerHeight).map(im=>im.decode())))
 await page.screenshot({path:path.join(out,name+'.png')})
}
await defaults('01')
assert.equal(await page.locator('#cards article').count(),17)
assert.equal(await page.locator('#cards select[data-key^="ending:"]').count(),3)
assert(await page.locator('#cards select[data-key^="ending:"]').evaluateAll(xs=>xs.every(x=>x.value==='auto-01')))
const initialInfo=await page.locator('#cards article .meta').first().textContent()
assert(initialInfo.includes('白天'))
const first=page.locator('#cards article').first()
const autoModes=[]
for(const n of ['04','01','02','03','01']){
 await first.locator('select[data-key^="mode:"]').selectOption(n)
 autoModes.push(await first.locator('select[data-key^="ending:"]').inputValue())
}
assert.deepEqual(autoModes,['auto-04','auto-01','auto-02','auto-03','auto-01'])
await snap('endings')
const choices=data.endings.flatMap(c=>c.endingChoices)
const card=v=>page.locator('#card'+data.stages.findIndex(s=>s.id===v.artId))
const mode=v=>card(v).locator('select[data-key^="mode:"]')
const original=new Map(require('../data/ending-thumbnails.json').map(([timeline,id])=>[timeline+'|'+id.split('-')[2],id]))
const cover=v=>{
 const id=original.get(v.timeline+'|'+v.actor)
 assert(id && id===v.thumbnailAssetId)
 assert.equal(id.split('_').pop()[0],'abcd'[Number(v.version.slice(8,10))-1])
 return urlFor(id)
}
const choose=async v=>{
 const tile=card(v), number=v.version.slice(8,10)
 if(await mode(v).inputValue()!==number)await mode(v).selectOption(number)
 const actor=tile.locator('select[data-key^="ending:"]')
 if(await actor.count())await actor.selectOption(v.version)
 else assert.equal(await tile.locator('.fixedSource').textContent(),v.label.split(' · ')[0])
 const image=tile.locator('.pic img')
 const song=data.stages.find(x=>x.id===v.artId).musicTitle
 const full=[song,'结局 '+number,v.label.split(' · ')[0]].join(' · ')
 assert.equal(await tile.locator('strong').textContent(),song)
 assert.equal(await tile.locator('strong').getAttribute('title'),full)
 assert.equal(await image.getAttribute('alt'),full)
 await image.scrollIntoViewIfNeeded()
 await page.waitForFunction(([key,url])=>document.querySelector('img[data-cover-key="'+key+'"]')?.getAttribute('src')===url,[v.thumbnailAssetId,cover(v)])
 assert.equal(await image.getAttribute('src'),cover(v))
 await image.evaluate(async img=>{img.loading='eager';await img.decode()})
 assert.equal(await tile.locator('.asset').textContent(),v.timeline)
}
for(const v of choices)await choose(v)
console.log('Verified',choices.length,'versions, actors, scenes and thumbnail decodes')
const initial=choices.find(v=>v.version==='ending-003-hski-all-001')
await choose(initial)
await all()
await defaults('')
assert.equal(await page.locator('#cards article .meta').first().textContent(),initialInfo)
assert.equal(await page.locator('#cards article').count(),82)
assert.equal(await page.locator('#cnt-all').textContent(),'82')
assert.equal(await page.locator('#cnt-standalone').textContent(),'15')
assert.equal(await page.locator('option[value=venue]').count(),0)
await tab('考试舞台')
const hif='env_3d_prod_hifstage-00-00-noon'
const exams=[...['','-exam-easy','-exam-hard','-exam-veryhard'].map(s=>'env_3d_live_audition-00-00-noon'+s),
 ...['00-evening','00-noon','01-noon'].map(s=>'env_3d_live_courtyard-00-'+s),hif,hif+'-exam-final02',...rooms.slice(0,3),
 rooms[2]+'-exam-easy',rooms[2]+'-exam-hard',rooms[3]]
assert.deepEqual(await page.locator('#cards .asset').allTextContents(),exams)
assert.equal(await modes.count(),0)
for(const id of exams){
 const tile=card({artId:id})
 assert.equal(await tile.locator('.go').count(),1)
 await tile.locator('.cardDetail').click()
 const detail=await page.locator('dialog .detailName p').textContent()
 assert.match(detail,/站位/)
 if(id.startsWith(rooms[2])||id===rooms[3])assert.match(detail,/决赛 · 原版灯光与大屏/)
 await page.keyboard.press('Escape')
}
await all()
assert.equal(await page.locator('.fixedMode').count(),data.stages.filter(x=>x.musicTitle).length-17)
const regularImage=await card(initial).locator('.pic img').getAttribute('data-cover-key')
assert(regularImage.endsWith('_live'))
await choose(initial)
await mode(initial).selectOption('')
assert.equal(await card(initial).locator('.pic img').getAttribute('data-cover-key'),regularImage)
await choose(initial)
await choose(choices.find(v=>v.version==='ending-001-hski-all-016'))
await snap('all-live')
await card(initial).locator('.cardDetail').click()
assert.equal(await page.locator('dialog .detailName h3').textContent(),'初')
assert.equal(await page.locator('dialog .detailName p').textContent(),'结局 03 · 花海咲季 · 学园花园')
assert.equal(await page.locator('dialog .stageArt img').getAttribute('src'),cover(initial))
await verifyCover('.png')
assert.equal(await page.locator('dialog select[data-key^="mode:"]').inputValue(),'03')
await page.keyboard.press('Escape')
await page.mouse.move(1,1)
for(const width of [380,480,640,820,1000,1280,1200]){

 await page.setViewportSize({width,height:1020})
 if(width>=1000){
  const box=await page.locator('#cards').boundingBox()
  const first=await page.locator('#cards article').evaluateAll(xs=>xs.slice(0,4).map(x=>x.getBoundingClientRect().toJSON()))
  assert(first[0].y===first[2].y&&first[3].y>first[2].y)
  assert(Math.abs(first[0].left-box.x)<1&&Math.abs(first[2].right-box.x-box.width)<1)
 }
 const styles=await page.locator('#cards .liveMode').evaluateAll(nodes=>nodes.map(n=>{
  const el=n.querySelector('select')||n, s=getComputedStyle(el)
  return [s.backgroundColor,s.borderColor,s.color,s.fontFamily,s.fontSize,s.lineHeight,s.paddingLeft,s.justifyContent].join('|')
 }))
 assert.equal(new Set(styles).size,1,JSON.stringify([...new Set(styles)]))
 assert(await page.locator('#cards .cardName').evaluateAll(nodes=>nodes.every(n=>{
  const b=n.querySelector('button'), t=n.querySelector('strong'), r=b.getBoundingClientRect(),a=t.getBoundingClientRect()
  return b.textContent==='详情'&&parseFloat(getComputedStyle(b).fontSize)>0&&a.width>0&&
    r.left>=a.right-1&&Math.abs((a.top+a.bottom-r.top-r.bottom)/2)<=1&&getComputedStyle(t).textOverflow==='ellipsis'
 })), 'title and detail at '+width)
 assert(await page.locator('#cards .liveMode').evaluateAll(nodes=>nodes.every(n=>n.getBoundingClientRect().right<=n.closest('article').getBoundingClientRect().right+1)))
}
await endings();await defaults('01')
await page.locator('[data-do=list]').first().click()
await defaults('01')
await page.locator('[data-do=grid]').first().click()
await choose(initial)
await page.locator('[data-library=external]').click()
await page.locator('[data-library=internal]').click()
await defaults('')
assert.deepEqual(await page.evaluate(()=>window.calls),[])
await endings()
await choose(initial)
await card(initial).locator('.go').click()
await page.waitForFunction(()=>window.calls.length===1)
assert.deepEqual(await page.evaluate(()=>window.prepared),await page.evaluate(()=>window.calls[0]))
assert.deepEqual(await page.evaluate(()=>window.calls[0]),{id:initial.scene,version:initial.version})
await page.waitForFunction(()=>document.querySelector('#stage-ending-camera').options.length===6)
await page.locator('[data-page=library]').click()
await defaults('')
assert((await page.locator('#hero').textContent()).includes('结局 03'))
await endings();await defaults('01')
await all();await defaults('')
assert.equal(await page.evaluate(()=>window.calls.length),1)
await page.locator('#hero .detailCue').click()
assert.equal(await page.locator('dialog select[data-key^="mode:"]').inputValue(),'03')
await page.keyboard.press('Escape')
assert.equal(await page.evaluate(()=>window.calls.length),1)
await page.locator('[data-page=console]').click()
await page.waitForFunction(()=>document.querySelector('#track-coverage').textContent.includes('条源轨'))
const singer='#performance-vocal-version',actor='#performance-actor-0'
assert.equal(await page.locator(singer+' option[value=""]').textContent(),'自动匹配')
const alt='ending-003-ttmr-all-001'
const dispatch=async (selector,value)=>{
 await page.waitForFunction(sel=>!document.querySelector(sel).disabled,selector)
 await page.locator(selector).selectOption(String(value),{force:true})
}
assert.equal(await page.locator(singer+' option').count(),15)
assert.equal(await page.evaluate(()=>window.read().presetCast[0]),102)
await page.evaluate(()=>window.setState({time:18.75,playing:true,endingCameraIndex:4,enabledLightingGroups:5,enabledTracks:6,
 performancePlacements:[{ready:true,hasLayout:true,followLayout:true,x:.25,y:0,z:0,yaw:12}]}))
await page.waitForFunction(()=>document.querySelector('#stage-ending-camera').value==='4')
await dispatch(singer,alt)
await page.waitForFunction(()=>window.read().presetCast[0]===101&&window.read().playing)
const result=await page.evaluate(()=>window.read())
assert.equal(result.performanceVersion,alt)
await page.waitForFunction(()=>!document.querySelector('#performance-vocal-version').disabled && document.querySelector('#performance-vocal-version').value==='ending-003-ttmr-all-001')
assert.equal(await page.locator('#console-stage-name').textContent(),'初')
await page.waitForFunction(url=>document.querySelector('#console-thumb').style.backgroundImage.includes(url.slice(1)),urlFor(initial.artId+'_ttmr_jacket'))
assert.equal(result.endingCameraIndex,4)
assert.equal(result.enabledLightingGroups,5)
assert.equal(result.enabledTracks,6)
assert.equal(result.time,18.75)
assert.equal(result.performancePlacements[0].x,.25)
assert(result.performancePlacements[0].followLayout)
await page.evaluate(()=>window.setState({playing:false}))
await dispatch(actor,102)
await page.waitForFunction(()=>window.read().performanceVersion==='ending-003-hski-all-001'&&window.read().presetCast[0]===102)
await dispatch(singer,alt)
await page.waitForFunction(()=>window.read().performanceVersion==='ending-003-ttmr-all-001'&&window.read().time===18.75)
assert.equal(await page.evaluate(()=>window.read().presetCast[0]),102)
await dispatch(actor,0)
await page.waitForFunction(()=>!window.read().presetCast[0])
await dispatch(singer,initial.version)
await page.waitForFunction(()=>window.calls.length===5&&window.read().time===18.75)
assert.equal(await page.evaluate(()=>window.read().presetCast[0]),0)
assert(await page.evaluate(()=>window.calls.every(x=>x.version.startsWith('ending-003-')&&x.version.endsWith('-all-001'))&&!window.ops.some(x=>x.target==='vocalVersion')))
console.log('PASS same ending singer, auto/manual cast, unbind, lighting, mark, camera, resume')
await dispatch(actor,102)
await page.waitForFunction(()=>window.read().presetCast[0]===102)
for(const n of ['04','01','02']){
 const version='ending-0'+n+'-hski-all-001'
 await dispatch('#stage-ending-version',version)
 await page.waitForFunction(v=>window.read().performanceVersion===v&&window.read().presetCast[0]===102&&
   !document.querySelector('#performance-vocal-version').disabled,version)
 assert.equal(await page.evaluate(()=>window.read().time),0)
 assert.equal(await page.locator(singer).inputValue(),version)
 assert.equal(await page.locator('#stage-ending-camera').evaluate(x=>x.hidden),n==='01')
}
console.log('PASS switch ending 03/04/01/02, same singer and original mark')
await page.locator('[data-page=library]').click()
await endings()
const autoCard=card(initial)
await autoCard.locator('.go').click()
await page.waitForFunction(()=>window.read().performanceVersion==='ending-001-hski-all-001'&&window.read().presetCast[0]===102)
assert.equal(await page.locator(singer).inputValue(),'')
const mountsBefore=await page.evaluate(()=>window.calls.length)
await dispatch(actor,101)
await page.waitForFunction(()=>window.read().performanceVersion==='ending-001-ttmr-all-001'&&window.read().presetCast[0]===101)
assert.equal(await page.locator(singer).inputValue(),'')
await dispatch(singer,'ending-001-hski-all-001')
await page.waitForFunction(()=>window.read().performanceVersion==='ending-001-hski-all-001'&&window.read().presetCast[0]===101)
await dispatch(singer,'')
await page.waitForFunction(()=>window.read().performanceVersion==='ending-001-ttmr-all-001'&&window.read().presetCast[0]===101)
assert.equal(await page.evaluate(()=>window.calls.length),mountsBefore)
for(const n of ['04','02','03','01']){
 const matched='ending-0'+n+'-ttmr-all-001'
 await dispatch('#stage-ending-version',matched)
 await page.waitForFunction(v=>window.read().performanceVersion===v&&window.read().presetCast[0]===101&&
  !document.querySelector('#performance-vocal-version').disabled,matched)
 assert.equal(await page.locator(singer).inputValue(),'')
 const picked='ending-0'+n+'-hski-all-001'
 await dispatch(singer,picked)
 await page.waitForFunction(v=>window.read().performanceVersion===v&&document.querySelector('#performance-vocal-version').value===v,picked)
 assert.equal(await page.evaluate(()=>window.read().presetCast[0]),101)
 await dispatch(singer,'')
 await page.waitForFunction(v=>window.read().performanceVersion===v&&!document.querySelector('#performance-vocal-version').disabled,matched)
 assert.equal(await page.locator(singer).inputValue(),'')
}
const swaps=await page.evaluate(()=>window.ops.filter(x=>x.target==='vocalVersion'))
assert(swaps.length>=5 && swaps.every(x=>x.version.startsWith('ending-001-')))
console.log('PASS all four auto / explicit / auto, bound actor and ending retained')
console.log('PASS automatic, manual and restored vocal match, stable metadata, three columns and detail alignment')
await page.locator('[data-page=library]').click()
await tab('考试舞台')
for (const id of exams){
 const bgm=card({artId:id}).locator('select[data-key^="examMusic:"]')
 if(id.includes('courtyard')){
  assert.equal(await bgm.inputValue(),id.includes('00-01-noon')?'sud_bgm_produce_3rd-selection-audition-01':'')
  await bgm.selectOption('sud_bgm_produce_audition-02')
 }
 await card({artId:id}).locator('img[data-kind=live]').first().evaluate(img=>img.decode())
 const expected=await bgm.inputValue()
 assert.equal(expected,'sud_bgm_produce_'+(id.includes('courtyard')?'audition-02':id.endsWith('final02')?'3rd-final-audition-09':id===hif?'3rd-final-audition-01':'2nd-audition-001'))
 await card({artId:id}).locator('.go').click()
 await page.waitForFunction(id=>window.calls.at(-1)?.id===id,id)
 assert.equal(await page.evaluate(()=>window.calls.at(-1).version),'')
 assert.equal(await page.evaluate(()=>window.calls.at(-1).examMusic),expected)
 await page.locator('.hero .visual > img').evaluate(img=>img.decode())
 assert.equal(await page.locator('.hero .placeholder').count(),0)
 await page.waitForFunction(v=>document.querySelector('#performance-vocal-version').value===v,expected)
 assert.equal(await page.locator(singer+' option').count(),16)
 await page.waitForFunction(()=>document.querySelector('#transport-position').max==='153')
 const bar=page.locator('#transport-position')
 assert.equal(await bar.inputValue(),'91')
 await bar.evaluate(e=>{e.value='120';e.dispatchEvent(new Event('change',{bubbles:true}))})
 await page.waitForFunction(()=>window.read().audioTime===120)
 assert.equal(await page.evaluate(()=>window.read().time),0)
 const count=await page.evaluate(()=>window.calls.length)
 const alternate='sud_bgm_produce_3rd-final-audition-'+(id.endsWith('final02')?'01':'09')
 await dispatch(singer,alternate)
 await page.waitForFunction(v=>window.read().examMusic===v,alternate)
 await page.waitForFunction(()=>document.querySelector('#transport-position').max==='135')
 assert.equal(await bar.inputValue(),'0')
 await dispatch(singer,'')
 await page.waitForFunction(()=>document.querySelector('#transport-position').max==='80')
 await page.waitForFunction(()=>window.read().examMusic===''&&!document.querySelector('#performance-vocal-version').disabled)
 await dispatch(singer,expected)
 await page.waitForFunction(v=>window.read().examMusic===v,expected)
 assert.equal(await page.evaluate(()=>window.calls.length),count)
 await page.locator('[data-page=library]').click()
 await tab('考试舞台')
}
console.log('PASS exam routes and version isolation')
assert.deepEqual(errors,[])
console.log('PASS filter entry/exit, regular Live, list, external library, mount, six cameras and playback isolation')
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1})

