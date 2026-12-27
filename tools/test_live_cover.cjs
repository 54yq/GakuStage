const path=require('path'),fs=require('fs'),assert=require('assert')
const {chromium}=require(process.env.PLAYWRIGHT_CORE||'playwright-core')
const root=path.resolve(process.argv[2]),installed=path.resolve(process.argv[3]||root),out=process.argv[4]
const data=JSON.parse(fs.readFileSync(root+'/native_live_stages.json'))
;(async()=>{
const browser=await chromium.launch({executablePath:'C:/Program Files/Google/Chrome/Application/chrome.exe',headless:true})
try{
const page=await browser.newPage({viewport:{width:1200,height:1020}})
page.setDefaultTimeout(2600)
const errors=[];page.on('pageerror',e=>errors.push(e.message))
await page.route('**/*',r=>{
 const url=new URL(r.request().url()), f=decodeURIComponent(url.pathname)
 if(f==='/covers/octo-'+ 'a'.repeat(32)+'.png')
   return r.fulfill({path:installed+'/covers/img_general_live_music-all-hski-001_a.png'})
 const p=[root,installed].map(x=>x+f).find(x=>fs.existsSync(x)&&fs.statSync(x).isFile())
 return p?r.fulfill({path:p}):r.abort()
})
await page.addInitScript(ids=>{
 let cb,state={mountStatus:0,sourceKind:0,timelinePreparation:false,performers:[]}
 window.calls=[]
 window.ops=[]
 window.read=()=>state
 window.setState=fields=>Object.assign(state,fields)
 window.chrome.webview={addEventListener:(n,f)=>{if(n==='message')cb=f},postMessage:({id,method,params})=>{
 if(method==='stage.mountNative'){window.calls.push(params);state={...state,mountStatus:1,sourceKind:1,activeStageId:params.id,performanceVersion:params.version,nativeTimeline:true,duration:80,endingCameraCount:params.version.startsWith("ending-001")?0:6,endingCameraIndex:0,cameraPresetReady:true,
   performers:[{id:101,label:'mdl_chr_ttmr-base-0000_face'},{id:102,label:'hski'},{id:103,label:'unknown'}],
   time:0,playing:false,performancePlacements:[{ready:false,hasLayout:true,followLayout:true}],presetCast:[0,0,0],
   enabledTracks:7,availableStageTracks:7,availableLightingGroups:7,enabledLightingGroups:7,
   autoVocalActor:true,audioReady:true,actorPresetReady:true,performanceActorSlots:[true,false,false]}}
 if(method==='stage.performance.set'){
  window.ops.push(params)
  if(params.target==='actor'){state.presetCast[0]=params.actor;state.performancePlacements[0].ready=!!params.actor}
  if(params.target==='placement')Object.assign(state.performancePlacements[0],params)
  if(params.target==='autoVocalActor')state.autoVocalActor=params.enabled
 }
 if(method==='stage.console.settings'&&params.value===false)state[params.key==='track'?'enabledTracks':'enabledLightingGroups']&=~(1<<params.track)
 if(method==='stage.native.transport'){
  if(params.operation==='seek'){state.time=params.seconds;state.playing=!params.pause}
  if(params.operation==='play')state.playing=params.value
 }
 if(method==='stage.performance.set' && params.target==='endingCamera'){window.sel=params.index;state.endingCameraIndex=params.index}
 if(method==='stage.cache.prepare')window.calls.push('wrong-cache')
 const result=method==='stage.native.available'?{ids}:state
 setTimeout(()=>cb({data:{id,type:'response',ok:true,result}}),0)
 }}
},data.stages.map(v=>v.id).concat(data.endings.flatMap(c=>c.endingChoices.map(v=>v.scene))))
await page.goto('https://local.test/index.html')

await page.locator('#cards article .cardJacket').first().waitFor()
const card=page.locator('#card0')
const select=card.locator('select[data-key="voice:0"]')
await select.selectOption('vocal-hski')
const src=()=>card.locator('.pic img').first().getAttribute('src')
console.log(await src(),errors)
assert((await src()).includes('hski_live'))
await card.locator('.pic').hover()
await card.locator('.artSwitch').click()
assert(!(await src()).includes('hski_live'))
await select.selectOption('vocal-ttmr')
assert((await src()).includes('ttmr_live'))
await select.selectOption('')
assert((await src()).endsWith('noon_live.webp'))
await select.selectOption('vocal-ttmr')
await card.locator('.go').click()
await page.waitForFunction(()=>document.querySelector('#console-thumb').style.backgroundImage.includes('ttmr_jacket'))
await page.evaluate(()=>window.setState({performanceSinger:'hski',performanceVersion:'',automaticVocal:true}))
await page.waitForFunction(()=>document.querySelector('#console-thumb').style.backgroundImage.includes('hski_jacket'))
const thumb=page.locator('#console-thumb')
await thumb.hover()
await thumb.locator('button').click()
assert(!(await thumb.getAttribute('style')).includes('hski_jacket'))
await thumb.locator('button').click()
assert((await thumb.getAttribute('style')).includes('hski_jacket'))
await page.evaluate(()=>window.setState({coverUpdates:{'env_3d_live_all001-00-noon_hski_jacket':'a'.repeat(32)}}))
await page.waitForFunction(()=>document.querySelector('#console-thumb').style.backgroundImage.includes('octo-'))
await page.evaluate(()=>window.setState({coverUpdates:{}}))
await page.waitForFunction(()=>document.querySelector('#console-thumb').style.backgroundImage.includes('hski_jacket'))
for(const code of ['amao','ssmk']){
 const index=data.stages.findIndex(x=>x.musicId==='music-all-016-inst')
 const entry=data.endings.flatMap(x=>x.endingChoices).find(x=>x.artId===data.stages[index].id&&x.actor===code)
 assert.equal(entry.thumbnailAssetId,'img_general_live_music-all-'+code+'-016_a')
 const sizes=await page.evaluate(async ([id,actor,end])=>Promise.all(
   [id+'_'+actor+'_jacket.webp',id+'_'+actor+'_live.webp',end+'.png'].map(async name=>{
     const img=new Image(); img.src='./covers/'+name; await img.decode()
     return [img.naturalWidth,img.naturalHeight]
   })),[data.stages[index].id,code,entry.thumbnailAssetId])
 assert.deepEqual(sizes,[[1024,1024],[1024,512],[256,128]])
}
console.log('PASS live Octo override, rollback and Rev116 six images')
await page.evaluate(()=>window.setState({mountStatus:0,sourceKind:0,activeStageId:''}))
await page.waitForFunction(()=>!document.querySelector('#console-thumb button'))
assert.deepEqual(errors,[])
console.log('PASS')
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1})



