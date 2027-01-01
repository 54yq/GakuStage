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
 if(sessionStorage.loadingTest) Object.assign(state,JSON.parse(sessionStorage.loadingTest))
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
 if(method==='stage.status' && params.coverKeys){
  const reply=window.coverReply(params.coverKeys)
  state.coverUpdates=window.releaseCovers?reply:{}
 }
 const result=method==='stage.native.available'?{ids}:state
 setTimeout(()=>cb({data:{id,type:'response',ok:true,result}}),0)
 }}
},data.stages.map(v=>v.id).concat(data.endings.flatMap(c=>c.endingChoices.map(v=>v.scene))))
await page.goto('https://local.test/index.html')

await page.locator('#cards article .cardJacket').first().waitFor()
const layout=()=>page.evaluate(()=>[document.documentElement.scrollWidth,
 ...[...document.querySelectorAll('#cards article,#cards .pic,#cards .cardJacket')].map(node=>{
  const {width,height,top,left}=node.getBoundingClientRect()
  return [width,height,top,left]
 })])
await page.waitForFunction(()=>window.coverRequests.some(keys=>keys.length))
const layouts=async()=>{
 const sizes=[]
 for(const width of [420,800,1600,1200]){
  await page.setViewportSize({width,height:1020})
  sizes.push(await layout())
 }
 return sizes
}
const initial=await layouts()
const demand=await page.evaluate(()=>{
 const nodes=[...document.querySelectorAll('#cards img[data-cover-key]')]
 const keys=nodes.map(n=>n.dataset.coverKey)
 const first=window.coverRequests.find(list=>list.length)
 return {keys:[...new Set(keys)],first,last:nodes.at(-1).dataset.coverKey,
  offscreen:nodes.at(-1).getBoundingClientRect().top>innerHeight}
})
assert(demand.offscreen && demand.first.length<=160)
assert.deepStrictEqual([...demand.first].sort(),[...demand.keys].sort())
assert(demand.first.indexOf(demand.last)>demand.first.indexOf(demand.keys[0]))
await page.evaluate(()=>window.releaseCovers=true)
await page.waitForFunction(()=>!document.querySelector('#cards img[data-cover-key]:not([src])'))
assert.deepStrictEqual(await layouts(),initial)
console.log('PASS stable album layout and prefetch without scrolling',demand.keys.length)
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
assert(!demand.first.some(k=>k.startsWith('img_general_')))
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
console.log('PASS page requests, singer, common and console')
await page.evaluate(()=>window.setState({mountStatus:0,sourceKind:0,activeStageId:''}))
await page.waitForFunction(()=>!document.querySelector('#console-thumb button'))
// Open during a mount, first with the idle native index, then with only the
// WebView's persisted mapping. No missing cover may be queued while loading.
const hit=demand.keys[0], missing=demand.keys[1]
const seed={mountStatus:2,resourceVersion:{database:705100,revision:116}}
const cached={...seed,coverIndex:{[hit]:urlFor(hit).slice(-36,-4),[missing]:'../invalid'}}
async function reopen(state) {
 await page.evaluate(value=>{sessionStorage.clear();sessionStorage.loadingTest=JSON.stringify(value)},state)
 await page.reload()
 await page.waitForFunction(()=>window.coverRequests.length>=2)
}
for(const state of [cached,seed]){
 await reopen(state)
 await page.waitForFunction(key=>document.querySelector('img[data-cover-key="'+key+'"]')?.naturalWidth>0,hit)
 assert.equal(await page.locator('img[data-cover-key="'+missing+'"]').first().getAttribute('src'),null)
 assert(await page.evaluate(()=>window.coverRequests.slice(1).every(keys=>!keys.length)))
 await page.waitForFunction(()=>localStorage.getItem('stage.coverIndex.v1'))
}
await page.evaluate(()=>{window.releaseCovers=true;window.setState({mountStatus:1})})
await page.waitForFunction(key=>window.coverRequests.slice(1).some(keys=>keys.includes(key)),missing)
await page.waitForFunction(key=>!!document.querySelector('img[data-cover-key="'+key+'"][src]'),missing)
await reopen({...seed,resourceVersion:{database:705100,revision:117}})
assert.equal(await page.locator('img[data-cover-key="'+hit+'"]').first().getAttribute('src'),null)
console.log('PASS cached mount, warm reload, deferred misses and revision change')
assert.deepEqual(errors,[])
console.log('PASS')
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1})



