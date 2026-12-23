const {chromium}=require(process.env.PLAYWRIGHT_CORE||'playwright-core')
const fs=require('fs'),path=require('path')
;(async()=>{
const browser=await chromium.launch({executablePath:process.env.CHROME_PATH||'C:/Program Files/Google/Chrome/Application/chrome.exe',headless:true})
try{
const page=await browser.newPage()
const errors=[];page.on("pageerror",e=>errors.push(e.message))
await page.route('**/*',r=>{let p=path.join(path.resolve(process.argv[2]),new URL(r.request().url()).pathname);return fs.existsSync(p)?r.fulfill({path:p}):r.fulfill({status:404,body:'{}'})})
page.setDefaultTimeout(3000)
const assert=require('assert')
await page.addInitScript(snapshot=>{
 let receiver
 window.swing=(route,run='one',mismatch=false)=>{
   snapshot.gameRunId=run
   snapshot.swingRuntime={route,service:route!=='idle',localify:true,fix:1,mismatch}
 }
 window.chrome.webview={addEventListener(_,f){receiver=f},postMessage({method,params,id}){
   if(method==='stage.frameRate')Object.assign(snapshot.frameRate,params,{overridden:true,fallback:params.mode==="game"})
   queueMicrotask(()=>receiver({data:{type:'response',ok:true,id,result:structuredClone(snapshot)}}))
 }}
},{mountStatus:1,frameRate:{mode:'60',fsr:0,ssaa:0,fsrSharp:30},antialiasing:{mode:'game'}})
await page.goto('http://localhost/index.html')
const notice=page.locator('#swing-notice')
const update=async(route,run,mismatch,label)=>{
 await page.evaluate(args=>window.swing(...args),[route,run,mismatch])
 await page.waitForFunction(label=>document.querySelector('#swing-owner').textContent===label,label)
}
await update('legacy','one',false,'Stage 设置优先')
assert.match(await notice.textContent(),/Localify/)
await update('idle','one',false,'仅影响舞台演员')
assert.equal(await notice.textContent(),'')
await update('policy','one',false,'Stage 设置优先')
assert.equal(await notice.textContent(),'')
await page.reload()
await update('legacy','one',false,'Stage 设置优先')
assert.equal(await notice.textContent(),'')
for(let i=0;i<2;i++){
 await update('conflict','one',false,'物理协调失败')
 assert.match(await notice.textContent(),/无法取得/)
 await update('policy','one',true,'物理设置未完全生效')
 assert.match(await notice.textContent(),/未完全/)
 await update('policy','one',false,'Stage 设置优先')
 assert.equal(await notice.textContent(),'')
}
await update('idle','two',false,'仅影响舞台演员')
await update('legacy','two',false,'Stage 设置优先')
assert.match(await notice.textContent(),/Localify/)
await update('idle','two',false,'仅影响舞台演员')
console.log('PASS notice lifecycle and live panel labels')
for(const width of [880,385,320]){
 await page.setViewportSize({width,height:850})
 await page.locator('#cap-toggle').click()
 assert.deepEqual(await page.locator('[data-cap]').evaluateAll(nodes=>nodes.map(n=>n.dataset.cap)),['game','30','60','90','120','144','165','240'])
 for(const mode of ['30','game','165','60']){
  const opt=page.locator('[data-cap="'+mode+'"]')
  await opt.click()
  await page.waitForSelector('[data-cap="'+mode+'"][aria-pressed=true]')
  assert.equal(await page.locator('#cap-effective').textContent(),mode==='game'?'等待物理响应 · 暂限 60 FPS':'舞台限帧 · '+mode+' FPS')
  assert(await page.locator('#cap-status').isHidden())
  assert.equal(await page.locator('#swing-info').count(),0)
  const b=await opt.boundingBox()
  assert(b.x>=0 && b.x+b.width<=width,JSON.stringify(b))
 }
 const toggle=async(k,v)=>{
   const button=page.locator('[data-setting="'+k+'"][data-value="'+v+'"]')
   await button.click()
   await page.waitForSelector('[data-setting="'+k+'"][data-value="'+v+'"][aria-pressed=true]')
 }
 await toggle('ssaa',1)
 await toggle('ssaa',2)
 await toggle('ssaa',0)
 await toggle('fsr',2)
 await page.locator('#fsr-sharp').press('End')
 await page.waitForFunction(()=>document.querySelector('#fsr-value').textContent==='100%')
 await toggle('fsr',0)
 await toggle('physics',1)
 await toggle('hz',120)
 await toggle('wind',2)
 await page.locator('#swing-percent').press('Home')
 await toggle('wind',0)
 await toggle('physics',3)
 assert(await page.locator('#swing-warm').isDisabled())
 assert(await page.locator('#swing-interpolate').isEnabled())
 assert.equal(await page.locator('#swing-target').textContent(),'≤60 Hz')
 await toggle('physics',2)
 assert(await page.locator('#swing-fixed').isHidden())
 for(const id of ['warm','interpolate']){
  assert(await page.locator('#swing-'+id).isDisabled())
  assert(!await page.locator('#swing-'+id).isChecked())
 }
 const tray=await page.locator('#cap-tray').boundingBox()
 assert(tray.x>=0 && tray.x+tray.width<=width && tray.y>=0,JSON.stringify(tray))
 await page.keyboard.press('Escape')
 assert(await page.locator('#cap-tray').isHidden())
 for(const [trayId,count] of [['cap',2],['aa',5],['resource',4]]){
  await page.locator('#'+trayId+'-toggle').click()
  const panel=page.locator('#'+trayId+'-tray')
  const rect=await panel.boundingBox()
  assert(rect.x>=0&&rect.x+rect.width<=width&&rect.y>=0,JSON.stringify(rect))
  const helps=panel.locator('.resourceHelp')
  assert.equal(await helps.count(),count)
  const before=await panel.locator('[aria-pressed=true]').allTextContents()
  for(const button of await helps.all()){
   const tip=page.locator('#'+await button.getAttribute('aria-describedby'))
   await button.click()
   await tip.waitFor({state:'visible'})
   const b=await tip.boundingBox()
   assert(b.y>=0&&b.y+b.height<=850&&b.x>=0&&b.x+b.width<=width,JSON.stringify(b))
   await page.keyboard.press('Escape')
   assert(await tip.isHidden() && await panel.isVisible())
  }
  assert.deepEqual(await panel.locator('[aria-pressed=true]').allTextContents(),before)
  if(width===320)await panel.screenshot({path:path.join(process.argv[2],'..',trayId+'.png')})
  await page.keyboard.press('Escape')
  assert(await panel.isHidden())
 }
 console.log(width,'OK')
}
assert.deepEqual(errors,[])
}finally{await browser.close()}
})()
