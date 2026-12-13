import { attachFreeCamera } from './free-camera.js'
import { createStageConsole, vocalCoverCharacter } from './stage-console.js'


const search = document.getElementById('stage-search')
search.insertAdjacentHTML('beforebegin',I('search',17))
const showAssetId = document.getElementById('stage-show-asset-id')
const locateActive = document.getElementById('stage-locate-active')
const muteSceneBgm = document.getElementById('stage-mute-scene-bgm')
const muteSceneBgmRow = document.getElementById('stage-mute-scene-bgm-row')

const description = document.getElementById('active-stage-desc')
const webview = window.chrome?.webview
const pending = new Map()
let nextId = 1_000_000
let stages = []
let available = null
let availabilityError = false
let availabilityRequest = null
let download = null
let category = 'ALL'
let activeStageId = ''
const selectedVersions = new Map()

let performanceVersions = {}
let pendingStageId = ''
let busy = false
let statusPending = false
let generation = 0
let lastStatus = null
let cameraConnecting = Boolean(webview)
let firstStatusFailed = false

function stageNotice() {
  if (!webview) return '请在 GakuLoader 中打开面板'
  if (busy || lastStatus?.mountStatus === 2) return '正在对接中…'
  if (!lastStatus && firstStatusFailed) return '暂时无法读取舞台状态，正在重试…'
  if (lastStatus?.mountStatus === -1) return '舞台接入失败'
  if (!lastStatus || cameraConnecting) return '正在对接中…'
  return lastStatus.mountStatus === 0 ? '' : '正在确认舞台状态…'
}

export function requestStage(method, params = {}, timeoutMs = 5000) {
  if (!webview) return Promise.reject(new Error('请在 GakuLoader 中打开面板。'))
  const id = nextId++
  return new Promise((resolve, reject) => {
    const timer = window.setTimeout(() => {
      pending.delete(id)
      reject(Object.assign(new Error('Stage 响应超时。'), { code: 'stage_response_timeout' }))
    }, timeoutMs)
    pending.set(id, { resolve, reject, timer })
    webview.postMessage({ v: 1, id, type: 'request', method, params })
  })
}

webview?.addEventListener('message', ({ data }) => {
  const waiter = data?.type === 'response' && pending.get(data.id)
  if (!waiter) return
  pending.delete(data.id)
  window.clearTimeout(waiter.timer)
  if (data.ok) waiter.resolve(data.result)
  else waiter.reject(new Error(data.error?.message || '舞台接入失败。'))
})

const stageConsole = createStageConsole({ requestStage, applyMountStatus, changeStage, repairCurrentStage })

const loadingIndicator = document.getElementById('stage-loading')
const loadingTasks = new Map()
let mountingNative = false
function showLoading(key, message = '') {
  if (message) loadingTasks.set(key, message)
  else loadingTasks.delete(key)
  const hint = loadingIndicator.firstElementChild
  const text = [...loadingTasks.values()].join('\n')
  if (hint.textContent === text) return
  hint.textContent = text


  loadingIndicator.classList.toggle('busy', !!text)
  loadingIndicator.setAttribute('aria-label', text)
}

function libraryFeedback(message) {
  description.hidden = !message
  description.textContent = message
}

const cacheRepair = document.getElementById('stage-cache-repair')
const cleanupButton = document.getElementById('stage-cleanup')
cleanupButton.addEventListener('click', async () => {
  if (busy || cacheRepairRun || cleanupButton.disabled) return
  cleanupButton.disabled = true
  try {
    await requestStage('stage.cleanup.legacy')
  } catch (error) {
    stageConsole.feedback(error.message)
  } finally {
    setTimeout(() => { cleanupButton.disabled = false }, 1000)
  }
})
const cacheNotification = document.getElementById('stage-cache-report')
const cacheSummary = document.getElementById('stage-cache-summary')
const cacheActivity = document.getElementById('stage-cache-activity')
const cacheProgress = document.getElementById('stage-cache-progress')
const cachePercent = document.getElementById('stage-cache-percent')
const cacheLog = document.getElementById('stage-cache-details')
let cacheRepairRun = null
let mountNoticePhase = ''
let transfer = null

document.getElementById('stage-cache-close').addEventListener('click', () => {
  dismissNotice(cacheNotification)
})

function renderCacheNotice(summary, percent, activity = '', log = '', showProgress = true) {
  if (cacheSummary.textContent !== summary) cacheSummary.textContent = summary
  if (cacheActivity.textContent !== activity) cacheActivity.textContent = activity
  cacheActivity.hidden = !activity
  cacheProgress.parentElement.hidden = !showProgress
  if (percent === null) cacheProgress.removeAttribute('value')
  else cacheProgress.value = percent
  cachePercent.textContent = percent === null ? '' : percent + '%'

  cacheLog.hidden = !log
  if (cacheLog.textContent !== log) {
    const atEnd = cacheLog.scrollTop + cacheLog.clientHeight >= cacheLog.scrollHeight - 4
    cacheLog.textContent = log
    if (atEnd) cacheLog.scrollTop = cacheLog.scrollHeight
  }
}

function transferProgress(status, total, completed) {
  const { activity, current, receivedBytes = 0, currentSize = 0 } = status
  if (activity === 'importing') {
    transfer = null
    return { percent: null, detail: '下载已校验，正在写入 Octo：' + current }
  }
  if (activity !== 'downloading' || !currentSize) {
    transfer = null
    return { percent: null, detail: '' }
  }
  const now = Date.now()
  if (transfer?.name !== current || transfer.bytes !== receivedBytes)
    transfer = { name: current, bytes: receivedBytes, changedAt: now }
  if (!receivedBytes) return { percent: null, detail: '正在等待下载服务器：' + current }
  const unit = currentSize >= 1048576 ? 1048576 : 1024
  const bytes = `${(receivedBytes / unit).toFixed(2)} / ${(currentSize / unit).toFixed(2)} ${unit === 1024 ? 'KB' : 'MB'}`
  if (now - transfer.changedAt > 4000)
    return { percent: null, detail: '等待继续接收：' + current + '（' + bytes + '）' }
  const fraction = Math.min(1, receivedBytes / currentSize)
  return { percent: total ? Math.min(99, Math.floor((completed + fraction) * 100 / total)) : null,
    detail: '正在下载：' + current + '（' + bytes + '）' }
}

function cacheFileList(names, status = {}) {
  const completed = (status.repaired ?? 0) + (status.failed?.length ?? 0)
  const failed = new Set(status.failed)
  return names.map((name, index) => {
    const step = failed.has(name) ? '补齐失败' : index < completed ? '已补齐'
      : status.working && status.current === name ? '正在补齐' : '待补齐'
    return step + '  ' + name
  }).join('\n')
}

function renderCacheReport(status) {
  if (status.error) {
    renderCacheNotice(status.error, null, '', cacheFileList(status.missing, status), false)
  } else if (!status.working) {
    const summary = status.missing.length
      ? `已补齐 ${status.repaired} 项，失败 ${status.failed.length} 项。`
      : `已检查 ${status.checked} 项，游戏缓存完整。`
    renderCacheNotice(summary, null, '', cacheFileList(status.missing, status), false)
  } else if (status.phase === 'repair') {
    const completed = status.repaired + status.failed.length
    const progress = transferProgress(status, status.missing.length, completed)
    renderCacheNotice('检查到文件缺失，正在下载文件', progress.percent, progress.detail,
      cacheFileList(status.missing, status))
  } else {
    const detail = status.searching ? `正在搜索其他缓存目录，已扫描 ${status.scanned} 个条目`
      : status.current ? '正在校验：' + status.current : '正在读取依赖清单'
    renderCacheNotice(status.total ? `正在检查游戏缓存（${status.checked}/${status.total}）` : '正在检查游戏缓存',
      null, detail, '', false)
  }
}

