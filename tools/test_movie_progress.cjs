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
 window.record={phase:'idle'};let receiver
 window.chrome.webview={addEventListener(_,f){receiver=f},postMessage({method,params,id}){
   if(method==='stage.frameRate')Object.assign(snapshot.frameRate,params,{overridden:true,fallback:params.mode==="game"})
   queueMicrotask(()=>receiver({data:{type:'response',ok:true,id,result:structuredClone(method==='stage.movie'?window.record:method==='stage.native.available'?{ids:['env_3d_live_atbm001-00-noon']}:snapshot)}}))
 }}
},{mountStatus:1,sourceKind:1,activeStageId:'env_3d_live_atbm001-00-noon',nativeTimeline:true,duration:200,time:83,playing:true,performers:[],frameRate:{mode:'60',fsr:0,ssaa:1,fsrSharp:30,fsrStatus:'readback'},antialiasing:{mode:'smaa',active:true,current:'smaa'}})
await page.goto('http://localhost/index.html')
await page.setViewportSize({width:930,height:1300})
await page.evaluate(()=>{
 const $=s=>document.querySelector(s)
 document.querySelector('[data-page="photo"]').click()
 $('#photo-player').append($('#stage-transport'))
 $('#stage-transport').hidden=false
 $('#transport-position').max=200
 $('#transport-position').value=83
 $('#transport-time').textContent='01:23.000'
 $('#duration').textContent='03:20.000'
 $('#photo-track').textContent='用理论武装 · 雨夜燕'
 const panel=$('#stage-photo')
 for(let el=panel;el;el=el.parentElement)el.hidden=false
 $('#mode-movie').click()
})
const text=id=>page.locator('#movie-'+id).textContent()
const select=(id,value)=>page.selectOption('#movie-'+id,value)
await select('profile','bili')
assert.doesNotMatch(await text('estimate'),/轻锐化/)
await select('profile','bili-light')
assert.match(await text('estimate'),/轻锐化 0.22/)
for(const [key,value] of Object.entries({mode:'offline',size:'2160',rate:'120',encoder:'hevc_nvenc',control:'vbr',mbps:'80',peak:'120',kbps:'alac'}))
 assert.equal(await page.inputValue('#movie-'+key),value)
await select('profile','bili-light-60')
assert.match(await text('estimate'),/轻锐化 0.22/)
assert.equal(await page.inputValue('#movie-mbps'),'60')
assert.equal(await page.inputValue('#movie-peak'),'90')
for(const width of [930,385,320]){
 await page.setViewportSize({width,height:1300})
 assert(await page.locator('#movie-profile').evaluate(e=>e.getBoundingClientRect().right<=innerWidth))
 if(width===930)await page.locator('#movie-work').screenshot({path:path.join(process.argv[2],'..','bili.png')})
}
await select('profile','bili')
assert.doesNotMatch(await text('estimate'),/轻锐化/)
await select('profile','custom')
assert.equal(await page.inputValue('#movie-mode'),'manual')
await select('encoder','hevc_nvenc')
await select('size','2160')
await select('rate','120')
await select('control','quality')
assert.match(await text('preset'),/CQ 14/)
for(const mode of ['target','vbr','cq']){
 await select('control',mode)
 await page.click('#movie-pick-1')
 const input=page.locator(mode==='cq'?'#movie-cq':'#movie-mbps')
 assert.equal(await input.inputValue(),mode==='cq'?'14':'60')
 if(mode==='vbr')assert.equal(await page.inputValue('#movie-peak'),'100')
 await page.mouse.move(0,0)
 await page.evaluate(()=>document.activeElement.blur())
 await page.waitForTimeout(180)
 const colors=el=>{const s=getComputedStyle(el);return [s.backgroundColor,s.color,s.borderColor]}
 assert.deepEqual(await input.evaluate(colors),await page.locator('#movie-container').evaluate(colors))
 await input.fill('11')
 assert.equal(await input.inputValue(),'11')
 for(const width of [930,385,320]){
  await page.setViewportSize({width,height:1100})
  assert(await page.locator('.movie-values').evaluate(e=>e.scrollWidth<=e.clientWidth+1))
  if(width===930)await page.locator('#movie-work').screenshot({path:path.join(process.argv[2],'..',mode+'.png')})
 }
}
await page.setViewportSize({width:930,height:1300})
const update=async patch=>{
 await page.evaluate(p=>{Object.assign(window.record,p); document.querySelector('#mode-movie').click()},patch)
 await page.waitForTimeout(90)
}
await update({phase:'recording',offline:true,range:true,inPoint:0,outPoint:200,fps:60,width:3840,height:2160,clean:true,format:'mp4',codec:'hevc_nvenc',encoder:'hevc_nvenc',size:'2160',audio:true,audioCodec:'alac',bitrateMbps:45,lyrics:true,bars:true,elapsed:47,frames:4500})
assert.equal(await text('eta'),'估算中…')
await update({elapsed:52,frames:4980})
assert.equal(await text('eta'),'01:14')
assert.equal(await text('percent'),'41.5%')
assert.equal(await text('time'),'01:23')
assert.equal(await text('spent'),'00:52')
assert(await page.locator('#movie-warnings').isHidden())
assert.match(await text('quality'),/SMAA.*SSAA 1.5×.*FSR 1.0 关闭/)
for(const width of [930,385,320]){
 await page.setViewportSize({width,height:1300})
 await page.locator('#stage-photo').screenshot({path:path.join(process.argv[2],'..',width+'.png')})
 assert(await page.locator('.movie-screen').evaluate(e=>e.scrollWidth<=e.clientWidth+1))
}
await update({phase:'finishing',frames:12000,elapsed:125})
assert.equal(await text('eta'),'收尾中')
await update({phase:'idle',encoded:12000,path:'test.mp4'})
assert.equal(await text('time'),'03:20')
await update({phase:'recording',offline:false,path:'',elapsed:30,frames:1800,repeats:3,inPoint:20,outPoint:100})
assert.equal(await text('eta'),'00:50')
assert.match(await text('warnings'),/重复 3 帧/)
await update({phase:'paused'})
assert.equal(await text('eta'),'00:50')
await update({phase:'recording',range:false})
assert(await page.locator('#movie-progress').isHidden())
assert(await page.locator('#movie-eta-cell').isHidden())
assert.deepEqual(errors,[])
console.log('movie progress OK')
}finally{await browser.close()}
})()
