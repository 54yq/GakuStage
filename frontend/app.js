import { transportClock } from './transport-clock.js'
import { bindEnding, matchEndingSinger, sharesEndingPerformance } from './ending-session.js'
import { endingCover, endingCategory, songCatalog, inCategory, findEnding, place } from './ending-songs.js'
import { attachFreeCamera } from './free-camera.js'
import { createStageConsole, vocalCoverCharacter } from './stage-console.js'


const search = document.getElementById('stage-search')
search.insertAdjacentHTML('beforebegin',I('search',17))
const showAssetId = document.getElementById('stage-show-asset-id')
const locateActive = document.getElementById('stage-locate-active')
const muteSceneBgm = document.getElementById('stage-mute-scene-bgm')
const muteSceneBgmRow = document.getElementById('stage-mute-scene-bgm-row')
const resourceVersion = document.getElementById('stage-resource-version')
const resourceDatabase = document.getElementById('stage-resource-database')
const resourceRevision = document.getElementById('stage-resource-revision')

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
// Ending previews are page-local. Never pass a preview to playback on a filter change.
const previews = new Map()
// A resolved version is a playback target, not an explicit singer preference.
const autoKey=number=>'auto-'+number
const hasSingers=(song,number)=>song.endingChoices.filter(v=>v.number===number).length>1
function playingPreview(song){
 const entry=song?.endingChoices?.find(v=>v.version===lastStatus.performanceVersion)
 return playingAuto&&entry?autoKey(entry.number):lastStatus.performanceVersion??''
}
let playingAuto=false
function changeCategory(next){
 if(next!==category && (category===endingCategory || next===endingCategory)) previews.clear()
 category=next
}
function leaveEndings(){
 if(category!==endingCategory)return
 changeCategory('ALL')
 renderStages()
}

let performanceVersions = {}
let pendingStageId = ''
let busy = false
let statusPending = false
let generation = 0
let lastStatus = null
let cameraConnecting = Boolean(webview)
let firstStatusFailed = false

function mountFailureMessage(reason) {
  switch (reason) {
    case 'missing-environment':
      return '未检测到摄影背景，相关资源可能缺失或损坏。请先校验游戏资源完整性，补齐缺失文件后重新进入摄影模式，再载入舞台。'
    case 'ambiguous-environment':
      return '检测到多个摄影背景，无法确定当前背景。请退出摄影模式，重新选择背景后再试。'
    case 'motion-read-failed':
    case 'motion-owner-mismatch':
      return '摄影背景交接未完成。请重新进入摄影模式，等待背景和人物显示后再试。详情见 GakuLoader 日志。'
    default:
      return '舞台未能显示，详细原因见 GakuLoader 日志。'
  }
}

function updateSceneLight(snapshot) {
  const light = document.getElementById('stage-scene-light')
  const connected = snapshot?.outsidePhotography === false
  const message = connected ? '已正常连接' : '支持摄影模式。请进入摄影场景，等待人物和背景显示。'
  if (light.title === message) return
  light.dataset.connected = String(connected)
  light.textContent = connected ? '场景已连接' : '场景未连接'
  light.title = message
  light.setAttribute('aria-label', message)
}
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

function setEndingAutomatic(value){
  playingAuto=value
  const song=stages[S.playing]
  if(song && previews.has(song.id))previews.set(song.id,playingPreview(song))
  if(lastStatus)applyMountStatus(lastStatus)
  renderStages()
}
const stageConsole = createStageConsole({ requestStage, applyMountStatus, changeStage, repairCurrentStage, setEndingAutomatic })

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
  const total=status.missing.length
  const percent=total?Math.min(99, Math.floor(completed*100/total)):null
  renderCacheNotice(message,percent,`已处理 ${completed} / ${total} 项`)
}

const currentRepair = document.getElementById('stage-cache-current')
const cacheConfirm = document.getElementById('cache-confirm')
let failedMount = null

function currentRepairTarget(){
  if(lastStatus?.outsidePhotography || lastStatus?.mountStatus===2 || lastStatus?.externalProfile || lastStatus?.sourceKind===2 && lastStatus.mountStatus===1)return null
  if(failedMount)return failedMount
  if(!activeStageId)return null
  return {id:activeStageId,version:lastStatus.performanceVersion||''}
}
function syncRepairButtons(){
  const locked=busy || !!cacheRepairRun || lastStatus?.mountStatus===2
  currentRepair.disabled=locked || !currentRepairTarget()
  cacheRepair.disabled=locked
}
function confirmCacheDownload(count, bytes){
  const units=['B','KB','MB','GB','TB']
  const n=Math.min(4,Math.max(0,Math.floor(Math.log10(bytes)/3)))
  const size=(Math.ceil(bytes/1000**n*100)/100).toLocaleString('zh-CN')
  document.getElementById('cache-estimate').textContent=`需修补 ${count} 项资源，预计下载 ${size} ${units[n]}。`
  dismissNotice(cacheNotification)
  cacheConfirm.returnValue=''
  return new Promise(resolve=>{
    cacheConfirm.addEventListener('close',()=>resolve(cacheConfirm.returnValue==='download'),{once:true})
    cacheConfirm.showModal()
  })
}