function renderMountCacheNotice(snapshot) {
  if (snapshot.downloadPercent < 0) {
    if (mountNoticePhase) {
      mountNoticePhase = 'loading'
      renderCacheNotice('正在重新检查并载入舞台', null, '', cacheLog.textContent, false)
    }
    return
  }
  const status = snapshot.mountOctoRepair
  const downloading = status?.phase === 'repair'
  const phase = downloading ? 'downloading' : 'checking'
  if (mountNoticePhase !== phase) showNotice(cacheNotification)
  mountNoticePhase = phase
  const message = '正在补齐当前舞台的缺失资源'
  if (!downloading) {
    const checked = status?.total ? `（${status.checked}/${status.total}）` : ''
    const detail = status?.searching ? `已扫描 ${status.scanned} 个缓存目录条目`
      : status?.current ? '正在校验：' + status.current : '正在读取当前舞台的缺件清单'
    renderCacheNotice(message, null, '检查当前舞台缺件' + checked + ' · ' + detail, '', false)
    return
  }
  const completed = status.repaired + status.failed.length
  const progress = transferProgress(status, status.missing.length, completed)
  const detail = progress.detail || `发现 ${status.missing.length} 份缺件，正在准备下载`
  renderCacheNotice(message, progress.percent, detail, cacheFileList(status.missing, status))
}

function checkAndRepairGameCache() {
  showNotice(cacheNotification)
  if (cacheRepairRun) return cacheRepairRun
  cacheRepair.disabled = true
  const initial = { working: true, checked: 0, total: 0, repaired: 0, missing: [], failed: [] }
  renderCacheReport(initial)
  cacheRepairRun = (async () => {
    let status = await requestStage('stage.cache.repair')
    while (status.working) {
      renderCacheReport(status)
      await new Promise(resolve => window.setTimeout(resolve, 400))
      status = await requestStage('stage.cache.status')
    }
    renderCacheReport(status)
    return status
  })().catch(error => {
    renderCacheReport({ ...initial, working: false, error: error.message })
    throw error
  }).finally(() => {
    cacheRepair.disabled = false
    cacheRepairRun = null
  })
  return cacheRepairRun
}

cacheRepair.addEventListener('click', () => void checkAndRepairGameCache().catch(() => {}))

async function repairCurrentStage({ activeStageId: id, performanceVersion: version = '' }) {
  // Remount through native preparation and the selected dependency manifests only.
  if (!id || activeStageId !== id || (lastStatus?.performanceVersion ?? '') !== version) return
  if (!await changeStage('stage.mountNative', { id, version })) return
  if (lastStatus?.performanceError || !lastStatus?.nativeTimeline)
    throw new Error(lastStatus?.performanceError || '舞台已重新接入，但演出时间轴仍未就绪。')
}

export function currentStageStatus() { return lastStatus }

function stagePalette(item) {
  const tod = item.timeOfDay || ''
  if (tod.includes('夜')) {
    return {
      live: 'linear-gradient(125deg, #0f172a 0%, #1e3a8a 52%, #6366f1 100%)',
      jacket: 'linear-gradient(135deg, #1d4ed8, #818cf8)',
    }
  }
  if (tod.includes('傍晚') || tod.includes('夕')) {
    return {
      live: 'linear-gradient(125deg, #7c2d12 0%, #ea580c 52%, #fdba74 100%)',
      jacket: 'linear-gradient(135deg, #c2410c, #fb923c)',
    }
  }
  if (item.category === '角色个人曲舞台') {
    return {
      live: 'linear-gradient(125deg, #4c1d95 0%, #9333ea 52%, #f472b6 100%)',
      jacket: 'linear-gradient(135deg, #7e22ce, #ec4899)',
    }
  }
  return {
    live: 'linear-gradient(125deg, #1d4ed8 0%, #3b82f6 48%, #f43f5e 100%)',
    jacket: 'linear-gradient(135deg, #f43f5e, #fb923c)',
  }
}

function updateTopStatus(snapshot, item) {
  const pill = document.getElementById('top-active-pill')
  const text = document.getElementById('top-active-text')
  const navBadge = document.getElementById('nav-console-badge')
  const mounted = snapshot?.mountStatus === 1
  if (pill && text) {
    pill.classList.toggle('idle', !mounted)
    const label = mounted
      ? (item?.musicTitle || item?.displayName || snapshot.activeStageId || '已接入舞台')
      : snapshot?.mountStatus === 2 ? '正在切换舞台…' : '未接入舞台'
    text.textContent = mounted ? `已接入：${label}` : label
  }
  if (navBadge) navBadge.textContent = mounted ? '运行中' : '空闲'
}

let packageLabels=new Map()
export function setPackageLabels(library){
 packageLabels=new Map(library.map(pack=>[pack.id,pack.name]))
 if(lastStatus)applyMountStatus(lastStatus)
}
function applyMountStatus(snapshot) {
 if(snapshot.sourceKind===2||snapshot.externalProfile){
  const id=snapshot.externalProfile?.split('/')[0]||(snapshot.meni?'meni-shuki-rush':snapshot.activeStageId?.split('/')[0])
  snapshot={...snapshot,externalPackageName:packageLabels.get(id)}
 }
  const vocalChanged = snapshot.performanceSinger !== lastStatus?.performanceSinger ||
    snapshot.performanceVersion !== lastStatus?.performanceVersion
  if (!lastStatus) showLoading('initialStatus')
  lastStatus = snapshot
  renderAA(snapshot.antialiasing)
  showLoading('runtime', !busy && snapshot.mountStatus === 2 ? '正在切换舞台' : '')
  showLoading('vocal', snapshot.vocalSwitchPending ? '正在切换演出音源' : '')
  const previous = activeStageId
  activeStageId = snapshot.sourceKind === 1 && snapshot.mountStatus === 1 ? snapshot.activeStageId : ''
  if (locateActive) locateActive.hidden = !activeStageId
  if (muteSceneBgm && snapshot.muteSceneBgm !== undefined) {
    muteSceneBgm.checked = Boolean(snapshot.muteSceneBgm)
  }
  if (muteSceneBgmRow) {
    muteSceneBgmRow.title = '静音摄影场景原有的背景音乐，避免与舞台歌曲同时播放。'
  }
  const item = stages.find(stage => stage.id === activeStageId)
  updateTopStatus(snapshot, item)
  stageConsole.render(snapshot, item, busy, performanceVersions[activeStageId] ?? [])
  document.dispatchEvent(new CustomEvent('stage-status', { detail: snapshot }))
  if (previous !== activeStageId || (activeStageId && vocalChanged) || heroKey !== keyForHero()) queueStageRender()
  syncPlayer()
}

async function settledStatus(snapshot, showCacheNotice) {
  let timeouts = 0
  while (snapshot.mountStatus === 2) {
    if (!showCacheNotice || snapshot.checkingOctoCache || snapshot.downloadPercent >= 0 ||
        lastStatus?.checkingOctoCache || lastStatus?.downloadPercent >= 0) {
      if (showCacheNotice && !timeouts) renderMountCacheNotice(snapshot)
      applyMountStatus(snapshot)
    } else if (!timeouts && mountNoticePhase) {
      renderMountCacheNotice(snapshot)
    }
    await new Promise(resolve => window.setTimeout(resolve, 300))
    try {
      snapshot = await requestStage('stage.status')
      timeouts = 0
    } catch (error) {
      if (error.code !== 'stage_response_timeout') throw error
      if (++timeouts >= 3) throw new Error('无法读取舞台接入状态。')
      if (showCacheNotice && mountNoticePhase) renderCacheNotice(cacheSummary.textContent, null,
        '游戏暂时未返回进度，正在等待状态更新。', cacheLog.textContent, false)
    }
  }
  return snapshot
}

async function prepareNativeTimeline(params, name) {
  const state = lastStatus ?? await requestStage('stage.status')
  if (!state.timelinePreparation) return
  let status = await requestStage('stage.cache.prepare', params)
  const started = performance.now()
  while (status.working) {
    const phase = status.activity === 'timeline' ? '正在还原演出时间轴'
      : status.phase === 'repair' ? '正在补齐缺失的演出资源' : '正在检查演出资源'
    const progress = status.total ? '（' + status.checked + '/' + status.total + '）' : ''
    showLoading('mount', name + ' · ' + phase + progress + (status.current ? '\n' + status.current : ''))
    await new Promise(resolve => window.setTimeout(resolve, performance.now() - started > 250 ? 300 : 60))
    status = await requestStage('stage.cache.status')
  }
  if (status.error) throw new Error(status.error)
  if (status.failed.length) throw new Error('无法补齐原生演出资源：' + status.failed.join('、'))
}

