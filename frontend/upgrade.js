const badge = document.getElementById('stage-update-badge')
const box = document.getElementById('stage-upgrade')
const direct = document.getElementById('upgrade-direct')
const manual = document.getElementById('upgrade-manual')
const state = document.getElementById('upgrade-state')
const bar = document.getElementById('upgrade-progress')
const title = document.getElementById('upgrade-title')
const notes = document.getElementById('upgrade-notes')
const summary = document.getElementById('upgrade-versions')
const size = bytes => (bytes / 1048576).toFixed(1) + ' MiB'
let release
let busy = false
let timer

function show(job) {
  clearTimeout(timer)
  const ready = job.phase === 'ready'
  const failed = job.phase === 'failed'
  busy = !ready && !failed
  direct.disabled = busy || ready
  direct.textContent = ready ? '已准备好' : failed ? '重试下载' : '准备中…'
  title.textContent = ready ? '更新准备完成' : failed ? '暂时无法更新' : '正在准备更新'
  badge.textContent = ready ? '待重启' : failed ? '有新版本' : '更新中'
  badge.dataset.hint = ready ? '下次启动游戏时自动安装' : failed ? '点击重试或手动安装' : '查看下载与校验进度'
  badge.setAttribute('aria-label', badge.textContent + '，' + badge.dataset.hint)
  bar.hidden = !busy
  let label = job.message || '正在检查更新'
  if (busy && job.total > 0) {
    bar.max = job.total
    bar.value = job.done
    label += job.phase === 'downloading' ? ' · ' + size(job.done) + ' / ' + size(job.total)
      : ' · ' + job.done + ' / ' + job.total
  } else bar.removeAttribute('value')
  state.textContent = label
  if (busy) timer = setTimeout(resume, 500)
}

async function resume() {
  try {
    const job = await requestStage('stage.update.status')
    if (job?.phase && job.phase !== 'idle') show(job)
    else if (busy) show({phase:'failed', message:'未找到更新任务，请重试。'})
  } catch (e) {
    if (busy && e.code === 'stage_response_timeout') {
      state.textContent = '正在重新连接更新任务…'
      timer = setTimeout(resume, 1500)
    } else if (busy) show({phase:'failed', message:e.message})
  }
}

badge.addEventListener('click', event => {
  event.preventDefault()
  if (release && !box.open) box.showModal()
})
document.getElementById('upgrade-close').onclick = () => box.close()
direct.onclick = async () => {
  if (!webview || !release?.digest || direct.disabled) return
  direct.disabled = true
  busy = true
  state.textContent = '正在连接更新组件…'
  try {
    show(await requestStage('stage.update.begin',{tag:release.tag, digest:release.digest}))
  } catch (e) {
    if (e.code === 'stage_response_timeout') return resume()
    show({phase:'failed',message:e.message})
  }
}

export function offerRelease(doc, current, request) {
  requestStage = request
  const tag = doc.tag_name
  const filename = 'GakuStage-' + tag + '-minimal.zip'
  const assets = (Array.isArray(doc.assets) ? doc.assets : []).filter(a => a.name === filename)
  const asset = assets.length === 1 && assets[0]
  const digest = asset?.state === 'uploaded' && Number.isSafeInteger(asset.size) && asset.size > 0 &&
    !doc.draft && !doc.prerelease && /^sha256:[0-9a-f]{64}$/.test(asset.digest) ? asset.digest.slice(7) : ''
  release = {tag,digest}
  manual.href = badge.href
  summary.textContent = current + '  →  ' + tag + (asset?.size ? '　精简包 ' + size(asset.size) : '')
  // Never insert markup or follow links supplied by release notes.
  notes.textContent = String(doc.body || '可在 GitHub 查看发布说明。').slice(0,16000)
    .replace(/!?\[([^\]\n]+)\]\([^)\n]*\)/g,'$1').replace(/^#{1,6}\s+/gm,'').replace(/\*\*|\x60/g,'').trim()
  direct.disabled = !webview || !digest
  state.textContent = !webview ? '请在游戏内使用自动安装。' : !digest
    ? '未找到可校验的精简包，请前往 GitHub 手动安装。'
    : '下载并校验后，下次启动游戏时自动安装。当前演出不会中断。'
  if (webview && digest) void resume()
}

const webview = window.chrome?.webview
let requestStage
manual.addEventListener('click', async event => {
  if (!webview) return
  event.preventDefault()
  try { await requestStage('stage.update.open',{target:'release',tag:release.tag}) }
  catch { window.prompt('无法打开默认浏览器，请复制以下地址', manual.href) }
})
