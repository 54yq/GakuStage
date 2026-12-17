import './stage-photo.css'
import { initMovie } from './stage-movie.js'

export function initPhoto(request) {
  const el = id => document.getElementById(id)
  const panel = el('stage-photo')
  const notify = text => {
    const notice=el('capture-notice')
    notice.hidden=false
    notice.textContent=text
  }
  const savedNotice=(kind,path)=>{
    const slash=Math.max(path.lastIndexOf('/'),path.lastIndexOf('\\'))
    notify(kind+'已保存 · '+(slash<0?path:path.slice(0,slash+1)))
  }
  const movie = initMovie(request,path=>savedNotice('录像',path))
  let choosing=false
  async function directory(video,op){
    if(choosing)return
    choosing=true
    try{
      const send=operation=>request('stage.captureDirectory',{movie:video,op:operation})
      let data=await send(op)
      while(data.pending){
        await new Promise(done=>setTimeout(done,250))
        data=await send('poll')
      }
      if(data.directory)notify((video?'录像':'照片')+'保存目录 · '+data.directory)
    }catch(e){notify(e.message)}
    finally{choosing=false}
  }
  el('movie-open').onclick=()=>directory(true,'open')
  el('movie-choose').onclick=()=>directory(true,'choose')
  el('photo-choose').onclick=()=>directory(false,'choose')
  const [game, clean, preview, save, folder, status, frame, hint, note] =
    ['game','clean','preview','save','folder','status','frame','hint','note'].map(id => el('photo-' + id))
  const api = (op, params) => request('stage.photo', { op, ...params })
  let source = false, current = 0, busy = false, hasPreview = false, generation = 0, stage
  const release = id => { if (id) void api('release', { id }).catch(() => {}) }
  const copy = el('photo-copy')
  copy.onclick = async () => {
    if (busy || !hasPreview || !current) return
    const version = generation
    pending(true)
    status.textContent = '正在复制原图…'
    try {
      const result = await api('copy', { id: current })
      if (!result.copied) throw new Error('当前插件不支持复制图片，请重启游戏加载新版。')
      if (version === generation) status.textContent = '原图已复制，可按 Ctrl+V 粘贴'
    } catch (err) {
      if (version === generation) status.textContent = err.message
    } finally {
      if (version === generation) pending(false)
    }
  }
  function pending(value) {
    copy.disabled = value || !current || !hasPreview
    busy = value
    for (const b of [game, clean, preview, save, el('photo-choose')]) b.disabled = value
    panel.setAttribute('aria-busy', String(value))
  }
  function reset() {
    generation++
    release(current)
    current = 0
    pending(false)
    hasPreview = false
    frame.hidden = true
    hint.hidden = false
    save.textContent = '直接截图 PNG'
    preview.textContent = '取帧预览'
    status.textContent = '原始尺寸 · PNG · 播放中取帧不会自动暂停'
  }
  function select(value) {
    reset()
    source = value
    game.setAttribute('aria-pressed', String(!value))
    clean.setAttribute('aria-pressed', String(value))
    note.textContent = value ? '读取演出相机的独立纹理，保留舞台画面。没有独立纹理的机位不可用。'
      : '直接读取游戏窗口画面，包含已合成的游戏界面。请保持窗口可见。'
  }
  async function take(write) {
    if (busy) return
    const reuse = write && current && hasPreview
    if (!reuse) reset()
    const version = generation
    pending(true)
    status.textContent = reuse ? '正在保存预览原图…' : '正在获取画面…'
    let data
    try {
      data = await (reuse ? api('save', { id: current }) : api('take', { clean: source, save: write }))
      const end = Date.now() + 15000
      while (data.state === 'busy') {
        if (Date.now() > end) throw new Error('处理超时，请检查游戏窗口及保存目录。')
        await new Promise(resolve => setTimeout(resolve, 80))
        data = await api('status', { id: data.id })
      }
      if (version !== generation) return
      if (!reuse) {
        const rgba = new Uint8ClampedArray(data.pw * data.ph * 4)
        let start = 0
        for (let offset = 0; offset < data.size;) {
          const part = await api('chunk', { id: data.id, offset })
          if (version !== generation) return
          if (!part.data) throw new Error('预览数据不完整。')
          const bytes = atob(part.data)
          for (let j = 0; j < bytes.length; ++j) rgba[start++] = bytes.charCodeAt(j)
          offset += part.data.length
        }
        if (start !== rgba.length) throw new Error('预览尺寸不匹配。')
        frame.width = data.pw
        frame.height = data.ph
        frame.getContext('2d').putImageData(new ImageData(rgba, data.pw, data.ph), 0, 0)
      }
      current = data.id
      frame.hidden = false
      hint.hidden = true
      hasPreview = data.state !== 'saved'
      if(!hasPreview && data.path)savedNotice('照片',data.path)
      status.textContent = data.width + ' × ' + data.height + ' · PNG · ' + (hasPreview ? '保存将使用这一帧的原图' : '已保存 ' + data.path)
      save.textContent = hasPreview ? '保存预览原图' : '再拍一张'
      preview.textContent = '重新取帧'
    } catch (err) {
      if (version === generation) {
        reset()
        status.textContent = (data?.state === 'saved' ? '已保存 ' + data.path + ' · ' : '') + err.message
      }
    } finally {
      if (version === generation) pending(false)
      else release(data?.id)
    }
  }
  game.onclick = () => select(false)
  clean.onclick = () => select(true)
  select(false)
  preview.onclick = () => take(false)
  save.onclick = () => take(true)
  folder.onclick = () => directory(false,'open')
  return { update(id, disabled, label, canPlay, ssaa, snapshot) {
    if (stage !== id || (disabled && !panel.hidden)) reset()
    movie.update(disabled,id,canPlay,ssaa,snapshot)
    panel.hidden = disabled
    el('photo-empty').hidden = !disabled
    const track = el('photo-track')
    if (track.textContent !== label) track.textContent = label
    stage = id
  } }
}