export async function changeStage(method, params = {}, beforeMount) {
  if (busy) return false
  const unloading = method === 'stage.unmount'
  const showCacheNotice = method === 'stage.mountNative'
  busy = true
  mountingNative = showCacheNotice
  ++generation
  pendingStageId = params.id ?? (unloading ? activeStageId : '')
  const item = stages.find(stage => stage.id === pendingStageId)
  const name = item ? title(item) : params.fileName || (method === 'stage.mountMeniGeometry' ? 'Meni Shuki Rush' : lastStatus?.externalPackageName) || '外部舞台'
  const loadingText = name + (unloading ? ' · 正在卸载舞台' : ' · 正在载入舞台')
  showLoading('mount', loadingText)
  libraryFeedback('')
  stageConsole.feedback('')
  if (lastStatus) applyMountStatus(lastStatus)
  renderStages()
  try {
    if (showCacheNotice) {
      if (cacheRepairRun) await cacheRepairRun
      cacheRepair.disabled = true
      mountNoticePhase = ''
      transfer = null
      await prepareNativeTimeline(params, name)
      showLoading('mount', loadingText)
      await Promise.race([
        new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))),
        new Promise(resolve => window.setTimeout(resolve, 50)),
      ])
    }
    if (beforeMount) await beforeMount()
    const result = await settledStatus(await requestStage(method, params, method==='stage.external.playPackage'?30000:5000), showCacheNotice)
    applyMountStatus(result)
    if (result.mountStatus !== (unloading ? 0 : 1)) {
      throw new Error(unloading ? '卸载未完成，详细原因见 GakuLoader 日志。'
        : '舞台未能显示，详细原因见 GakuLoader 日志。')
    }
    if (showCacheNotice && mountNoticePhase) {
      const status = result.mountOctoRepair
      if (status?.error || status?.failed.length) {
        const summary = status.error || `舞台已接入，另有 ${status.failed.length} 项缓存补齐失败。`
        renderCacheNotice(summary, null, '', cacheFileList(status.missing, status), false)
      } else {
        dismissNotice(cacheNotification)
      }
    }
    showStagePage(unloading ? 'library' : 'console')
    return true
  } catch (error) {
    if (showCacheNotice) {
      showNotice(cacheNotification)
      renderCacheNotice(error.message, null, '', cacheLog.textContent, false)
    } else {
      libraryFeedback(error.message)
    }
    return false
  } finally {
    busy = false
    mountingNative = false
    if (showCacheNotice) cacheRepair.disabled = Boolean(cacheRepairRun)
    pendingStageId = ''
    showLoading('mount')
    if (lastStatus) applyMountStatus(lastStatus)
    renderStages()
    refreshMountedCard()
  }
}

function refreshMountedCard() {
  if (!webview || busy || statusPending) return
  statusPending = true
  const epoch = generation
  requestStage('stage.status').then(snapshot => {
    if (epoch === generation && !busy) applyMountStatus(snapshot)
  }).catch(() => {
    if (epoch !== generation || busy || lastStatus || firstStatusFailed) return
    firstStatusFailed = true
    showLoading('initialStatus', '正在重试读取舞台状态')
    queueStageRender()
  }).finally(() => { statusPending = false })
}

async function downloadStage(item) {
  if (download?.status === 'working') return
  download = { id: item.id, status: 'working', done: 0, total: 0 }
  showLoading('download', '正在下载舞台 · ' + title(item))
  renderStages()
  try {
    download = await requestStage('stage.native.download', { id: item.id })
    while (download.status === 'working') {
      renderStages()
      await new Promise(resolve => window.setTimeout(resolve, 500))
      download = await requestStage('stage.native.downloadStatus')
    }
    if (download.status !== 'ready') throw new Error(download.message || '舞台下载失败。')
    if (!available) available = new Set()
    available.add(item.id)
    libraryFeedback(`${item.displayName}已下载，可以接入当前摄影。`)
  } catch (error) {
    libraryFeedback(error.message)
  } finally {
    download = null
    showLoading('download')
    renderStages()
  }
}

import { I } from './icons.js'
import media from './stage-art.json'
import { stageCharacters } from './stage-console.js'

