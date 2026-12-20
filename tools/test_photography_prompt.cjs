const assert = require('node:assert/strict')
const vm = require('node:vm')
const source = require('node:fs').readFileSync(require.resolve('../frontend/app.js'), 'utf8')
const context = vm.createContext({
  webview: true, busy: false, cameraConnecting: false, firstStatusFailed: false,
  libraryFeedback(message) { context.feedback = message },
})
vm.runInContext(source.slice(source.indexOf('const photographyPrompt'), source.indexOf('export function requestStage')) +
  source.slice(source.indexOf('export async function changeStage'), source.indexOf('  const showCacheNotice = method')).replace('export ', '') + '}', context)
async function test() {
  context.lastStatus = { outsidePhotography: true, mountStatus: 0 }
  assert.equal(context.stageNotice(), '请进入摄影模式开始使用')
  for (const method of ['stage.mountNative', 'stage.external.playPackage', 'stage.mountMeniGeometry']) {
    context.feedback = ''
    assert.equal(await context.changeStage(method), false)
    assert.equal(context.feedback, '请进入摄影模式开始使用')
  }
  context.lastStatus.outsidePhotography = false
  assert.equal(context.stageNotice(), '')
  context.lastStatus.mountStatus = -1
  assert.equal(context.stageNotice(), '舞台接入失败')
  context.lastStatus.mountStatus = 2
  assert.equal(context.stageNotice(), '正在对接中…')
  console.log('Photography prompt OK')
}
test().catch(error => { console.error(error); process.exitCode = 1 })
