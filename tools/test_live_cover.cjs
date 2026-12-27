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
 const p=[root,installed].map(x=>x+f).find(x=>fs.existsSync(x)&&fs.statSync(x).isFile())
 return p?r.fulfill({path:p}):r.abort()
})
const urlFor=await require('./mock_stage_covers.cjs')(page,data)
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
 if(method==='stage.status' && params.coverKeys)state.coverUpdates=window.coverReply(params.coverKeys)
 const result=method==='stage.native.available'?{ids}:state
 setTimeout(()=>cb({data:{id,type:'response',ok:true,result}}),0)
 }}
},data.stages.map(v=>v.id).concat(data.endings.flatMap(c=>c.endingChoices.map(v=>v.scene))))
await page.goto('https://local.test/index.html')

await page.locator('#cards article .cardJacket').first().waitFor()
const card=page.locator('#card0')
const select=card.locator('select[data-key="voice:0"]')
await select.selectOption('vocal-hski')
const id=data.stages[0].id
async function waitForCover(key,thumb=false){
 await page.waitForFunction(([url,thumb])=>thumb ?
  document.querySelector('#console-thumb').style.backgroundImage.includes(url.slice(1)) :
  document.querySelector('#card0 .pic img').getAttribute('src')===url,[urlFor(id+'_'+key),thumb])
}
await waitForCover('hski_live')
const first=await page.evaluate(()=>window.coverRequests.flat())
assert(!first.some(k=>k.includes('all019')||k.includes('ssmk')||k.startsWith('img_general_')))
assert(first.length>0)
await card.locator('.pic').hover()
await card.locator('.artSwitch').click()
await waitForCover('live')
await select.selectOption('vocal-ttmr')
await waitForCover('ttmr_live')
await select.selectOption('')
await waitForCover('live')
await select.selectOption('vocal-ttmr')
await card.locator('.go').click()
await waitForCover('ttmr_jacket',true)
await page.evaluate(()=>window.setState({performanceSinger:'hski',performanceVersion:'',automaticVocal:true}))
await waitForCover('hski_jacket',true)
const thumb=page.locator('#console-thumb')
await thumb.hover()
await thumb.locator('button').click()
await waitForCover('jacket',true)
await thumb.locator('button').click()
await waitForCover('hski_jacket',true)
console.log('PASS visible-only requests, singer, common and console')
await page.evaluate(()=>window.setState({mountStatus:0,sourceKind:0,activeStageId:''}))
await page.waitForFunction(()=>!document.querySelector('#console-thumb button'))
assert.deepEqual(errors,[])
console.log('PASS')
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1})