const $=s=>document.querySelector(s), $$=s=>[...document.querySelectorAll(s)]
const S={active:-1, list:false, sort:'默认顺序',avail:'全部状态',view:'library'}
const covers={},versions={},saved=new Set()
try{for(const id of JSON.parse(localStorage.getItem('stage.saved')||'[]'))saved.add(id)}catch{}
const needsDownload=i=>available&&!available.has(stages[i].id)
const esc=t=>String(t??'').replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;')
const btn=(a,t,c='',title='')=>`<button data-do="${a}" class="${c}" ${title?'title="'+esc(title)+'" aria-label="'+esc(title)+'"':''}>${t}</button>`
const ib=(a,k,title,c='')=>btn(a,I(k),'icon '+c,title)
const categoryText=x=>x.external?x.builtin?'内置':'已导入':x.category.replace(/(.+)舞台$/,(_,s)=>['结局','独立'].includes(s)?s+'舞台':s.trim())
const title=x=>x.musicTitle||x.displayName
const artist=x=>x.category==='角色个人曲舞台'?x.displayName.split(' #')[0]:categoryText(x)
const fmt=t=>[Math.floor(t/60),Math.floor(t%60)].map(v=>String(v).padStart(2,'0')).join(':')
const art=(i,kind='live')=>{
 const x=stages[i],key=(linkedVocal(x)?'':covers[i])||versions[i]||''
 if(!x.art?.includes(kind))return ''
 return './covers/'+x.id+'_'+(key&&x.art.includes(key+'_'+kind)?key+'_':'')+kind+'.webp'
}
const picture=(i,k='live')=>art(i,k)?`<img alt="" loading="lazy" data-art="${i}" data-kind="${k}" width="${k==='live'?2:1}" height="1" src="${art(i,k)}">`:`<div class="placeholder p${i%3}">${I(stages[i].external?'layers':'sun',40)}</div>`
const current=()=>stages[S.active]
const day=x=>x.timeOfDay?I(x.timeOfDay==='夜晚'?'moon':'sun',14)+x.timeOfDay:''
const meta=x=>`<span class="meta">${esc(artist(x))}${day(x)?'<em></em>'+day(x):''}</span>`
const dialog=$('#stage-dialog')
function modal(t,body,foot='',wide=false){
 dialog.className=wide?'wide':''
 dialog.innerHTML=`<div class="heading"><h2 id="dialog-title">${esc(t)}</h2>${ib('close','close','关闭')}</div><div class="inside">${body}</div>${foot?'<footer>'+foot+'</footer>':''}`
 if(!dialog.open)dialog.showModal()
}
const hero=()=>{
 const x=current()
 if(!x&&lastStatus?.mountStatus===1)return btn('console',esc(lastStatus.externalPackageName||lastStatus.activeStageId)+' · 进入控制台','soft')
 if(!x)return '<div class="notice">'+(stageNotice() || '未接入舞台 · 选择下方舞台后即可打开控制台')+'</div>'
 const scene=picture(S.active)
 const jacket=art(S.active,'jacket')?picture(S.active,'jacket'):scene
 return `<section class="hero">
 <div class="heroAmbient" aria-hidden="true">${jacket}</div>
 <div class="visual" aria-hidden="true"><div class="heroGlow">${scene}</div>${scene}</div>
 <div class="heroText"><div class="eyebrow">${I('wave',19)}当前舞台</div>
 <div class="heroTitle"><h1 class="stageTitle">${esc(title(x))}</h1>${detailButton(S.active)}</div>
 <div class="sub">${x.musicTitle?esc(artist(x))+'<em></em>':''}${x.external?'外部舞台':x.category==='角色个人曲舞台'?'角色个人曲':x.musicTitle?'内置舞台':categoryText(x)}${day(x)?'<em></em>'+day(x):''}</div>
 <div class="row">${btn('console','进入控制台'+I('arrow',16),'primary')+btn('locate','定位舞台','soft locateStage','定位当前舞台')+btn('unmount','卸载舞台','danger quickUnload','卸载当前舞台')}
 ${lastStatus?.duration?btn('play','<span class="playIcon"></span><span class="now"></span><span class="separator">/</span>'+fmt(lastStatus.duration)+'<b id="shortBar"></b>','mini','播放或暂停'):''}</div></div></section>`
}
function stageAction(i){
 const name=title(stages[i])
 if(mountingNative && pendingStageId===stages[i].id)
  return '<button class="go mountBusy" disabled aria-busy="true">载入中</button>'
 if(S.active===i)return btn('unmount','卸载舞台','go removeStage','卸载舞台 '+name)
 if(!available)return btn('retry',availabilityError?'重试':'读取中','go')
 if(download?.id===stages[i].id)return btn('wait',download.total?download.done+'/'+download.total:'准备中','go')
 if(needsDownload(i))return btn('download:'+i,'下载','go','下载舞台 '+name)
 return btn('mount:'+i,'载入舞台','go','载入舞台 '+name)
}
function cards(){
 const result=stages.map((x,i)=>i).filter(i=>{
  const x=stages[i]
  return (category==='ALL'||x.category===category)&&(!S.saved||saved.has(stages[i].id))&&
  (!S.query||[title(x),x.displayName,x.association,x.id,x.musicId,artist(x)].join(' ').toLowerCase().includes(S.query.trim().toLowerCase()))&&
  (S.avail==='全部状态'||(S.avail==='需下载'?needsDownload(i):!needsDownload(i)&&!x.referenceOnly))
 })
 if(S.sort==='按曲名')result.sort((i,j)=>title(stages[i]).localeCompare(title(stages[j]),'zh'))
 if(S.sort==='按时长')result.sort((i,j)=>(stages[j].duration||0)-(stages[i].duration||0))
 const section=category==='ALL'?'':categoryText({category})
 $('#library-title').textContent=[S.saved?'我的收藏':'',section].filter(Boolean).join(' · ')||(S.query.trim()||S.avail!=='全部状态'?'筛选结果':'全部舞台')
 $('#library-count').textContent=String(result.length)
 $('#cards').className=S.list?'playlist':'tiles'
 $('#cards').innerHTML=result.map((i,index)=>{
  const x=stages[i],active=S.active===i, need=needsDownload(i)
  const selectable=x.versions?.length>1||x.coverOptions
  const pick=selectable?'<div class="pick">'+I(x.coverOptions?'layers':'mic',15)+(voice(i,true)||options(i,true))+'</div>':x.musicTitle?'<div class="pick">'+I('mic',15)+'<span class="fixedSource">原版音源'+(x.slots?' · '+esc(String(x.slots))+'人':'')+'</span></div>':''
  const save=ib('save:'+i,'heart',saved.has(stages[i].id)?'取消收藏':'收藏 '+title(x),'save '+(saved.has(stages[i].id)?'liked':''))
  const action=x.referenceOnly?'':stageAction(i)
  const label='<span class="cardName"><strong title="'+esc(title(x))+'">'+esc(title(x))+'</strong>'+detailButton(i,'cardDetail')+'</span>'
  const asset='<code class="asset">'+esc(x.id)+'</code>'
  const jacket=art(i,'jacket')?picture(i,'jacket'):''
  if(S.list){
   const leading=active?btn('console:'+i,I('wave',17),'rowLive','已接入 · 打开控制台'):'<span class="rowIndex">'+String(index+1).padStart(2,'0')+'</span>'
   const cover=btn('detail:'+i,jacket||picture(i),'rowCover','查看 '+title(x)+' 的详情')
   return `<article class="songRow ${active?'active':''}" id="card${i}">
    ${art(i)?'<div class="rowArt">'+picture(i)+'</div>':''}
    ${leading}${cover}
    <div class="caption">${label}${meta(x)}${asset}</div>
    ${pick}
    <time>${x.duration?fmt(x.duration):'—'}</time>
    ${save}${action||'<span class="pendingStage">待核对</span>'}
   </article>`
  }
  return `<article class="${active?'active':''}" id="card${i}">
   <div class="tile">
   <span class="pic">${picture(i)}${x.duration?'<time class="liveDuration">'+fmt(x.duration)+'</time>':''}${active?btn('console:'+i,I('wave',14)+'已接入'+I('right',12),'badge activeLink','打开控制台'):x.referenceOnly?'<span class="badge">待核对</span>':need?'<span class="badge">需下载</span>':''}</span>
   <span class="caption">${jacket?'<span class="cardJacket">'+jacket+'</span>':''}<span class="cardCopy">${label}${meta(x)}${asset}</span></span></div>
   <div class="cardActions">${pick||'<div class="pick staticPick">'+I(x.motionDuration?'wave':'person',15)+(x.motionDuration?'角色动作轨':x.venueAudio?'摄影站位 · 原版音源':'摄影站位')+'</div>'}${action}</div>${save}
  </article>`
 }).join('')||`<div class="empty">${I(S.saved?'heart':'search',34)}<h2>${S.saved&&!saved.size?'还没有收藏舞台':'没有匹配的舞台'}</h2>${btn('reset','查看全部舞台','soft')}</div>`
}
const select=(k,t,opts,v,compact=false)=>`<label class="field">${compact?'':t}<select data-key="${k}" aria-label="${t}">${opts.map(o=>{const [a,b]=Array.isArray(o)?o:[o,o];return '<option value="'+esc(a)+'" '+(a==v?'selected':'')+'>'+esc(b)+'</option>'}).join('')}</select></label>`
function linkedVocal(x){
 return x.slots===1 && !x.coverOptions && x.versions?.length>1
}
function options(i,compact=false){
 const x=stages[i]
 if(x.coverOptions)return select('cover:'+i,'封面',x.coverOptions.map(o=>[o.id,o.label]),covers[i]||'',compact)
 if(linkedVocal(x)){
  const choices=x.versions.map(({id,label})=>{
   const singer=vocalCoverCharacter(id)
   if(!id)return [id,x.id==='env_3d_live_all002-00-noon'?'自动匹配（默认花海咲季）':'自动匹配']
   return [id,(stageCharacters[singer]||label.replace(/\s*演唱$/,''))+(x.art?.includes(singer+'_live')?'':'（默认封面）')]
  })
  return select('voice:'+i,'封面与演出音源',choices,x.version,compact)
 }
 const portraits=Object.entries(stageCharacters).filter(([id])=>id!=='cmmn'&&x.art?.includes(id+'_live'))
 if(!portraits.length)return ''
 return select('cover:'+i,'封面',[['',x.versions?.length>1?'跟随音源':'默认封面'],...portraits],covers[i]||'',compact)
}
async function copyAsset(button){
 const code=button.previousElementSibling
 try{
  await navigator.clipboard.writeText(code.textContent)
  button.innerHTML=I('check',16)
  button.title='已复制'
  setTimeout(()=>{button.innerHTML=I('copy',16);button.title='复制资产 ID'},1400)
 }catch{
  const range=document.createRange(),selection=getSelection()
  range.selectNodeContents(code)
  selection.removeAllRanges();selection.addRange(range)
  button.title='已选中，请按 Ctrl+C 复制'
 }
}
function details(i){
 const x=stages[i],active=S.active===i
 const fact=(icon,key,value)=>`<div><dt>${I(icon,14)}${key}</dt><dd>${value}</dd></div>`
 const facts=[
  x.duration&&fact('clock','时长',fmt(x.duration)),
  x.slots&&fact('person','站位',x.slots+' 位'),
  x.sizeBytes&&fact('box','舞台包',(x.sizeBytes/1048576).toFixed(1)+' MB'),
  x.dependencyCount!=null&&fact('layers','依赖',x.dependencyCount+' 项')
 ].filter(Boolean)
 const status=active?'已接入':x.referenceOnly?'待核对':needsDownload(i)?'需下载':'已就绪'
 const footer=active?(S.view==='library'?btn('locate','定位舞台','soft')+btn('unmount','卸载舞台','danger','卸载并还原背景')+btn('console','进入控制台','primary'):'')
  :x.referenceOnly?'':btn('close','取消','soft')+(needsDownload(i)?btn('download:'+i,I('download')+'下载舞台','primary'):btn('mount:'+i,'载入舞台'+I('arrow',16),'primary'))
 dialog.dataset.stage=i
 modal('舞台详情',`<div class="preview stageArt">${picture(i)}
  <span class="stageState">${I(active?'wave':needsDownload(i)?'download':'layers',15)}${status}</span>
  ${ib('save:'+i,'heart',saved.has(x.id)?'取消收藏':'收藏','starStage '+(saved.has(x.id)?'liked':''))}
 </div>
 <div class="row detailName">${art(i,'jacket')?'<div class="jacket">'+picture(i,'jacket')+'</div>':''}
 <div class="break"><h3>${esc(title(x))}</h3><p>${esc(x.musicTitle?x.displayName:categoryText(x))}</p></div></div>
 ${facts.length?'<dl class="stageFacts">'+facts.join('')+'</dl>':''}
  ${options(i)}
 ${x.referenceOnly?'<p>结局版本待核对，暂时无法接入。</p>':''}
  <div class="assetId"><span>资产 ID</span><code>${esc(x.id)}</code>${ib('copyAsset','copy','复制资产 ID')}</div>`,footer)
 dialog.classList.add('stageDetails')
 syncVocalSelectors(i)
}
function detailButton(i,kind='detailCue'){
 return btn('detail:'+i,'舞台详情',kind,title(stages[i])+' · 查看舞台详情')
}
const exits = new WeakMap()
function showNotice(card){
 exits.get(card)?.cancel()
 exits.delete(card)
 card.inert=false
 card.hidden=false
}
function dismissNotice(card){
 if(card.hidden || exits.has(card))return
 if(matchMedia('(prefers-reduced-motion: reduce)').matches){card.hidden=true;return}
 card.inert=true
 const exit=card.animate([{opacity:getComputedStyle(card).opacity},{opacity:0}],{duration:280,easing:'ease-out',fill:'forwards'})
 exits.set(card,exit)
 exit.onfinish=()=>{
  if(exits.get(card)!==exit)return
  card.hidden=true
  exit.cancel()
  exits.delete(card)
 }
}
$('#feedback').append($('#stage-cache-report'))
for(const node of $$('#feedback>.notice')){
 const card=document.createElement('section')
 card.className='toastCard'
 const icon=({ 'camera-status':'camera','console-feedback':'sliders' })[node.id]||'layers'
 node.before(card)
 card.innerHTML=I(icon,19)+ib('dismiss','close','关闭通知','dismiss')
 card.insertBefore(node,card.lastElementChild)
 const fadingText=document.createElement('span')
 fadingText.className='notice'
 fadingText.setAttribute('aria-hidden','true')
 node.after(fadingText)
 let previous='',timer
 card.hidden=true
 const refresh=()=>{
  const value=node.hidden?'':node.textContent
  if(previous===value)return
  clearTimeout(timer)
  fadingText.textContent=value?'':previous
  previous=value
  if(!value){dismissNotice(card);return}
  showNotice(card)
  timer=setTimeout(()=>dismissNotice(card),6500)
 }
 new MutationObserver(refresh).observe(node,{attributes:true,childList:true,characterData:true,subtree:true})
 card.lastElementChild.onclick=()=>{clearTimeout(timer);dismissNotice(card)}
 refresh()
}
$('#feedback').addEventListener('click',e=>{
 if(e.target.closest('[data-do=dismiss]'))e.stopPropagation()
})
let pinTop=0, shelf=null
function syncShelf(){
 if(shelf)shelf.classList.toggle('pinned',shelf.getBoundingClientRect().top<=pinTop+.5)
}
function measureShelf(){
 shelf=$('.shelf')
 const header=$('header')
 pinTop=getComputedStyle(header).position==='sticky'?header.offsetHeight:0
 document.documentElement.style.setProperty('--header-height',pinTop+'px')
 document.documentElement.style.setProperty('--shelf-height',(shelf?.offsetHeight||0)+'px')
 syncShelf()
}
function firstResult(){
 setShelfCompact(false)
 if(!shelf?.classList.contains('pinned'))return
 const content=$('#internal-page').hidden?$('#external-page'):$('#internal-page')
 window.scrollBy(0,content.getBoundingClientRect().top-pinTop-shelf.offsetHeight)
}
window.addEventListener('resize',measureShelf)
let lastShelfY=0
function setShelfCompact(compact){
 if(!shelf||shelf.classList.contains('compact')===compact)return
 const height=shelf.offsetHeight
 const y=scrollY
 shelf.classList.toggle('compact',compact)
 measureShelf()
 // Keep the same cards in place when the toolbar changes height.
 if(y>0&&shelf.classList.contains('pinned'))
  window.scrollTo({top:y+shelf.offsetHeight-height,behavior:'instant'})
 lastShelfY=scrollY
}
new ResizeObserver(measureShelf).observe($('.shelf'))
window.addEventListener('scroll',()=>{
 if(!shelf||S.view!=='library')return
 syncShelf()
 const delta=scrollY-lastShelfY
 if(!shelf.classList.contains('pinned')||delta<-10)setShelfCompact(false)
 else if(delta>20&&!shelf.classList.contains('compact')&&!shelf.querySelector('.libraryTools :is(input:focus,:focus-visible)')&&filterTray.hidden){
  const content=$('#internal-page').hidden?$('#external-page'):$('#internal-page')
  const tools=shelf.querySelector('#filters:not([hidden]) .libraryTools,#external-tools:not([hidden]) .libraryTools')
  if(tools&&pinTop+shelf.offsetHeight-content.getBoundingClientRect().top>tools.offsetHeight+24)
   setShelfCompact(true)
 }
 if(delta>20||delta<-10||scrollY===0)lastShelfY=scrollY
},{passive:true})
function locateStage(){
 const id='#card'+S.active
 if(dialog.open)dialog.close()
 if(!$(id)){
  reset()
  renderStages()
 }
 const card=$(id),box=card.getBoundingClientRect(),inset=pinTop+shelf.offsetHeight
 const target=scrollY+box.top-inset-Math.max(0,(innerHeight-inset-box.height)/2)
 const top=Math.max(0,Math.min(target,document.documentElement.scrollHeight-innerHeight))
 const reduce=matchMedia('(prefers-reduced-motion: reduce)').matches
 card.querySelector('.cardDetail').focus({preventScroll:true})
 const highlight=()=>{
  if(!card.isConnected)return
  card.getAnimations().filter(a=>a.id==='locate').forEach(a=>a.cancel())
  card.animate([{boxShadow:'0 0 0 2px #91caff,0 0 24px #4097ff75'},{}],
   {id:'locate',duration:reduce?0:1250,easing:'ease-out'})
 }
 if(reduce||Math.abs(scrollY-top)<1){
  window.scrollTo(0,top);highlight();return
 }
 const start=performance.now()
 function onArrival(){
  if(!card.isConnected)return
  if(Math.abs(scrollY-top)<1)highlight()
  else if(performance.now()-start<2500)requestAnimationFrame(onArrival)
 }
 window.scrollTo({top,behavior:'smooth'})
 requestAnimationFrame(onArrival)
}
function voice(i){
 const x=stages[i]
 const choices=x.versions.map(v=>{
  const label=v.id?v.label:'自动匹配人物音源'
  return [v.id,S.list?label:v.id?label.replace(/\s*演唱$/,''):'自动匹配']
 })
 return x.versions.length>1?select('voice:'+i,'演出音源',choices,x.version,true):''
}
let heroKey=''
const keyForHero=()=>[lastStatus?.mountStatus,lastStatus?.activeStageId,lastStatus?.externalPackageName,lastStatus?.duration,lastStatus?.mountStatus===1?'':stageNotice()].join('/')
// Coalesce asynchronous startup responses without delaying user actions.
let stageRenderFrame = null, stageRenderTimer
function queueStageRender(){
 if(stageRenderFrame!==null || !stages.length)return
 stageRenderFrame=requestAnimationFrame(renderStages)
 // WebView may suspend animation frames while the panel is opening.
 stageRenderTimer=setTimeout(renderStages, 24)
}
function renderStages(){
 if(stageRenderFrame!==null)cancelAnimationFrame(stageRenderFrame)
 clearTimeout(stageRenderTimer)
 stageRenderFrame=null
 S.active=stages.findIndex(x=>x.id===activeStageId)
 S.query=search.value
 stages.forEach((x,i)=>{
  x.versions=performanceVersions[x.id]||[]
  x.version=(i===S.active?lastStatus.performanceVersion:selectedVersions.get(x.id))??x.versions[0]?.id??''
  versions[i]=vocalCoverCharacter(x.version,i===S.active?lastStatus.performanceSinger:'')
 })
 heroKey=keyForHero()
 $('#hero').innerHTML=hero()
 if(dialog.open && dialog.classList.contains('stageDetails')){
  const i=Number(dialog.dataset.stage)
  const field=dialog.querySelector('select[data-key]')?.closest('.field')
  if(field && linkedVocal(stages[i]) && field.querySelector('select').dataset.key==='cover:'+i)
   field.outerHTML=options(i)
  syncStageArt(i)
 }
 cards()

 for(const b of $$('#cards .go')) b.disabled=busy||!webview||b.dataset.do==='wait'||(b.dataset.do==='retry'&&!availabilityError)||(!!download&&b.dataset.do.startsWith('download'))
 for(const b of $$('#cards select')) b.disabled=busy||(b.dataset.key==='voice:'+S.active&&$('#performance-vocal-version').disabled)
 for(const b of $$('[data-category]'))b.classList.toggle('chosen',b.dataset.category===category)
 syncFilters()
 $('[data-do=saved]').classList.toggle('liked',!!S.saved)
 for(const b of $$('.seg [data-do]'))b.classList.toggle('on',b.dataset.do===(S.list?'list':'grid'))
 measureShelf()
 syncPlayer()
}
function fill(input){
 input.style.setProperty('--fill',100*(+input.value-input.min)/((input.max||100)-input.min||1)+'%')
}
document.addEventListener('input',e=>{if(e.target.type==='range')fill(e.target)})
function syncPlayer(){
 const mounted=lastStatus?.mountStatus===1
 const idle=!mounted&&!busy&&lastStatus?.mountStatus!==2
 $('#idleStage').hidden=!idle
 if(idle){
  const message=stageNotice()
  const heading=$('#idleStage h2')
  const label=message||'尚未接入舞台'
  if(heading.textContent!==label)heading.textContent=label
  $('#idleStage button').hidden=!!message
 }
 $('#console-dock').hidden=idle
 $('#console-page .desk').hidden=idle
 const summary=[]
 const status=(icon,message)=>{if(message)summary.push('<span>'+I(icon,14)+esc(message)+'</span>')}
 if(mounted && (lastStatus.sourceKind===2 || lastStatus.externalProfile)){
  if(lastStatus.external&&!lastStatus.externalProfile){
   const show=lastStatus.external
   status('person',show.bound+' / '+show.actors+' 人绑定')
   status('camera',show.cameraActive?'包内镜头':'摄影镜头')
   status('sound',show.audioReady?'包内音频':'无独立音频')
  }
  if(!$('#stage-performance').hidden)status('person',$('#sum-cast')?.textContent)
  if(!$('#acc-camera').hidden)status('camera',$('#sum-cam')?.textContent)
  if(!lastStatus.duration)status('layers','仅场景')
  if(lastStatus.meniFollow)status('wave','由 Motion 控制')
 }
 if($('#moduleSummary').dataset.value!==summary.join('')){
  $('#moduleSummary').innerHTML=$('#moduleSummary').dataset.value=summary.join('')
 }
 for(const b of $$('.hero [data-do=unmount]'))b.disabled=busy

 if(current())syncVocalSelectors(S.active)
 const mini=$('.hero .mini')
 if(mini){
  mini.disabled=$('#transport-play').disabled
  mini.querySelector('.now').textContent=fmt(lastStatus.time||0)
  $('#shortBar').style.width=Math.min(100,100*(lastStatus.time||0)/lastStatus.duration)+'%'
  if(mini.dataset.state!==String(lastStatus.playing)){
   mini.dataset.state=String(lastStatus.playing)
   mini.querySelector('.playIcon').innerHTML=I(lastStatus.playing?'pause':'play',14)
   mini.title=lastStatus.playing?'暂停':'播放'
  }
 }
 for(const input of $$('input[type=range]'))fill(input)
}
const filterButton=$('[data-do=filter]')
const filterTray=document.createElement('div')
filterTray.id='stage-filter-tray'
filterTray.hidden=true
$('#libActions').append(filterTray)
filterButton.setAttribute('aria-controls',filterTray.id)
filterButton.setAttribute('aria-expanded','false')
filterButton.setAttribute('aria-label','筛选与排序')
const choices=[
 ['sort','排序',['默认顺序','按曲名','按时长']],
 ['avail','状态',['全部状态','已就绪','需下载']]
]
for(const [key,label,values] of choices){
 const group=document.createElement('div')
 group.setAttribute('role','group')
 group.setAttribute('aria-label',label)
 group.innerHTML='<span>'+label+'</span>'
 for(const value of values){
  const option=document.createElement('button')
  option.textContent=value
  option.dataset.filterKey=key
  option.onclick=()=>{
   if(S[key]===value)return
   S[key]=value
   renderStages()
   firstResult()
  }
  group.append(option)
 }
 filterTray.append(group)
}
filterTray.insertAdjacentHTML('beforeend',btn('clear','恢复默认','filterReset'))
function syncFilters(){
 const active=choices.some(([key,,values])=>S[key]!==values[0])
 filterButton.classList.toggle('on',active||!filterTray.hidden)
 filterTray.querySelector('.filterReset').disabled=!active
 for(const option of filterTray.querySelectorAll('[data-filter-key]'))
  option.setAttribute('aria-pressed',String(S[option.dataset.filterKey]===option.textContent))
}
const resourceButton=$('#resource-toggle')
const resourceTray=$('#resource-tray')
const aaButton=$('#aa-toggle')
const aaTray=$('#aa-tray')
const aaStatus=$('#aa-status')
const aaOptions=[...aaTray.querySelectorAll('[data-aa]')]
const aaLabel=mode=>aaOptions.find(option=>option.dataset.aa===mode)?.textContent ?? '未知'
let aaSaving=false, aaError=''
function renderAA(state){
 const mode=state?.mode ?? 'game'
 const label=$('#aa-value')
 if(label.textContent!==aaLabel(mode))label.textContent=aaLabel(mode)
 for(const option of aaOptions){
  option.setAttribute('aria-pressed',String(option.dataset.aa===mode))
  option.disabled=aaSaving||!state
 }
 const actual=state?.current
 const mismatch=state?.active && mode!=='game' && mode!==actual
 const message=aaError || (aaSaving?'正在保存…':!state?
  (webview?'等待插件连接':'请在 GakuLoader 中打开面板'):
  !state.active?'自动保存，接管相机时生效':
  actual==='unknown'?'当前相机未提供抗锯齿设置':
  '当前相机 · '+aaLabel(actual)+(mismatch?'（未应用所选模式）':''))
 aaButton.title='已选：'+aaLabel(mode)+'\n'+message
 aaStatus.hidden=!!state && !aaError && (aaSaving || !(mismatch || (state.active && actual==='unknown')))
 if(aaStatus.textContent!==message)aaStatus.textContent=message
}
function toggleAA(open){
 if(open){
  toggleResources(false)
  toggleFilters(false)
  aaError=''
  renderAA(lastStatus?.antialiasing)
 }
 aaTray.hidden=!open
 aaButton.setAttribute('aria-expanded',String(open))
}
aaButton.onclick=()=>toggleAA(aaTray.hidden)
aaButton.parentElement.addEventListener('keydown',e=>{
 if(!['ArrowUp','ArrowDown','Home','End'].includes(e.key))return
 e.preventDefault()
 if(aaTray.hidden)toggleAA(true)
 const current=aaOptions.indexOf(e.target)
 const index=e.key==='Home'?0:e.key==='End'?aaOptions.length-1:
  current<0?aaOptions.findIndex(o=>o.getAttribute('aria-pressed')==='true'):
  (current+(e.key==='ArrowUp'?-1:1)+aaOptions.length)%aaOptions.length
 aaOptions[index]?.focus({preventScroll:true})
})
aaTray.onclick=async e=>{
 const option=e.target.closest('[data-aa]')
 if(!option||aaSaving||option.disabled)return
 if(option.getAttribute('aria-pressed')==='true'){
  aaError=''
  renderAA(lastStatus?.antialiasing)
  return
 }
 aaError=''
 aaSaving=true
 renderAA(lastStatus?.antialiasing)
 try{
  const snapshot=await requestStage('stage.antialiasing',{mode:option.dataset.aa})
  if(!snapshot?.antialiasing)throw new Error('当前插件不支持抗锯齿管理。')
  applyMountStatus(snapshot)
 }catch(error){
  aaError=error.message
 }finally{
  aaSaving=false
  renderAA(lastStatus?.antialiasing)
  if(!aaTray.hidden && document.activeElement===document.body)option.focus({preventScroll:true})
 }
}
function toggleResources(open){
 if(open){toggleFilters(false);toggleAA(false)}
 resourceTray.hidden=!open
 resourceButton.setAttribute('aria-expanded',String(open))
}
resourceButton.onclick=()=>toggleResources(resourceTray.hidden)
resourceTray.onclick=e=>{
 if(!e.target.closest('button:not(.resourceHelp)'))return
 toggleResources(false)
 resourceButton.focus({preventScroll:true})
}
function toggleFilters(open){
 if(open){toggleResources(false);toggleAA(false)}
 filterTray.hidden=!open
 filterButton.setAttribute('aria-expanded',String(open))
 syncFilters()
}
function dismissFilters(e){
 if(!aaTray.hidden&&!aaTray.contains(e.target)&&!aaButton.contains(e.target))toggleAA(false)
 if(!resourceTray.hidden&&!resourceTray.contains(e.target)&&!resourceButton.contains(e.target))toggleResources(false)
 if(!filterTray.hidden&&!filterTray.contains(e.target)&&!filterButton.contains(e.target))toggleFilters(false)
}
document.addEventListener('pointerdown',dismissFilters,true)
document.addEventListener('focusin',dismissFilters)
document.addEventListener('keydown',e=>{
 if(e.key==='Escape'&&!aaTray.hidden){
  toggleAA(false)
  aaButton.focus({preventScroll:true})
 }
 if(e.key==='Escape'&&!resourceTray.hidden){
  toggleResources(false)
  resourceButton.focus({preventScroll:true})
 }
 if(e.key==='Escape'&&!filterTray.hidden){
  toggleFilters(false)
  filterButton.focus({preventScroll:true})
 }
})
function reset(){category='ALL';search.value='';Object.assign(S,{saved:false,sort:'默认顺序',avail:'全部状态'})}
for(const [page,icon] of [['library','layers'],['console','sliders']]){
 $('[data-page="'+page+'"]').insertAdjacentHTML('afterbegin',I(icon,17))
}
for(const k of ['toTop','saved','grid','list','filter'])$('[data-do='+k+']').innerHTML=I(k==='saved'?'heart':k)
for(const [id,k] of Object.entries({'transport-prev-frame':'prev','transport-next-frame':'next','transport-loop-row span':'loop'}))$('#'+id).innerHTML=I(k)
filterButton.insertAdjacentHTML('beforeend','<span>筛选</span>')
$('#stage-subtitle-style').innerHTML=I('sliders',15)+'歌词样式'
$('#transport-subtitles-row').insertAdjacentHTML('afterbegin',I('cc',16))
document.addEventListener('keydown',e=>{
 if(e.key!=='/'||dialog.open||S.view!=='library'||e.target.matches('input,textarea,select'))return
 const input=$('#internal-page').hidden?$('#external-tools input'):search
 if(!input)return
 e.preventDefault()
 setShelfCompact(false)
 input.focus()
})
$('#cards').addEventListener('click',e=>{
 if(e.target.closest('.cardActions .pick'))e.stopPropagation()
})
document.addEventListener('click',e=>{
 const b=e.target.closest('[data-do]')
 if(!b)return
 const [action,id]=b.dataset.do.split(':'),i=Number(id),x=stages[i]
 switch(action){
 case 'detail':details(i);return
 case 'copyAsset':copyAsset(b);return
 case 'save':
  if(saved.has(x.id))saved.delete(x.id);else saved.add(x.id)
  try{localStorage.setItem('stage.saved',JSON.stringify([...saved]))}catch{}
  if(dialog.open)details(i)
  break
 case 'play':$('#transport-play').click();return
 case 'toTop':setShelfCompact(false);window.scrollTo({top:0,behavior:'smooth'});return
 case 'filter':toggleFilters(filterTray.hidden);return
 case 'clear':S.sort='默认顺序';S.avail='全部状态';filterButton.focus({preventScroll:true});break
 case 'saved':S.saved=!S.saved;break
 case 'reset':reset();break
 case 'grid':case 'list':S.list=action==='list';break
 case 'locate':if($('#internal-page').hidden)$('[data-library=internal]').click();locateStage();return
 case 'console':case 'library':dialog.close();showStagePage(action);return
 case 'close':dialog.close();return
 case 'retry':loadAvailability();return
 case 'unmount':dialog.close();if(!busy)changeStage('stage.unmount');return
 case 'mount':case 'download':
  dialog.close()
  if(!available)return loadAvailability()
  if(busy||x.referenceOnly)return
  if(needsDownload(i)){if(!download)downloadStage(x)}
  else changeStage('stage.mountNative',{id:x.id,version:x.version})
  return
 default:return
 }
 renderStages()
 if(action!=='save')firstResult()
})
function syncVocalSelectors(i){
 const disabled=busy || (i===S.active && $('#performance-vocal-version').disabled)
 for(const picker of $$('select[data-key="voice:'+i+'"]')){
  picker.disabled=disabled
  if(picker.value!==stages[i].version)picker.value=stages[i].version
 }
}
function syncStageArt(i){
 for(const img of $$('img[data-art="'+i+'"]')){
  const url=art(i,img.dataset.kind)
  if(url && img.getAttribute('src')!==url)img.src=url
 }
 syncVocalSelectors(i)
}
document.addEventListener('change',e=>{
 const el=e.target
 if(!el.dataset.key)return
 const [k,id]=el.dataset.key.split(':'),i=Number(id),x=stages[i]
 if(k==='cover'){
  covers[i]=el.value
  for(const s of $$('select[data-key="cover:'+i+'"]'))s.value=el.value
 }else if(k==='voice'){
  if(i===S.active){
   // Only the plugin's confirmed version may update the playing stage.
   const picker=$('#performance-vocal-version')
   if(!busy&&!picker.disabled){
    picker.value=el.value
    picker.dispatchEvent(new Event('change'))
   }
   syncVocalSelectors(i)
   return
  }
  selectedVersions.set(x.id,el.value)
  x.version=el.value
  versions[i]=vocalCoverCharacter(el.value)
 }else return
 syncStageArt(i)
})