async function runCachePass(method,params={}){
  let status=await requestStage(method,params)
  while(status.working){
    if(status.scope && status.scope!=='library')throw new Error('其他舞台任务正在进行，请稍后重试。')
    if(status.phase==='repair'){
      const done=status.repaired+status.failed.length
      renderCacheNotice(`正在修补游戏资源（${done}/${status.missing.length}）`,Math.floor(done*100/Math.max(1,status.missing.length)))
    }else renderCacheNotice(`正在检查游戏资源（${status.checked}/${status.total}）`,null,'','',false)
    await new Promise(resolve=>window.setTimeout(resolve,400))
    status=await requestStage('stage.cache.status')
  }
  if(status.error)throw new Error(status.error)
  if(status.scope!=='library')throw new Error('检查结果已失效，请重新检查。')
  return status
}
async function checkAndRepairGameCache(){
  showNotice(cacheNotification)
  renderCacheNotice('正在检查所有内置舞台的游戏资源',null,'','',false)
  const plan=await runCachePass('stage.cache.check')
  if(!plan.missing.length){
    renderCacheNotice(`已检查 ${plan.checked} 项，游戏缓存完整，无需下载。`,null,'','',false)
    return
  }
  if(!plan.confirmation || !Number.isSafeInteger(plan.missingBytes) || plan.missingBytes<=0)
    throw new Error('无法确定预计下载量，请检查插件版本。')
  if(!await confirmCacheDownload(plan.missing.length,plan.missingBytes))return
  showNotice(cacheNotification)
  renderCacheNotice('正在复核下载清单',null,'','',false)
  const result=await runCachePass('stage.cache.repair',{confirmation:plan.confirmation})
  renderCacheNotice(`已修补 ${result.repaired} 项，失败 ${result.failed.length} 项。`,null,'','',false)
}
cacheRepair.addEventListener('click',()=>{
  if(busy || cacheRepairRun)return
  cacheRepairRun=checkAndRepairGameCache().catch(error=>{
    showNotice(cacheNotification)
    renderCacheNotice(error.message,null,'','',false)
  }).finally(()=>{cacheRepairRun=null;syncRepairButtons()})
  syncRepairButtons()
})
currentRepair.addEventListener('click',async()=>{
  const target=currentRepairTarget()
  if(!target || busy || cacheRepairRun)return
  cacheLog.textContent=''
  const ok=await changeStage('stage.mountNative',target,undefined,!failedMount && playingAuto)
  if(ok && !lastStatus?.mountOctoRepair?.failed?.length && !lastStatus?.mountOctoRepair?.error){
    showNotice(cacheNotification)
    renderCacheNotice(lastStatus?.performanceError || '已重新检查并载入当前舞台。',null,'','',false)
  }
})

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
function renderResourceVersion(version) {
  const {database, revision} = version ?? {}
  const valid = Number.isSafeInteger(database) && database > 0 && Number.isSafeInteger(revision) && revision > 0
  const title = valid ? `游戏当前使用的 Octo 资源库 ${database}，清单修订号 ${revision}` : '等待读取游戏当前使用的资源清单'
  if (resourceVersion.title === title) return
  resourceVersion.title = title
  resourceDatabase.textContent = valid ? `${database} · ` : ''
  resourceRevision.textContent = valid ? `Rev ${revision}` : '—'
}

