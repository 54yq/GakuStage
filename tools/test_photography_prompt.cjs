const assert = require('node:assert/strict')
const vm = require('node:vm')
const source = require('node:fs').readFileSync(require.resolve('../frontend/app.js'), 'utf8')
const light = { dataset: {}, setAttribute(key, value) { this[key] = value } }
const context = vm.createContext({
  document: { getElementById(id) { assert.equal(id, 'stage-scene-light'); return light } },
  webview: true, busy: false, cameraConnecting: false, firstStatusFailed: false,
  libraryFeedback(message) { context.feedback = message },
})
vm.runInContext(source.slice(source.indexOf('function mountFailureMessage'), source.indexOf('export function requestStage')) +
  source.slice(source.indexOf('export async function changeStage'), source.indexOf('  const showCacheNotice = method')).replace('export ', '') + '}', context)
async function test() {
  const missing = context.mountFailureMessage('missing-environment')
  assert.match(missing, /校验游戏资源完整性/)
  assert.match(missing, /重新进入摄影模式/)
  for (const reason of [undefined, '', 'ambiguous-environment', 'motion-read-failed', 'motion-owner-mismatch']) {
    assert.doesNotMatch(context.mountFailureMessage(reason), /完整性/)
  }
  assert.match(context.mountFailureMessage(undefined), /GakuLoader/)
  assert.match(source, /mountFailureMessage\(result\.photographyBlockReason\)/)
  context.lastStatus = { outsidePhotography: true, mountStatus: 0 }
  assert.equal(context.stageNotice(), '')
  for (const snapshot of [null, {}, context.lastStatus, {outsidePhotography:false, mountStatus:0},
    {outsidePhotography:false, mountStatus:1}, null, context.lastStatus]) {
    context.updateSceneLight(snapshot)
    const connected = snapshot?.outsidePhotography === false
    assert.equal(light.dataset.connected, String(connected))
    assert.equal(light.textContent, connected ? '场景已连接' : '场景未连接')
    assert.equal(light['aria-label'], light.title)
    if (connected) assert.equal(light.title, '已正常连接')
    else assert.match(light.title, /摄影模式/)
  }
  for (const method of ['stage.mountNative', 'stage.external.playPackage', 'stage.mountMeniGeometry']) {
    context.feedback = ''
    assert.equal(await context.changeStage(method), false)
    assert.equal(context.feedback, '')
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