const stagePageKey = 'gakustage.activePage'

let libraryScrollY = 0
export function showStagePage(page) {
  if (S.view === "library") libraryScrollY = window.scrollY
  const tabs = Array.from(document.querySelectorAll('[data-page]'))
  if (!tabs.some(tab => tab.dataset.page === page)) return
  for (const tab of tabs) {
    const selected = tab.dataset.page === page
    tab.classList.toggle('selected',selected)
    if (selected) tab.setAttribute('aria-current', 'page')
    else tab.removeAttribute('aria-current')
    document.getElementById(`${tab.dataset.page}-page`).hidden = !selected
  }
  try { window.sessionStorage.setItem(stagePageKey, page) } catch {}
  S.view=page
  measureShelf()
  window.scrollTo({top:page==='library'?libraryScrollY:0,behavior:'instant'})
}

try {
  const previousPage = window.sessionStorage.getItem(stagePageKey)
  if (previousPage) showStagePage(previousPage)
} catch {}

document.querySelectorAll('[data-page]').forEach(tab => {
  tab.addEventListener('click', () => showStagePage(tab.dataset.page))
})
document.getElementById('top-active-pill')?.addEventListener('click', () => showStagePage('console'))
document.getElementById('page-reload')?.addEventListener('click', () => window.location.reload())