function applyMountStatus(snapshot) {
 syncCovers(snapshot.coverUpdates, stages, queueStageRender, snapshot.resourceVersion, snapshot.coverIndex)
 if(snapshot.sourceKind===2||snapshot.externalProfile){
  const id=snapshot.externalProfile?.split('/')[0]||(snapshot.meni?'meni-shuki-rush':snapshot.activeStageId?.split('/')[0])
  snapshot={...snapshot,externalPackageName:packageLabels.get(id)}
 }
  const vocalChanged = snapshot.performanceSinger !== lastStatus?.performanceSinger ||
    snapshot.performanceVersion !== lastStatus?.performanceVersion
  if (!lastStatus) showLoading('initialStatus')
  updateSceneLight(snapshot)
  if(vocalChanged || snapshot.activeStageId!==lastStatus?.activeStageId)resetLiveArt(snapshot.activeStageId)
  lastStatus = snapshot
  renderResourceVersion(snapshot.resourceVersion)
  renderCap(snapshot.frameRate)
  renderAA(snapshot.antialiasing)
  showLoading('runtime', !busy && snapshot.mountStatus === 2 ? '正在切换舞台' : '')
  showLoading('vocal', snapshot.vocalSwitchPending ? '正在切换演出音源' : '')
  const previous = activeStageId
  activeStageId = snapshot.sourceKind === 1 && snapshot.mountStatus === 1 ? snapshot.activeStageId : ''
  if(snapshot.outsidePhotography || (!busy && previous!==activeStageId && (activeStageId || snapshot.mountStatus===0)))failedMount=null
  syncRepairButtons()
  if (locateActive) locateActive.hidden = !activeStageId
  if (muteSceneBgm && snapshot.muteSceneBgm !== undefined) {
    muteSceneBgm.checked = Boolean(snapshot.muteSceneBgm)
  }
  if (muteSceneBgmRow) {
    muteSceneBgmRow.title = '静音摄影场景原有的背景音乐，避免与舞台歌曲同时播放。'
  }
  const card = stages.find(stage => stage.endingChoices?.some(v => v.scene === activeStageId && v.version === snapshot.performanceVersion))
  const choice = card?.endingChoices.find(v => v.version === snapshot.performanceVersion)
  const regular = !choice && stages.find(stage => stage.id === activeStageId)
  const item = choice ? {...card, id: choice.artId, ending: choice}
    : regular?.ending ? {...regular, ending:undefined, version:snapshot.performanceVersion, duration:regular.regularDuration} : regular
  if(item?.examTracks && typeof snapshot.examMusic==='string' && item.examMusic!==snapshot.examMusic){
    item.examMusic=snapshot.examMusic
    queueStageRender()
  }
  updateTopStatus(snapshot, item)
  const versions=choice ? card.endingChoices.filter(v=>v.number===choice.number).map(v=>({id:v.version,label:v.actorName}))
    : performanceVersions[activeStageId] ?? []
  if(choice&&versions.length>1)versions.unshift({id:'',label:'自动匹配'})
  stageConsole.render(snapshot, item, busy, versions, playingAuto)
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
      snapshot = await requestStage('stage.status',{coverIndex:needCoverIndex()})
      if (snapshot.coverIndex) syncCovers(null, stages, queueStageRender, snapshot.resourceVersion, snapshot.coverIndex)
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

export async function changeStage(method, params = {}, beforeMount, autoEnding=false) {
  if (busy) return false
  const unloading = method === 'stage.unmount'
  if (!unloading && lastStatus?.outsidePhotography) return false
  const showCacheNotice = method === 'stage.mountNative'
  busy = true
  failedMount=null
  let retryTarget=showCacheNotice?{id:params.id,version:params.version||''}:null
  syncRepairButtons()
  mountingNative = showCacheNotice
  ++generation
  pendingStageId = params.id ?? (unloading ? activeStageId : '')
  const item = stages.find(stage => stage.endingChoices?.some(v=>v.scene===pendingStageId && v.version===params.version)) ?? stages.find(stage => stage.id === pendingStageId)
  let targetEnding=item?.endingChoices?.find(v=>v.scene===params.id&&v.version===params.version)
  const previous=targetEnding && item.endingChoices.find(v=>v.scene===activeStageId&&v.version===lastStatus?.performanceVersion)
  const lastBound=lastStatus?.presetCast?.[0]
  const prior=previous&&previous.number===targetEnding.number ? lastStatus : null
  const manual=previous ? stageConsole.manualActor() : undefined
  if (method==='stage.mountNative' && item?.examTracks && !params.version)
    params={...params,examMusic:item.examMusic}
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
      await prepareNativeTimeline(params, name)
      showLoading('mount', loadingText)
      await Promise.race([
        new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve))),
        new Promise(resolve => window.setTimeout(resolve, 50)),
      ])
    }
    if (beforeMount) await beforeMount()
    let result = await settledStatus(await requestStage(method, params, method==='stage.external.playPackage'?30000:5000), showCacheNotice)
    if (result.mountStatus===1 && targetEnding) {
      let lateSinger
      // The photography roster may only become readable after the first mount.
      if(autoEnding){
        const matched=matchEndingSinger(item,targetEnding.number,result,manual??(previous?lastBound:undefined))
        if(matched && matched.version!==targetEnding.version){
          if(sharesEndingPerformance(targetEnding,matched)){
            lateSinger=matched
          }else{
            targetEnding=matched
            const rematch={id:matched.scene,version:matched.version}
            retryTarget=rematch
            await prepareNativeTimeline(rematch,name)
            result=await settledStatus(await requestStage(method,rematch),showCacheNotice)
          }
        }
      }
      result=await bindEnding(requestStage,result,targetEnding,prior,manual,lateSinger)
      if(lateSinger)result=await requestStage('stage.performance.set',{target:'vocalVersion',version:lateSinger.version})
      stageConsole.endingBound(targetEnding.version,manual)
      playingAuto=autoEnding
      if(previews.has(item.id))previews.set(item.id,playingAuto?autoKey(targetEnding.number):targetEnding.version)
    }else playingAuto=false
    applyMountStatus(result)
    if (!unloading && result.outsidePhotography && result.mountStatus === 0) {
      dismissNotice(cacheNotification)
      return false
    }
    if (result.mountStatus !== (unloading ? 0 : 1)) {
      throw new Error(unloading ? '卸载未完成，详细原因见 GakuLoader 日志。'
        : mountFailureMessage(result.photographyBlockReason))
    }
    if (showCacheNotice && mountNoticePhase) {
      const status = result.mountOctoRepair
      if (status?.error || status?.failed.length) {
        const summary = status.error || `舞台已接入，另有 ${status.failed.length} 项缓存补齐失败。`
        renderCacheNotice(summary, null, '', status.failed.join('\n'), false)
      } else {
        dismissNotice(cacheNotification)
      }
    }
    showStagePage(unloading ? 'library' : 'console')
    return true
  } catch (error) {
    if (showCacheNotice) {
      failedMount=retryTarget
      showNotice(cacheNotification)
      renderCacheNotice(error.message, null, '', cacheLog.textContent, false)
    } else {
      libraryFeedback(error.message)
    }
    return false
  } finally {
    busy = false
    mountingNative = false
    syncRepairButtons()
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
  requestStage('stage.status',{coverKeys:lastStatus?.mountStatus===2 ? [] : pageCovers(),coverIndex:needCoverIndex()}).then(snapshot => {
    if (epoch === generation && !busy) applyMountStatus(snapshot)
  }).catch(() => {
    if (epoch !== generation || busy) return
    updateSceneLight(null)
    if (lastStatus || firstStatusFailed) return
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
import { liveArt, toggleLiveArt, resetLiveArt, syncCovers, coverSrc, pageCovers, needCoverIndex } from './live-art.js'
import media from './stage-art.json'
import { stageCharacters } from './stage-console.js'

const $=s=>document.querySelector(s), $$=s=>[...document.querySelectorAll(s)]
const S={active:-1, list:false, sort:'默认顺序',avail:'全部状态',view:'library'}
const covers={},versions={},saved=new Set()
try{for(const id of JSON.parse(localStorage.getItem('stage.saved')||'[]'))saved.add(id)}catch{}
const needsDownload=i=>available&&!available.has(stages[i].ending?.scene??stages[i].examScene??stages[i].id)
const esc=t=>String(t??'').replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;')
const btn=(a,t,c='',title='')=>`<button data-do="${a}" class="${c}" ${title?'title="'+esc(title)+'" aria-label="'+esc(title)+'"':''}>${t}</button>`
const ib=(a,k,title,c='')=>btn(a,I(k),'icon '+c,title)
const categoryText=x=>x.external?x.builtin?'内置':'已导入':x.category.replace(/(.+)舞台$/,(_,s)=>['结局','考试'].includes(s)?s+'舞台':s.trim())
const title=x=>x.musicTitle||x.displayName
function endingTitle(song,choice=song.ending){
 return choice?[title(song),'结局 '+choice.number,choice.actorName].join(' · '):title(song)
}
const artist=x=>x.category==='角色个人曲舞台'?x.displayName.split(' #')[0]:categoryText(x)
const fmt=t=>[Math.floor(t/60),Math.floor(t%60)].map(v=>String(v).padStart(2,'0')).join(':')
function coverSinger(i){
 const x=stages[i]
 return (x.versions?.length>1 && versions[i]) || covers[i] || versions[i] || ''
}
function coverSwitch(i){
 const x=stages[i]
 if(x.ending || !x.timelineAssetKey || !x.art?.some(k=>k.endsWith('_live')))return ''
 return btn('toggleArt:'+i,'通用封面','artSwitch','切换封面')
}
const art=(i,kind='live')=>{
 const x=stages[i]
 if(x.examCover && kind==='live')return x.examCover
 if(!x.ending)return liveArt(x,coverSinger(i),kind).key
 const key=x.autoEnding?'':x.ending.actor
 if(x.ending&&kind==='live')return endingCover(x.ending)
 if(!x.art?.includes(kind))return ''
 return x.id+'_'+(key&&x.art.includes(key+'_'+kind)?key+'_':'')+kind
}
function picture(i,k='live'){
 const key=art(i,k)
 if(!key)return `<div class="placeholder p${i%3}">${I(stages[i].external?'layers':'sun',40)}</div>`
 const url=coverSrc(key)
 const demand=key.startsWith('data:')?'':'data-cover-key="'+esc(key)+'"'
 return `<img alt="${esc(endingTitle(stages[i]))}" loading="${url && i<12?'eager':'lazy'}" decoding="async" data-art="${i}" data-kind="${k}" width="${k==='live'?16:1}" height="${k==='live'?9:1}" ${demand} ${url?'src="'+esc(url)+'"':'style="opacity:0"'}>`
}
document.addEventListener('stage-cover-change',()=>{
 if(lastStatus)applyMountStatus(lastStatus)
 renderStages()
})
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
 return `<section class="hero">${coverSwitch(S.active)}
 <div class="heroAmbient" aria-hidden="true">${jacket}</div>
 <div class="visual" aria-hidden="true"><div class="heroGlow">${scene}</div>${scene}</div>
 <div class="heroText"><div class="eyebrow">${I('wave',19)}当前舞台</div>
 <div class="heroTitle"><h1 class="stageTitle">${esc(title(x))}</h1>${detailButton(S.active)}</div>
 <div class="sub">${x.musicTitle?esc(x.ending?x.ending.actorName+' · 结局 '+x.ending.number:artist(x))+'<em></em>':''}${x.external?'外部舞台':x.category==='角色个人曲舞台'?'角色个人曲':x.musicTitle?'内置舞台':categoryText(x)}${day(x)?'<em></em>'+day(x):''}</div>
 <div class="row">${btn('console','进入控制台'+I('arrow',16),'primary')+btn('locate','定位舞台','soft locateStage','定位当前舞台')+btn('unmount','卸载舞台','danger quickUnload','卸载当前舞台')}
 ${transportClock(lastStatus).duration?btn('play','<span class="playIcon"></span><span class="now"></span><span class="separator">/</span>'+fmt(transportClock(lastStatus).duration)+'<b id="shortBar"></b>','mini','播放或暂停'):''}</div></div></section>`
}
function stageAction(i){
 const name=title(stages[i])
 if(mountingNative && pendingStageId===(stages[i].ending?.scene??stages[i].id))
  return '<button class="go mountBusy" disabled aria-busy="true">载入中</button>'
 if(S.active===i)return btn('unmount','卸载舞台','go removeStage','卸载舞台 '+name)
 if(!available)return btn('retry',availabilityError?'重试':'读取中','go')
 if(download?.id===stages[i].id)return btn('wait',download.total?download.done+'/'+download.total:'准备中','go')
 if(needsDownload(i))return btn('download:'+i,'下载','go','下载舞台 '+name)
 return btn('mount:'+i,'载入舞台','go','载入舞台 '+name)
}
function performanceMode(i){
 const x=stages[i]
 if(!x.musicTitle&&!x.endingChoices)return ''
 if(!x.endingChoices)return '<span class="liveMode fixedMode">常规 Live</span>'
 const numbers=[...new Set(x.endingChoices.map(v=>v.number))].sort()
 return '<span class="liveMode">'+
  select('mode:'+i,'演出版本',[['','常规 Live'],...numbers.map(n=>[n,'结局 '+n])],x.ending?.number??'',true)+'</span>'
}
function cards(){
 const result=stages.map((x,i)=>i).filter(i=>{
  const x=stages[i]
  return inCategory(x,category)&&(!S.saved||saved.has(stages[i].id))&&
  (!S.query||[title(x),x.displayName,x.association,x.id,x.musicId,artist(x),x.endingChoices?.map(v=>v.label+' 结局 '+v.number+' '+place(v)).join(' ')].join(' ').toLowerCase().includes(S.query.trim().toLowerCase()))&&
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
  const selectable=x.examTracks||x.ending||x.versions?.length>1||x.coverOptions
  const pick=selectable?'<div class="pick">'+I(x.coverOptions?'layers':'mic',15)+(voice(i,true)||options(i,true))+'</div>':x.musicTitle?'<div class="pick">'+I('mic',15)+'<span class="fixedSource">原版音源'+(x.slots?' · '+esc(String(x.slots))+'人':'')+'</span></div>':''
  const save=ib('save:'+i,'heart',saved.has(stages[i].id)?'取消收藏':'收藏 '+title(x),'save '+(saved.has(stages[i].id)?'liked':''))
  const action=x.referenceOnly?'':stageAction(i)
  const label='<span class="cardName"><strong title="'+esc(endingTitle(x))+'">'+esc(title(x))+'</strong>'+detailButton(i,'cardDetail')+'</span>'
  const asset='<code class="asset">'+esc(x.ending?.timeline??x.id)+'</code>'
  const jacket=art(i,'jacket')?picture(i,'jacket'):''
  if(S.list){
   const leading=active?btn('console:'+i,I('wave',17),'rowLive','已接入 · 打开控制台'):'<span class="rowIndex">'+String(index+1).padStart(2,'0')+'</span>'
   const cover=btn('detail:'+i,jacket||picture(i),'rowCover','查看 '+title(x)+' 的详情')
   return `<article class="songRow ${active?'active':''}" id="card${i}">
    ${art(i)?'<div class="rowArt">'+picture(i)+'</div>':''}
    ${leading}${cover}
    <div class="caption"><div class="cardCopy">${label}${meta(x)}${asset}</div>${performanceMode(i)}</div>
    ${pick}
    <time>${x.duration?fmt(x.duration):'—'}</time>
    ${save}${action||'<span class="pendingStage">待核对</span>'}
   </article>`
  }
  return `<article class="${active?'active':''}" id="card${i}">
   <div class="tile">
   <span class="pic">${picture(i)}${coverSwitch(i)}${x.duration?'<time class="liveDuration">'+fmt(x.duration)+'</time>':''}${active?btn('console:'+i,I('wave',14)+'已接入'+I('right',12),'badge activeLink','打开控制台'):x.referenceOnly?'<span class="badge">待核对</span>':need?'<span class="badge">需下载</span>':''}</span>
   <span class="caption">${jacket?'<span class="cardJacket">'+jacket+'</span>':''}<span class="cardCopy">${label}${meta(x)}${asset}</span>${performanceMode(i)}</span></div>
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
 if(x.examTracks){
  return select('examMusic:'+i,'考试配乐',x.examTracks,x.examMusic,compact)
 }
 if(x.ending){
  const actors=x.endingChoices.filter(v=>v.number===x.ending.number)
  if(actors.length===1)return '<span class="fixedSource">'+esc(x.ending.actorName)+'</span>'
  const choices=actors.map(v=>[v.version,v.actorName])
  choices.unshift([autoKey(x.ending.number),'自动匹配'])
  return select('ending:'+i,'演出音源',choices,x.autoEnding?autoKey(x.ending.number):x.ending.version,compact)
 }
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
async function downloadBackground(button,i){
 const image=button.closest('.stageArt').querySelector('img[data-kind="live"]')
 if(!image?.complete||!image.naturalWidth||button.disabled)return
 const src=image.getAttribute('src')
 if(!/^\.\/covers\/[^/\\?#]+\.(webp|png)$/i.test(src))return
 const name=endingTitle(stages[i]).replace(/[<>:"/\\|?*\x00-\x1f]/g,'_').trim().slice(0,80)
 button.disabled=true
 try{
  // The packed 2:1 textures are displayed at 16:9 by .stageArt.
  const canvas=document.createElement('canvas')
  canvas.width=image.naturalWidth
  canvas.height=Math.round(canvas.width*9/16)
  const ctx=canvas.getContext('2d')
  ctx.imageSmoothingQuality='high'
  ctx.drawImage(image,0,0,canvas.width,canvas.height)
  const png=await new Promise(resolve=>canvas.toBlob(resolve,'image/png'))
  if(!png)throw Error()
  const link=document.createElement('a')
  link.href=URL.createObjectURL(png)
  link.download=(name?name+' - ':'')+'背景图-'+src.slice('./covers/'.length).replace(/\.\w+$/,'.png')
  document.body.append(link)
  try{link.click()}finally{link.remove();setTimeout(()=>URL.revokeObjectURL(link.href),30000)}
  button.title='下载背景图'
 }catch{
  button.title='背景图生成失败，请重试'
  button.textContent='!'
 }finally{button.disabled=false}
}
function details(i){
 const x=stages[i],active=S.active===i
 const fact=(icon,key,value)=>`<div><dt>${I(icon,14)}${key}</dt><dd>${value}</dd></div>`
 const facts=[
  x.duration&&fact('clock','时长',fmt(x.duration)),
  x.ending&&fact('layers','演出场地',place(x.ending)),
  x.ending&&fact('camera','结局机位',x.ending.number==='01'?'原版自动切镜':'6 个可选机位'),
  x.slots&&fact('person','站位',x.slots+' 位'),
  x.sizeBytes&&fact('box','舞台包',(x.sizeBytes/1048576).toFixed(1)+' MB'),
  x.dependencyCount!=null&&fact('layers','依赖',x.dependencyCount+' 项')
 ].filter(Boolean)
 const status=active?'已接入':x.referenceOnly?'待核对':needsDownload(i)?'需下载':'已就绪'
 const footer=active?(S.view==='library'?btn('locate','定位舞台','soft')+btn('unmount','卸载舞台','danger','卸载并还原背景')+btn('console','进入控制台','primary'):'')
  :x.referenceOnly?'':btn('close','取消','soft')+(needsDownload(i)?btn('download:'+i,I('download')+'下载舞台','primary'):btn('mount:'+i,'载入舞台'+I('arrow',16),'primary'))
 dialog.dataset.stage=i
 modal('舞台详情',`<div class="preview stageArt">${picture(i)}${coverSwitch(i)}
  <span class="stageState">${I(active?'wave':needsDownload(i)?'download':'layers',15)}${status}</span>
  ${art(i)?ib('backgroundDownload:'+i,'download','下载背景图','starStage backgroundDownload'):''}
  ${ib('save:'+i,'heart',saved.has(x.id)?'取消收藏':'收藏','starStage '+(saved.has(x.id)?'liked':''))}
 </div>
 <div class="row detailName">${art(i,'jacket')?'<div class="jacket">'+picture(i,'jacket')+'</div>':''}
 <div class="break"><h3>${esc(title(x))}</h3><p>${esc(x.ending?['结局 '+x.ending.number,x.autoEnding?'自动匹配':x.ending.actorName,place(x.ending)].join(' · '):x.category==='考试舞台'?x.association:x.musicTitle?x.displayName:categoryText(x))}</p></div></div>
 ${facts.length?'<dl class="stageFacts">'+facts.join('')+'</dl>':''}
  ${x.endingChoices?performanceMode(i):''}${options(i)}
 ${x.referenceOnly?'<p>结局版本待核对，暂时无法接入。</p>':''}
  <div class="assetId"><span>资产 ID</span><code>${esc(x.ending?.timeline??x.id)}</code>${ib('copyAsset','copy','复制资产 ID')}</div>`,footer)
 dialog.classList.add('stageDetails')
 const preview=dialog.querySelector('.stageArt img[data-kind="live"]')
 const downloadButton=dialog.querySelector('.backgroundDownload')
 if(preview&&downloadButton){
  const update=()=>{downloadButton.hidden=!preview.complete||!preview.naturalWidth}
  preview.addEventListener('load',update)
  preview.addEventListener('error',update)
  update()
 }
 syncStageArt(i)
}
function detailButton(i,kind='detailCue'){
 return btn('detail:'+i,'详情',kind,title(stages[i])+' · 查看舞台详情')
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
  if(previous===value && node.id!=='capture-notice')return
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
 if(S.playing<0)return
 const id='#card'+S.playing
 if(S.active!==S.playing){
  const song=stages[S.playing]
  previews.set(song.id,playingPreview(song))
  renderStages()
 }
 if(dialog.open)dialog.close()
 if(!$(id)){
  reset()
  previews.set(stages[S.playing].id,playingPreview(stages[S.playing]))
  renderStages()
 }
 const card=$(id)
 if(!card)return
 const box=card.getBoundingClientRect(),inset=pinTop+shelf.offsetHeight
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
 if(x.ending)return options(i,true)
 const choices=x.versions.map(v=>{
  const label=v.id?v.label:'自动匹配'
  return [v.id,S.list?label:v.id?label.replace(/\s*演唱$/,''):'自动匹配']
 })
 return x.versions.length>1?select('voice:'+i,'演出音源',choices,x.version,true):''
}
let heroKey=''
const keyForHero=()=>[lastStatus?.performanceVersion,lastStatus?.mountStatus,lastStatus?.activeStageId,lastStatus?.externalPackageName,transportClock(lastStatus).duration,lastStatus?.mountStatus===1?'':stageNotice()].join('/')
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
 const playingVersion=lastStatus?.performanceVersion??''
 S.playing=stages.findIndex(x=>x.endingChoices?.some(v=>v.scene===activeStageId&&v.version===playingVersion))
 if(S.playing<0)S.playing=stages.findIndex(x=>x.id===activeStageId)
 S.active=S.playing
 S.query=search.value
 stages.forEach((x,i)=>{
  x.versions=performanceVersions[x.id]||[]
  x.autoEnding=false
  x.ending=i===S.playing?x.endingChoices?.find(v=>v.version===playingVersion):undefined
  x.version=(i===S.playing?playingVersion:selectedVersions.get(x.id))??x.versions[0]?.id??''
  x.duration=x.ending?.duration??x.regularDuration
  versions[i]=vocalCoverCharacter(x.version,i===S.playing?lastStatus.performanceSinger:'')
 })
 // Render the actual transport independently of the version being browsed.
 heroKey=keyForHero()
 $('#hero').innerHTML=hero()
 stages.forEach((x,i)=>{
  if(!x.endingChoices)return
  const regular=(i===S.playing&&!x.ending?playingVersion:selectedVersions.get(x.id))??x.versions[0]?.id??''
  const singer=x.ending?.actor||vocalCoverCharacter(regular,i===S.playing?lastStatus.performanceSinger:'')||covers[i]
  const preview=previews.get(x.id)??(category===endingCategory?autoKey('01'):'')
  const number=preview.startsWith('auto-')?preview.slice(5):''
  x.autoEnding=!!number&&hasSingers(x,number)
  x.ending=number?(matchEndingSinger(x,number,lastStatus)??findEnding(x,number,singer)):
   x.endingChoices.find(v=>v.version===preview)
  x.version=x.ending?.version??regular
  x.duration=x.ending?.duration??x.regularDuration
  versions[i]=x.ending?.actor||vocalCoverCharacter(regular,i===S.playing&&activeStageId===x.id?lastStatus.performanceSinger:'')
  if(i===S.playing&&x.version!==playingVersion)S.active=-1
 })
 if(dialog.open && dialog.classList.contains('stageDetails')){
  const i=Number(dialog.dataset.stage)
  const field=dialog.querySelector('select[data-key]')?.closest('.field')
  if(field && linkedVocal(stages[i]) && field.querySelector('select').dataset.key==='cover:'+i)
   field.outerHTML=options(i)
  syncStageArt(i)
 }
 cards()
 stages.forEach((_,i)=>syncCoverButtons(i))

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
  const clock=transportClock(lastStatus)
  mini.querySelector('.now').textContent=fmt(clock.time)
  $('#shortBar').style.width=Math.min(100,100*clock.time/clock.duration)+'%'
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
const capButton=$('#cap-toggle')
const capTray=$('#cap-tray')
const capStatus=$('#cap-status')
const capOptions=[...capTray.querySelectorAll('[data-cap]')]
const capLabel=mode=>capOptions.find(option=>option.dataset.cap===mode)?.textContent ?? '未知'
let capSaving=false, capError=''
let swingNoticeKey='', swingNotifiedRun=''
function renderSwingOwner(rt,runId){
 const conflict=rt?.route==='conflict'
 const coordinated=rt?.route==='legacy'||rt?.route==='policy'
 const label=conflict?'物理协调失败':rt?.mismatch?'物理设置未完全生效':rt?.route==='stage'?'Stage 独立运行':
  coordinated?'Stage 设置优先':'仅影响舞台演员'
 $('#swing-owner').textContent=label
 const normal=rt?.service&&rt.localify&&(rt.fix===1||coordinated)
 const run=runId||'legacy'
 const key=conflict?'conflict':rt?.mismatch?'mismatch':normal?'normal-'+run:''
 if(key===swingNoticeKey)return
 swingNoticeKey=key
 const notice=$('#swing-notice')
 if(key==='normal-'+run){
  let seen=swingNotifiedRun===run
  if(!seen){
   try{
    const storage=runId?localStorage:sessionStorage
    seen=storage.getItem('stage.swingNotifiedRun')===run
    if(!seen)storage.setItem('stage.swingNotifiedRun',run)
   }catch{} // Keep page-level deduplication when storage is unavailable.
  }
  swingNotifiedRun=run
  if(seen){
   notice.hidden=true
   notice.textContent=''
   return
  }
 }
 notice.hidden=!key
 notice.textContent=!key?'':conflict?'无法取得舞台物理控制权，已避免重复计算。请检查 Loader 和物理插件版本。':
  rt.mismatch?'舞台物理未完全按 Stage 设置运行。请检查物理服务、频率和插值状态。':
  (rt.fix===1?'检测到 Localify 已开启摆动物理修正。':'检测到 Localify 物理服务。')+
  '舞台角色优先使用 Stage 设置，退出后恢复原控制。'
}
function renderCap(state){
 const sharp=$('#fsr-sharp')
 sharp.disabled=capSaving||!state?.fsr
 if(document.activeElement!==sharp)sharp.value=state?.fsrSharp??30
 $('#fsr-value').textContent=sharp.value+'%'
 const scaleStatus=({off:'跟随游戏',waiting:'等待舞台',offline:'离线期间暂停',unsupported:'URP 接口不可用或写入失败',readback:'URP 参数已读回',conflict:'游戏已改写，关闭后可重试',restore:'恢复失败，正在重试'})[state?.fsrStatus]??''

 $('#ssaa-status').textContent=state?.ssaa?scaleStatus:'关闭'
 $('#fsr-status').textContent=state?.ssaa?'关闭':scaleStatus
 const mode=state?.mode ?? 'game'
 const rt=lastStatus?.swingRuntime, wind=lastStatus?.actorRuntime?.wind
 renderSwingOwner(rt,lastStatus?.gameRunId)
 const physical=state?.physics??2
 const frequency=physical===1?state.hz:60
 const sampling=physical!==2&&rt?.service&&rt.ready&&rt.bound&&rt.responding&&lastStatus.playing&&rt.rate>0
 $('#swing-target').textContent=physical===2?'原生':physical===3?'≤60 Hz':frequency+' Hz'
 $('#swing-actual').textContent=sampling?rt.rate+' Hz':physical!==2&&rt?.bound&&lastStatus.playing?'等待采样':'—'
 $('#swing-interval').textContent=sampling?(1000/rt.rate).toFixed(2)+' ms':'—'
 $('#cap-effective').textContent=state?.fallback?'等待物理响应 · 暂限 60 FPS':
  state?.overridden&&mode!=='game'?'舞台限帧 · '+mode+' FPS':'FPS'
 $('#swing-power').textContent=wind?'波动力 '+Number(wind.lastSample?.[6]??0).toFixed(2):''
 $('#swing-fixed').hidden=physical!==1
 $('#swing-gain').hidden=state?.wind!==2
 for(const el of capTray.querySelectorAll('[data-setting]')){
  const selected=el.dataset.setting==='physics'?physical:(state?.[el.dataset.setting]??0)
  el.setAttribute('aria-pressed',String(Number(el.dataset.value)===selected))
  el.disabled=capSaving||(["fsr","ssaa"].includes(el.dataset.setting)&&state?.[el.dataset.setting]==null)
 }
 for(const key of ['warm','interpolate']){
  const el=$('#swing-'+key)
  const enabled=physical!==2&&(key!=='warm'||physical===1)
  el.disabled=!enabled||capSaving
  el.checked=enabled&&(state?.[key]??true)
 }
 for(const key of ['percent','hz']){
  const el=$('#swing-'+key)
  if(document.activeElement!==el)el.value=state?.[key]??(key==='hz'?60:100)
 }
 $('#swing-percent-value').textContent=$('#swing-percent').value+'%'
 $('#cap-value').textContent=mode==='game'?capLabel(mode):mode+' 帧'
 for(const option of capOptions){
  option.setAttribute('aria-pressed',String(option.dataset.cap===mode))
  option.disabled=capSaving||!state
 }
 capStatus.textContent=capError || (!state?'等待插件连接':
  physical===3&&rt?.mismatch?'物理服务未完整支持上限模式，请检查版本及插值状态。':
  physical!==2&&rt?.bound&&rt.ready&&rt.responding&&state.interpolate&&rt.smooth===false?'姿态插值暂不可用':'')
 capStatus.hidden=!capStatus.textContent
}
function positionSettingsTray(tray){
 if(tray.hidden)return
 tray.style.translate='none'
 const r=tray.getBoundingClientRect()
 const x=Math.max(8-r.left,Math.min(0,innerWidth-8-r.right))
 tray.style.translate=Math.round(x)+'px '+Math.max(0,Math.ceil(8-r.top))+'px'
}
// Keep help outside the scrolling tray so it cannot clip at either edge.
let shownHelp=null
function hideSettingHelp(){
 if(!shownHelp)return
 shownHelp.tip.hidden=true
 shownHelp=null
}
for(const button of document.querySelectorAll('.resourceActions .resourceHelp')){
 const tip=document.getElementById(button.getAttribute('aria-describedby'))
 tip.className='settingTip'
 tip.hidden=true
 document.body.append(tip)
 function show(){
  hideSettingHelp()
  shownHelp={button,tip}
  tip.hidden=false
  const r=button.getBoundingClientRect()
  const left=Math.max(8,Math.min(innerWidth-tip.offsetWidth-8,r.right-tip.offsetWidth))
  const above=r.top-tip.offsetHeight-6
  tip.style.left=left+'px'
  tip.style.top=Math.max(8,above>=8?above:Math.min(r.bottom+6,innerHeight-tip.offsetHeight-8))+'px'
 }
 function hide(){if(shownHelp?.button===button)hideSettingHelp()}
 button.onmouseenter=button.onfocus=show
 button.onmouseleave=()=>{if(document.activeElement!==button)hide()}
 button.onblur=hide
 button.onclick=show
}
window.addEventListener('scroll',hideSettingHelp,true)
window.addEventListener('resize',()=>{
 hideSettingHelp()
 for(const tray of [capTray,aaTray,resourceTray])positionSettingsTray(tray)
})
function toggleCap(open){
 if(open){
  toggleAA(false)
  toggleResources(false)
  toggleFilters(false)
  capError=''
  renderCap(lastStatus?.frameRate)
 }
 if(!open&&shownHelp&&capTray.contains(shownHelp.button))hideSettingHelp()
 capTray.hidden=!open
 if(open)positionSettingsTray(capTray)
 capButton.setAttribute('aria-expanded',String(open))
}
capButton.onclick=()=>toggleCap(capTray.hidden)
capButton.parentElement.addEventListener('keydown',e=>{
 if(e.target.closest('input,[data-setting]'))return
 if(!['ArrowUp','ArrowDown','Home','End'].includes(e.key))return
 e.preventDefault()
 if(capTray.hidden)toggleCap(true)
 const current=capOptions.indexOf(e.target)
 const index=e.key==='Home'?0:e.key==='End'?capOptions.length-1:
  current<0?capOptions.findIndex(o=>o.getAttribute('aria-pressed')==='true'):
  (current+(e.key==='ArrowUp'?-1:1)+capOptions.length)%capOptions.length
 capOptions[index]?.focus({preventScroll:true})
})
async function saveSwing(patch){
 if(capSaving)return
 capSaving=true;capError=''
 try{
  const result=await requestStage('stage.frameRate',{mode:lastStatus?.frameRate?.mode??'game',...patch})
  if(!result?.frameRate)throw Error('帧率与画质设置未保存')
  applyMountStatus(result)
 }catch(e){capError=e.message}
 finally{capSaving=false;renderCap(lastStatus?.frameRate)}
}
for(const key of ['warm','interpolate','percent','hz']){
 const el=$('#swing-'+key)
 el.onchange=()=>{
  const value=el.type==='checkbox'?el.checked:Math.min(+el.max,Math.max(+el.min,Math.round(+el.value)))
  el.blur()
  saveSwing({[key]:value})
 }
}
$('#fsr-sharp').oninput=e=>$('#fsr-value').textContent=e.target.value+'%'
$('#fsr-sharp').onchange=e=>saveSwing({fsrSharp:Number(e.target.value)})
$('#swing-percent').oninput=e=>$('#swing-percent-value').textContent=e.target.value+'%'
capTray.onclick=async e=>{
 const setting=e.target.closest('[data-setting]')
 if(setting)return saveSwing({[setting.dataset.setting]:Number(setting.dataset.value)})
 const option=e.target.closest('[data-cap]')
 if(!option||capSaving||option.disabled)return
 if(option.getAttribute('aria-pressed')==='true'){
  capError=''
  renderCap(lastStatus?.frameRate)
  return
 }
 capError=''
 capSaving=true
 renderCap(lastStatus?.frameRate)
 try{
  const snapshot=await requestStage('stage.frameRate',{mode:option.dataset.cap})
  if(!snapshot?.frameRate)throw new Error('当前插件不支持最大帧率设置。')
  applyMountStatus(snapshot)
 }catch(error){
  capError=error.message
 }finally{
  capSaving=false
  renderCap(lastStatus?.frameRate)
  if(!capTray.hidden && document.activeElement===document.body)option.focus({preventScroll:true})
 }
}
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
 if(open)toggleCap(false)
 if(open){
  toggleResources(false)
  toggleFilters(false)
  aaError=''
  renderAA(lastStatus?.antialiasing)
 }
 if(!open&&shownHelp&&aaTray.contains(shownHelp.button))hideSettingHelp()
 aaTray.hidden=!open
 if(open)positionSettingsTray(aaTray)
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
 if(open){toggleFilters(false);toggleAA(false);toggleCap(false)}
 if(!open&&shownHelp&&resourceTray.contains(shownHelp.button))hideSettingHelp()
 resourceTray.hidden=!open
 if(open)positionSettingsTray(resourceTray)
 resourceButton.setAttribute('aria-expanded',String(open))
}
resourceButton.onclick=()=>toggleResources(resourceTray.hidden)
resourceTray.onclick=e=>{
 if(!e.target.closest('button:not(.resourceHelp)'))return
 toggleResources(false)
 resourceButton.focus({preventScroll:true})
}
function toggleFilters(open){
 if(open){toggleResources(false);toggleAA(false);toggleCap(false)}
 filterTray.hidden=!open
 filterButton.setAttribute('aria-expanded',String(open))
 syncFilters()
}
function dismissFilters(e){
 if(shownHelp&&!shownHelp.button.contains(e.target))hideSettingHelp()
 if(!capTray.hidden&&!capTray.contains(e.target)&&!capButton.contains(e.target))toggleCap(false)
 if(!aaTray.hidden&&!aaTray.contains(e.target)&&!aaButton.contains(e.target))toggleAA(false)
 if(!resourceTray.hidden&&!resourceTray.contains(e.target)&&!resourceButton.contains(e.target))toggleResources(false)
 if(!filterTray.hidden&&!filterTray.contains(e.target)&&!filterButton.contains(e.target))toggleFilters(false)
}
document.addEventListener('pointerdown',dismissFilters,true)
document.addEventListener('focusin',dismissFilters)
document.addEventListener('keydown',e=>{
 if(e.key==='Escape'&&shownHelp){hideSettingHelp();return}
 if(e.key==='Escape'&&!capTray.hidden){toggleCap(false);capButton.focus({preventScroll:true})}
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
function reset(){changeCategory('ALL');search.value='';Object.assign(S,{saved:false,sort:'默认顺序',avail:'全部状态'})}
for(const [page,icon] of [['library','layers'],['console','sliders'],['photo','camera']]){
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
 case 'toggleArt':
  toggleLiveArt(x.id,coverSinger(i))
  syncStageArt(i)
  if(i===S.playing)applyMountStatus(lastStatus)
  return
 case 'detail':
  if(b.closest('#hero') && S.playing===i && S.active!==i){
   previews.set(x.id,playingPreview(x))
   renderStages()
  }
  details(i);return
 case 'backgroundDownload':downloadBackground(b,i);return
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
  if(needsDownload(i)){if(!download)downloadStage(stages.find(s=>s.id===x.ending?.scene)??x)}
  else changeStage('stage.mountNative',{id:x.ending?.scene??x.id,version:x.version},undefined,x.autoEnding)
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
function syncCoverButtons(i){
 const state=liveArt(stages[i],coverSinger(i))
 for(const b of $$('[data-do="toggleArt:'+i+'"]')){
  b.hidden=!state.alternate
  b.textContent=b.title=b.ariaLabel=state.common?'歌手封面':'通用封面'
 }
}
function syncStageArt(i){
 syncCoverButtons(i)
 for(const img of $$('img[data-art="'+i+'"]')){
  if(i!==S.active && img.closest('#hero'))continue
  const key=art(i,img.dataset.kind)
  if(!key.startsWith('data:'))img.dataset.coverKey=key
  const url=coverSrc(key)
  if(img.getAttribute('src')!==url){
   const downloadButton=img.closest('.stageArt')?.querySelector('.backgroundDownload')
   if(downloadButton)downloadButton.hidden=true
   img.style.opacity=url?'':'0'
   if(url)img.src=url
   else img.removeAttribute('src')
  }
  img.alt=endingTitle(stages[i])
 }
 syncVocalSelectors(i)
}
document.addEventListener('change',e=>{
 const el=e.target
 if(!el.dataset.key)return
 const [k,id]=el.dataset.key.split(':'),i=Number(id),x=stages[i]
 if(k==='examMusic'){
  if(!busy && x.examTracks.some(([v])=>v===el.value)){
   if(i===S.active){
    requestStage('stage.performance.set',{target:'examMusic',version:el.value})
     .then(applyMountStatus).catch(error=>{libraryFeedback(error.message);renderStages()})
   }else x.examMusic=el.value
  }
  renderStages()
  return
 }
 if(k==='mode'||k==='ending'){
  if(busy){renderStages();return}
  const actor=x.ending?.actor||versions[i]||covers[i]
  const number=k==='mode'?el.value:x.ending.number
  const automatic=k==='ending'?el.value===autoKey(number):
   (x.ending?x.autoEnding:!vocalCoverCharacter(selectedVersions.get(x.id)))
  const autoEnding=!!number&&automatic&&hasSingers(x,number)
  const v=autoEnding?(matchEndingSinger(x,number,lastStatus)??findEnding(x,number,actor)):
   k==='mode'?findEnding(x,number,actor):x.endingChoices.find(v=>v.version===el.value)
  if(!v&&el.value)return
  previews.set(x.id,autoEnding?autoKey(number):v?.version??'')
  const detail=dialog.open
  if(detail)dialog.close()
  if(i===S.active&&v?.version===lastStatus?.performanceVersion){
   setEndingAutomatic(autoEnding)
   if(detail)details(i)
  }else if(i===S.active&&sharesEndingPerformance(x.endingChoices.find(e=>e.version===lastStatus?.performanceVersion),v)){
   stageConsole.switchEndingSinger(v.version,autoEnding)
  }else if(i===S.active){
   void changeStage('stage.mountNative',{id:v?.scene??x.id,version:v?.version??selectedVersions.get(x.id)??''},undefined,autoEnding)
  }else{
   renderStages()
   if(detail)details(i)
  }
  return
 }
 if(k==='cover'){
  resetLiveArt(x.id)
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
  resetLiveArt(x.id)
  selectedVersions.set(x.id,el.value)
  x.version=el.value
  versions[i]=vocalCoverCharacter(el.value)
 }else return
 syncStageArt(i)
})


const stagePageKey = 'gakustage.activePage'

// Share the actual controls, drag state and clock across both pages.
const transportNode = document.getElementById('stage-transport')
const transportHome = transportNode.parentElement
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
  const player = page === 'photo' ? document.getElementById('photo-player') : transportHome
  if (transportNode.parentElement !== player) player.append(transportNode)
  S.view=page
  if(page!=='library')leaveEndings()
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
updateSceneLight(null)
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
    else leaveEndings()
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
  changeCategory(button.dataset.category)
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
  stages=songCatalog(data,media).map(x=>({...x,coverOptions:x.coverOptions?.length>1?x.coverOptions:null}))
  const navLibBadge = document.getElementById('nav-lib-badge')
  if (navLibBadge) navLibBadge.textContent = String(stages.filter(item=>inCategory(item,'ALL')).length)
  if (lastStatus) applyMountStatus(lastStatus)
  for (const [id, name] of Object.entries({
    'cnt-all': 'ALL',
    'cnt-all-live': '全员 Live 舞台',
    'cnt-solo': '角色个人曲舞台',
    'cnt-unit': '组合曲舞台',
    'cnt-standalone': '考试舞台',
    'cnt-ending': '结局舞台',
  })) {
    document.getElementById(id).textContent = String(stages.filter(item => inCategory(item,name)).length)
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

import { offerRelease } from './upgrade.js'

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
for (const link of [versionLink, document.getElementById('stage-repository')]) {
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
    const release = await res.json()
    const tag = release.tag_name
    if (!releasePattern.test(tag)) throw new Error('invalid release')
    const newer = isNewerVersion(tag, current)
    checkButton.hidden = newer
    updateLink.hidden = !newer
    checkButton.textContent = '检查更新'
    if (newer) {
      updateLink.href = 'https://github.com/54yq/GakuStage/releases/tag/' + tag
      const nextVersion = 'v' + tag.replace(/^v/i, '')
      const hint = '当前版本 ' + versionLink.textContent + '\n新版本 ' + nextVersion + '\n点击选择更新方式'
      updateLink.dataset.hint = hint
      updateLink.setAttribute('aria-label', '有新版本，' + hint)
      offerRelease(release,versionLink.textContent,requestStage)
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
