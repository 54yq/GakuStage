const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const {chromium} = require(process.env.PLAYWRIGHT_CORE || 'playwright-core')

;(async () => {
  const root = path.resolve(process.argv[2])
  const shots = process.argv[3]
  const browser = await chromium.launch({
    executablePath: process.env.CHROME_PATH || 'C:/Program Files/Google/Chrome/Application/chrome.exe',
    headless: true
  })
  try {
    const page = await browser.newPage()
    page.setDefaultTimeout(4000)
    const errors = []
    page.on('pageerror', error => errors.push(error.message))
    await page.route('**/*', route => {
      const url = new URL(route.request().url())
      const file = path.join(root, url.pathname)
      return url.host === 'local.test' && fs.existsSync(file) && fs.statSync(file).isFile()
        ? route.fulfill({path:file}) : route.abort()
    })
    await page.addInitScript(() => {
      let receive
      window.snapshot = {mountStatus:0, muteSceneBgm:false}
      window.calls = []
      window.chrome.webview = {
        addEventListener(_, callback) { receive = callback },
        postMessage({id, method, params}) {
          window.calls.push(method)
          if (method === 'stage.console.settings' && params.key === 'muteSceneBgm')
            window.snapshot.muteSceneBgm = params.value
          const result = method === 'stage.native.available' ? {ids:[]} : structuredClone(window.snapshot)
          queueMicrotask(() => receive({data:{type:'response', ok:true, id, result}}))
        }
      }
    })
    await page.goto('https://local.test/index.html')
    const version = page.locator('#stage-resource-version')
    await page.waitForFunction(() => window.calls.includes('stage.status'))
    assert.equal((await version.innerText()).trim(), '游戏资源 —')
    async function update(value, expected) {
      await page.evaluate(v => { window.snapshot.resourceVersion = v }, value)
      await page.waitForFunction(text => document.getElementById('stage-resource-version').innerText === text, expected)
    }
    await update({database:705100, revision:113}, '游戏资源 705100 · Rev 113')
    await update(null, '游戏资源 —')
    await update({database:705100, revision:116}, '游戏资源 705100 · Rev 116')
    const widths = [1200,961,960,900,861,860,841,800,761,760,720,676,675,640,600,550,536,535,480,410,390,360,320]
    for (const width of widths) {
      await page.setViewportSize({width,height:720})
      const layout = await page.evaluate(() => {
        const bar = document.getElementById('switches')
        const rect = id => document.getElementById(id).getBoundingClientRect()
        const version = rect('stage-resource-version'), mute = rect('stage-mute-scene-bgm-row')
        const bounds = bar.getBoundingClientRect()
        const controls = [version, mute, ...['camera-toggle','resource-toggle','cap-toggle','aa-toggle'].map(rect)]
        return version.right < mute.left && version.top >= mute.top && version.bottom <= mute.bottom &&
          bar.scrollWidth <= bar.clientWidth + 1 && controls.every(b => b.width > 0 &&
            b.top >= bounds.top - 1 && b.bottom <= innerHeight + 1 && b.left >= 0 && b.right <= innerWidth + 1)
      })
      assert(layout, 'toolbar overlap or overflow at ' + width)
      assert.match(await version.getAttribute('title'), /705100.*116/)
      assert.match(await version.innerText(), /Rev 116/)
      if (shots && [1200,536,320].includes(width))
        await page.locator('.stageToolBar').screenshot({path:path.join(shots, 'footer-' + width + '.png')})
    }
    await page.locator('#stage-mute-scene-bgm-row').click()
    await page.waitForFunction(() => window.snapshot.muteSceneBgm)
    await page.setViewportSize({width:1024,height:720})
    await update({database:0, revision:116}, '游戏资源 —')
    await update({database:705200, revision:1}, '游戏资源 705200 · Rev 1')
    assert(!await page.evaluate(() => window.calls.some(name => /download|repair|prepare/i.test(name))))
    assert.deepEqual(errors, [])
    console.log('PASS resource version, refresh, unavailable, library change, mute and', widths.length, 'widths')
  } finally { await browser.close() }
})().catch(error => {console.error(error); process.exitCode = 1})