document.querySelectorAll('[data-library]').forEach(tab => {
  tab.addEventListener('click', () => {
    for (const current of document.querySelectorAll('[data-library]')) {
      const selected = current === tab
      current.classList.toggle('sel',selected)
      current.setAttribute('aria-pressed', String(selected))
      document.getElementById(`${current.dataset.library}-page`).hidden = !selected
    }
    const internal=tab.dataset.library==='internal'
    $('#filters').hidden=$('.libraryResults > h2').hidden=$('.libraryResults .seg').hidden=!internal
    $('#external-tools').hidden=$('#external-heading').hidden=internal
    toggleFilters(false)
    measureShelf()
    firstResult()
    if(internal)loadAvailability()
  })
})
$('#external-tools').addEventListener('input',firstResult)
$('#external-tools').addEventListener('click',e=>{if(e.target.closest('.chips button'))firstResult()})
search.addEventListener('input',()=>{renderStages();firstResult()})
showAssetId.onchange=()=>document.body.classList.toggle('showIds',showAssetId.checked)
muteSceneBgm?.addEventListener('change', () => {
  if (!webview) return
  const enabled = muteSceneBgm.checked
  requestStage('stage.console.settings', { key: 'muteSceneBgm', value: enabled })
    .then(next => applyMountStatus(next))
    .catch(error => {
      muteSceneBgm.checked = !enabled
      libraryFeedback(error.message)
    })
})
const categoryTabs=document.getElementById('category-tabs')
categoryTabs.addEventListener('wheel',event=>{
 if(event.ctrlKey||event.shiftKey||event.deltaX||!event.deltaY)return
 const before=categoryTabs.scrollLeft
 categoryTabs.scrollLeft+=event.deltaY*(event.deltaMode===1?16:1)
 if(categoryTabs.scrollLeft!==before)event.preventDefault()
},{passive:false})
categoryTabs.addEventListener('click', event => {
  const button = event.target.closest('[data-category]')
  if (!button) return
  category = button.dataset.category
  renderStages();firstResult()
})
showLoading('catalog', '正在读取内置舞台目录')
showLoading('versions', '正在读取歌手与演出音源')
fetch('./native_performance_versions.json').then(response => response.ok ? response.json() : {})
  .then(versions => {
    performanceVersions = versions
    if (lastStatus) applyMountStatus(lastStatus)
    queueStageRender()
  }).catch(() => {}).finally(() => showLoading('versions'))
