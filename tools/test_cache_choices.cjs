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
await page.addInitScript(ids=>{
 let cb,state={mountStatus:0,sourceKind:0,timelinePreparation:true,performers:[]}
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
 if(method.startsWith('stage.cache.')){
  window.ops.push({method,params})
  const repair=method==='stage.cache.repair'
  const prepare=method==='stage.cache.prepare'
  const result={working:false,scope:prepare?'timeline':'library',missing:window.complete?[]:['private-a.bundle','private-b.bundle'],failed:[],missingBytes:123456789,checked:30,repaired:repair?2:0,confirmation:'abc',error:prepare&&window.fail?'fixture failure':''}
  setTimeout(()=>cb({data:{id,type:'response',ok:true,result}}),0)
  return
 }
 const result=method==='stage.native.available'?{ids}:state
 setTimeout(()=>cb({data:{id,type:'response',ok:true,result}}),0)
 }}
},data.stages.map(v=>v.id).concat(data.endings.flatMap(c=>c.endingChoices.map(v=>v.scene))))
await page.goto('https://local.test/index.html')

await page.locator('#cards article .cardJacket').first().waitFor()

const open=async()=>{await page.click('#resource-toggle');await page.waitForSelector('#resource-tray')}
const current=page.locator('#stage-cache-current')
const all=page.locator('#stage-cache-repair')
const ops=()=>page.evaluate(()=>window.ops.filter(x=>x.method?.startsWith('stage.cache.')))
await open()
assert.deepEqual(await page.locator('#resource-tray .swingTitle').allTextContents(),['舞台显示','资源修补','资源清理'])
const cleanup=await page.locator('#stage-cleanup').boundingBox(), repair=await all.boundingBox()
assert(cleanup.y>repair.y && Math.abs(cleanup.width-repair.width)<1 && cleanup.height===repair.height)
assert(await current.isDisabled())
assert.equal((await current.boundingBox()).y,(await all.boundingBox()).y)
await all.click()
await page.waitForSelector('#cache-confirm[open]')
assert.match(await page.innerText('#cache-estimate'),/2 项.*123.46 MB/)
assert(!(await page.innerText('#cache-confirm')).includes('bundle'))
await page.click('#cache-confirm [value=cancel]')
assert.deepEqual((await ops()).map(o=>o.method),['stage.cache.check'])
await open();await all.click()
await page.waitForSelector('#cache-confirm[open]')
await page.keyboard.press('Escape')
await page.waitForSelector('#cache-confirm',{state:'hidden'})
assert.equal((await ops()).length,2)
await open();await all.click();await page.click('#cache-confirm [value=download]')
await page.waitForFunction(()=>document.querySelector('#stage-cache-summary').textContent.includes('已修补 2'))
assert.deepEqual((await ops()).at(-1),{method:'stage.cache.repair',params:{confirmation:'abc'}})
await page.evaluate(()=>window.complete=true)
await open();await all.click()
await page.waitForFunction(()=>document.querySelector('#stage-cache-summary').textContent.includes('无需下载'))
assert.equal((await ops()).length,5)
await page.evaluate(()=>window.fail=true)
await page.selectOption('#card0 [data-key="voice:0"]','vocal-hski')
await page.click('#card0 .go')
await page.waitForFunction(()=>document.querySelector('#stage-cache-summary').textContent.includes('fixture failure'))
await open()
assert(await current.isEnabled())
await page.evaluate(()=>window.fail=false)
await current.click()
await page.waitForFunction(()=>window.calls.length===1)
const last=(await ops()).slice(-2)
assert(last.every(x=>x.method==='stage.cache.prepare'&&x.params.version==='vocal-hski'&&x.params.id===data.stages[0].id))
await page.waitForFunction(()=>!document.querySelector('#stage-cache-current').disabled)
await page.evaluate(()=>window.setState({performanceVersion:'vocal-ttmr',performanceSinger:'ttmr'}))
await page.waitForFunction(()=>document.querySelector('#console-thumb').style.backgroundImage.includes('ttmr_jacket'))
await page.evaluate(()=>document.querySelector('#stage-cache-current').click())
await page.waitForFunction(()=>window.calls.length===2)
assert.equal((await ops()).at(-1).params.version,'vocal-ttmr')
await page.evaluate(()=>window.setState({mountStatus:0,sourceKind:0,activeStageId:''}))
await page.waitForFunction(()=>document.querySelector('#stage-cache-current').disabled)
assert.equal((await ops()).filter(x=>x.method==='stage.cache.repair').length,1)
assert.deepEqual(errors,[])
console.log('PASS disabled, estimate, cancel, Escape, confirm, no download, failed mount retry')
}finally{await browser.close()}
})().catch(e=>{console.error(e);process.exitCode=1})
