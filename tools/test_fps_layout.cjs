const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict')
const {chromium}=require(process.env.PLAYWRIGHT_CORE||'playwright-core')
;(async()=>{
 const browser=await chromium.launch({executablePath:process.env.CHROME_PATH||'C:/Program Files/Google/Chrome/Application/chrome.exe',headless:true})
 try{
 const page=await browser.newPage()
 const root=path.resolve(process.argv[2])
 await page.route('**/*',r=>{
  const p=path.join(root,new URL(r.request().url()).pathname)
  return fs.existsSync(p)&&fs.statSync(p).isFile()?r.fulfill({path:p}):r.abort()
 })
 await page.addInitScript(()=>{
  let cb
  window.chrome.webview={addEventListener:(_,f)=>cb=f,postMessage:({id,method})=>{
   const result=method==='stage.native.available'?{ids:['hkne001']}:{playing:true,time:10,mountStatus:1,activeStageId:'hkne001',sourceKind:1,duration:120,nativeTimeline:true,subtitlesReady:true,subtitlesEnabled:true,performers:[],liveFrameRateRendered:true,liveFrameRate:119.8,cameraFrameRate:120,frameRate:{mode:'60',physics:1,hz:120,wind:2,percent:125,interpolate:true,warm:true},swingRuntime:{ready:true,service:true,bound:3,rate:119,nested:0,repaired:2,responding:true}}
   setTimeout(()=>cb({data:{id,type:'response',ok:true,result}}),0)
  }}
 })
 await page.goto('https://local.test/index.html')
 await page.locator('[data-page=console]').click()
 await page.locator('#transport-fps-live').waitFor({timeout:3000})
 for(const width of [1200,880,720,600,500,420,380,320]){
  await page.setViewportSize({width,height:850})
  const dock=page.locator('#console-dock .nowPlaying')
  await dock.screenshot({path:path.join(root,'dock-'+width+'.png')})
  const metrics=await dock.evaluate(el=>{
   const rect=q=>el.querySelector(q).getBoundingClientRect()
   const fps=rect('.fps'), button=rect('#console-unmount')
   return fps.left>=el.getBoundingClientRect().left-1 && fps.right<=el.getBoundingClientRect().right+1 &&
     (fps.right<=button.left || fps.bottom<=button.top) &&
     rect('#transport-fps-cam').right<=rect('#transport-fps-live').left &&
     el.querySelectorAll('.fps > span').length===2 && !el.querySelector('#swing-readout') && fps.height<=44 && rect('#transport-fps-cam').top===rect('#transport-fps-live').top
  })
  assert(metrics,'FPS collision at '+width)
  await page.locator('#cap-toggle').click()
  await page.waitForTimeout(200)
  assert.deepEqual(await page.locator('#cap-tray #swing-readout b').allTextContents(),['120 Hz','119 Hz','8.40 ms'])
  const sizes=await page.locator('#cap-tray').evaluate(el=>{
   const b=el.getBoundingClientRect(),bar=el.closest('#switches')
   return [b.left,b.right,el.scrollWidth-el.clientWidth,bar.scrollWidth-bar.clientWidth]
  })
  assert(sizes[0]>=0 && sizes[1]<=width && sizes[2]===0,JSON.stringify({width,sizes}))
  if([320,380,720,880].includes(width))await page.screenshot({path:path.join(root,'cap-'+width+'.png')})
  await page.keyboard.press('Escape')
 }
 for(const width of [320,350,361,385,430,465,466,500,535,536,550,599,600,601,650,675,676,699,719,720,740,760,800,840,880,1000,1200]){
  await page.setViewportSize({width,height:680})
  const issue=await page.evaluate(()=>{
   const bar=document.querySelector('#switches'), controls=[...bar.querySelectorAll('#stage-mute-scene-bgm-row,.toolsLabel,#camera-toggle,#resource-toggle,#cap-toggle,#aa-toggle')].map(e=>e.getBoundingClientRect()).filter(b=>b.width)
   return controls.some(b=>b.left<0 || b.right>bar.getBoundingClientRect().right+1 || b.bottom>innerHeight+1) || bar.scrollWidth>bar.clientWidth+1
  })
  assert(!issue,'footer overflow '+width)
 }
 console.log('FPS, menu, footer OK')
 }finally{await browser.close()}
})()