fetch('./native_live_stages.json').then(response => {
  if (!response.ok) throw new Error('无法读取内部舞台目录。')
  return response.json()
}).then(data => {
  stages=data.stages.map(x=>({...media[x.id],...x,coverOptions:x.coverOptions?.length>1?x.coverOptions:null}))
  const navLibBadge = document.getElementById('nav-lib-badge')
  if (navLibBadge) navLibBadge.textContent = String(stages.length)
  if (lastStatus) applyMountStatus(lastStatus)
  for (const [id, name] of Object.entries({
    'cnt-all': 'ALL',
    'cnt-all-live': '全员 Live 舞台',
    'cnt-solo': '角色个人曲舞台',
    'cnt-unit': '组合曲舞台',
    'cnt-standalone': '独立舞台',
    'cnt-ending': '结局舞台',
  })) {
    document.getElementById(id).textContent = String(name === 'ALL' ? stages.length : stages.filter(item => item.category === name).length)
  }
  if (stages.length) queueStageRender()
}).catch(error => { libraryFeedback(error.message) }).finally(() => showLoading('catalog'))

function loadAvailability() {
  if (!webview || availabilityRequest) return
  availabilityError = false
  showLoading('available', '正在识别已安装的舞台')
  availabilityRequest = (async () => {
    const timeouts = [1200, 2500, 5000]
    for (const [attempt, timeout] of timeouts.entries()) {
      try {
        const result = await requestStage('stage.native.available', {}, timeout)
        if (!Array.isArray(result.ids)) throw new Error('无法读取已安装舞台')
        available = new Set(result.ids)
        libraryFeedback('')
        return
      } catch (error) {
        if (attempt === timeouts.length - 1) {
          availabilityError = true
          libraryFeedback(error.message.replace(/[。.!！]+$/, '') + '。可以点击重新读取。')
          return
        }
        await new Promise(resolve => window.setTimeout(resolve, 250))
      }
    }
  })().finally(() => {
    availabilityRequest = null
    showLoading('available')
    queueStageRender()
  })
  queueStageRender()
}

