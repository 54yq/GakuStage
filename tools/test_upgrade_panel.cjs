// Two update paths and cached covers with a deliberately blocked native status.
const {chromium}=require(process.env.PLAYWRIGHT_CORE||'playwright-core')
const assert=require('node:assert/strict')
const fs=require('node:fs'), path=require('node:path')
const root=path.resolve(process.argv[2])
const tag='v9.2.1', digest='a'.repeat(64)
const catalog=JSON.parse(fs.readFileSync(path.join(root,'native_live_stages.json')))
const file='GakuStage-'+tag+'-minimal.zip'
const release={tag_name:tag,body:'### 改进\n- 速度\n- [说明](https://example.org)\n<img src=x onerror=alert(1)>',
  assets:[{name:'GakuStage-CleanLegacy.exe'},{name:file,state:'uploaded',digest:'sha256:'+digest,size:197243082}]}
;(async()=>{
 const browser=await chromium.launch({executablePath:process.env.CHROME_PATH||'C:/Program Files/Google/Chrome/Application/chrome.exe',headless:true})
 try {
  const page=await browser.newPage({viewport:{width:980,height:700}})
  const errors=[]
  page.on('pageerror',e=>errors.push(e.message))
  page.setDefaultTimeout(4500)
  let sidecar=null
  await page.route('**/*',route=>{
    const u=new URL(route.request().url())
    if(u.hostname==='api.github.com')return route.fulfill({json:release})
    if(u.pathname==='/stage-cover-index.json')return route.fulfill({json:sidecar})
    const p=path.join(root,u.pathname)
    return fs.existsSync(p)&&fs.statSync(p).isFile()?route.fulfill({path:p}):route.abort()
  })
  const urlFor=await require('./mock_stage_covers.cjs')(page,catalog)
  await page.addInitScript(()=>{
    let cb
    window.pendingStatus=[]
    window.ops=[]
    window.job={phase:'idle'}
    window.chrome.webview={addEventListener:(n,f)=>{if(n==='message')cb=f},postMessage:({id,method,params})=>{
      const reply=result=>queueMicrotask(()=>cb({data:{id,type:'response',ok:true,result}}))
      if(method==='stage.status') {window.pendingStatus.push({reply,params});return}
      if(method.startsWith('stage.update.'))window.ops.push({method,params})
      if(method==='stage.update.begin')window.job={phase:'downloading',done:1024,total:4096,message:'正在下载'}
      reply(method==='stage.native.available'?{ids:[]}:method.startsWith('stage.update.')?window.job:{})
    }}
  })
  await page.goto('https://local.test/index.html')
  const badge=page.locator('#stage-update-badge'), confirm=page.locator('#upgrade-direct')
  await badge.click()
  assert.equal(await page.locator('#upgrade-notes img').count(),0)
  assert.equal(await page.locator('#upgrade-notes').textContent(),'改进\n- 速度\n- 说明\n<img src=x onerror=alert(1)>')
  assert.equal(await page.evaluate(()=>ops.some(x=>x.method==='stage.update.begin')),false)
  for(const width of [360,480,750,1024]){
    await page.setViewportSize({width,height:670})
    assert(await page.evaluate(()=>{const d=document.querySelector('#stage-upgrade');return d.scrollWidth<=d.clientWidth+1&&d.getBoundingClientRect().right<=innerWidth}))
  }
  const manual=page.locator('#upgrade-manual')
  assert.equal(await manual.getAttribute('href'),'https://github.com/54yq/GakuStage/releases/tag/'+tag)
  await manual.click()
  assert.deepEqual(await page.evaluate(()=>ops.find(x=>x.method==='stage.update.open').params),{target:'release',tag})
  await confirm.click()
  await page.waitForFunction(()=>document.querySelector('#upgrade-progress').position===.25)
  assert.deepEqual(await page.evaluate(()=>ops.find(x=>x.method==='stage.update.begin').params),{tag,digest})
  assert(await confirm.isDisabled())
  await page.locator('#upgrade-close').click()
  await page.evaluate(()=>window.job={phase:'failed',message:'文件不完整'})
  await page.waitForFunction(()=>document.querySelector('#upgrade-direct').textContent==='重试下载')
  await badge.click()
  await confirm.click()
  await page.evaluate(()=>window.job={phase:'ready',message:'准备完成'})
  await page.waitForFunction(()=>document.querySelector('#stage-update-badge').textContent==='待重启')
  assert(await confirm.isDisabled())
  const keys=await page.locator('#cards img[data-cover-key]').evaluateAll(els=>[...new Set(els.map(el=>el.dataset.coverKey))])
  assert(keys.length>10)
  const [hot,disk,missing]=keys
  const seed=key=>({revision:'705100-116',entries:{[key]:urlFor(key).slice(-36,-4)}})
  sidecar=seed(disk)
  release.assets=[]
  await page.evaluate(value=>localStorage.setItem('stage.coverIndex.v1',JSON.stringify(value)),seed(hot))
  await page.reload()
  await page.waitForFunction(keys=>keys.every(key=>document.querySelector('img[data-cover-key="'+key+'"]')?.naturalWidth>0),[hot,disk])
  assert.equal(await page.locator('img[data-cover-key="'+missing+'"]').first().getAttribute('src'),null)
  assert.equal(await page.evaluate(()=>window.pendingStatus.length),1)
  await badge.click()
  assert(await confirm.isDisabled())
  assert(await manual.isVisible())
  await page.locator('#upgrade-close').click()
  const state={mountStatus:0,sourceKind:0,performers:[],resourceVersion:{database:705100,revision:116}}
  await page.evaluate(state=>pendingStatus.shift().reply(state),state)
  await page.waitForFunction(()=>pendingStatus.length)
  const demand=await page.evaluate(()=>pendingStatus[0].params.coverKeys)
  assert(!demand.includes(hot)&&!demand.includes(disk)&&demand.includes(missing))
  await page.evaluate(({state,entries})=>pendingStatus.shift().reply({...state,coverUpdates:entries}),{state,entries:seed(missing).entries})
  await page.waitForFunction(key=>document.querySelector('img[data-cover-key="'+key+'"]')?.naturalWidth>0,missing)
  console.log('PASS warm and disk-only hits before any native status, only misses requested, incremental paint')
  await page.waitForFunction(()=>pendingStatus.length)
  await page.evaluate(state=>pendingStatus.shift().reply({...state,resourceVersion:{database:705100,revision:117}}),state)
  await page.waitForFunction(key=>!document.querySelector('img[data-cover-key="'+key+'"]')?.hasAttribute('src'),hot)
  release.tag_name='v2.2.13'
  await page.reload()
  await page.waitForFunction(()=>!!document.getElementById('stage-version').textContent && !document.getElementById('stage-check-update').disabled)
  assert(await badge.isHidden())
  assert.deepEqual(errors,[])
  console.log('PASS manual, explicit start, progress, retry, restart, missing digest, older release and revision invalidation')
 } finally { await browser.close() }
})().catch(e=>{console.error(e); process.exitCode=1})