if (webview) showLoading('initialStatus', '正在读取当前舞台状态')
attachFreeCamera(webview ? requestStage : null, connecting => {
  showLoading('camera', connecting ? '正在对接相机' : '')
  if (cameraConnecting === connecting) return
  cameraConnecting = connecting
  if (lastStatus?.mountStatus === 0) queueStageRender()
})
syncPlayer()

function parseSemver(tag) {
  return String(tag || '').replace(/^v/i, '').split('.').map(n => Number.parseInt(n, 10) || 0)
}

function isNewerVersion(latest, current) {
  const a = parseSemver(latest)
  const b = parseSemver(current)
  const len = Math.max(a.length, b.length)
  for (let i = 0; i < len; ++i) {
    if ((a[i] || 0) !== (b[i] || 0)) return (a[i] || 0) > (b[i] || 0)
  }
  return false
}

const releasePattern = /^v?\d+\.\d+\.\d+$/i
const versionLink = document.getElementById('stage-version')
const updateLink = document.getElementById('stage-update-badge')
const checkButton = document.getElementById('stage-check-update')
for (const link of [versionLink, updateLink, document.getElementById('stage-repository')]) {
  link.addEventListener('click', async event => {
    if (!webview) return
    event.preventDefault()
    const target = link.id === 'stage-repository' ? 'repository' : 'release'
    try {
      await requestStage('stage.update.open', {target})
    } catch {
      window.prompt('无法打开默认浏览器，请复制以下地址', link.href)
    }
  })
}
let checkResetTimer = 0
async function checkLatestRelease(manual = false) {
  if (checkButton.disabled) return
  clearTimeout(checkResetTimer)
  checkButton.disabled = true
  checkButton.textContent = manual ? '检查中…' : '检查更新'
  const controller = new AbortController()
  const timer = setTimeout(() => controller.abort(), 12000)
  try {
    const options = {cache:'no-store',signal:controller.signal}
    const local = await fetch('./version.txt', options)
    if (!local.ok) throw new Error('version file unavailable')
    const current = (await local.text()).trim()
    if (!releasePattern.test(current)) throw new Error('invalid version')
    versionLink.textContent = 'v' + current.replace(/^v/i,'')
    versionLink.hidden = false
    const res = await fetch('https://api.github.com/repos/54yq/GakuStage/releases/latest', {
      ...options, headers: {Accept:'application/vnd.github+json'}
    })
    if (!res.ok) throw new Error('release unavailable')
    const {tag_name:tag} = await res.json()
    if (!releasePattern.test(tag)) throw new Error('invalid release')
    const newer = isNewerVersion(tag, current)
    checkButton.hidden = newer
    updateLink.hidden = !newer
    checkButton.textContent = '检查更新'
    if (newer) {
      updateLink.href = 'https://github.com/54yq/GakuStage/releases/tag/' + tag
      const nextVersion = 'v' + tag.replace(/^v/i, '')
      const hint = '当前版本 ' + versionLink.textContent + '\n新版本 ' + nextVersion + '\n点击前往更新 ↗'
      updateLink.dataset.hint = hint
      updateLink.setAttribute('aria-label', '有新版本，' + hint)
    } else if (manual) checkButton.textContent = '已是最新'
  } catch {
    if (manual) checkButton.textContent = '检查失败'
  } finally {
    clearTimeout(timer)
    checkButton.disabled = false
    if (manual) checkResetTimer = setTimeout(() => { checkButton.textContent = '检查更新' }, 3000)
  }
}

document.getElementById('stage-check-update')?.addEventListener('click', () => void checkLatestRelease(true))
void checkLatestRelease(false)

if (webview) {
  loadAvailability()
  refreshMountedCard()
  window.setInterval(refreshMountedCard, 300)
}
