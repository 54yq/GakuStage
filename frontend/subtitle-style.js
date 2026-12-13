const fonts = [
  ['', '当前内置歌词字体'], ['native', '游戏原版 CampusNormalJp'],
  ['msyh.ttc', '微软雅黑'],
  ['Deng.ttf', '等线'],
  ['simhei.ttf', '黑体'],
  ['simsun.ttc', '宋体'],
  ['simkai.ttf', '楷体'],
  ['simfang.ttf', '仿宋'],
  ['msjh.ttc', '微软正黑体'],
  ['meiryo.ttc', 'Meiryo'],
  ['YuGothR.ttc', '游ゴシック'],
  ['msgothic.ttc', 'MS Gothic'],
  ['msmincho.ttc', 'MS Mincho'],
  ['NotoSansJP-VF.ttf', 'Noto Sans JP'],
  ['NotoSerifJP-VF.ttf', 'Noto Serif JP'],
  ['NotoSansSC-VF.ttf', 'Noto Sans SC'],
  ['NotoSerifSC-VF.ttf', 'Noto Serif SC'],
]
const fields = [
  ['font', '字体', fonts],
  ['size', '字号（像素）', 'number', 8, 160, 1],
  ['x', '水平位置（从左 %）', 'number', 0, 100, 0.5],
  ['y', '垂直位置（从下 %）', 'number', 0, 100, 0.5],
  ['width', '文本宽度（画面 %）', 'number', 10, 100, 1],
  ['characterSpacing', '字间距', 'number', -100, 100, 0.5],
  ['lineSpacing', '行间距', 'number', -100, 100, 0.5],
  ['alignment', '对齐', [['left', '左对齐'], ['center', '居中'], ['right', '右对齐']]],
  ['color', '文字颜色', 'color'],
  ['opacity', '字体不透明度（%）', 'number', 0, 100, 1],
  ['outline', '描边颜色', 'color'],
  ['outlineWidth', '描边粗细（0–1）', 'number', 0, 1, 0.01],
  ['shadowEnabled', '投影', 'checkbox'],
  ['shadowColor', '投影颜色', 'color'],
  ['shadowOpacity', '投影不透明度（%）', 'number', 0, 100, 1],
  ['shadowOffsetX', '投影水平偏移（−1 至 1）', 'number', -1, 1, 0.01],
  ['shadowOffsetY', '投影垂直偏移（−1 至 1）', 'number', -1, 1, 0.5],
  ['shadowDilate', '投影扩张（−1 至 1）', 'number', -1, 1, 0.01],
  ['shadowSoftness', '投影柔化（0–1）', 'number', 0, 1, 0.01],
  ['bold', '粗体', 'checkbox'],
  ['italic', '斜体', 'checkbox'],
]
const defaults = {
  font: '', size: 42, x: 50, y: 7.593, width: 100, alignment: 'center', color: '#ffffff',
  characterSpacing: 0, lineSpacing: 0, opacity: 100, outline: '#000000', outlineWidth: 0, bold: false, italic: false,
  shadowEnabled: true, shadowColor: '#212121', shadowOpacity: 100,
  shadowOffsetX: 0, shadowOffsetY: 0, shadowDilate: 1, shadowSoftness: 1,
}

const sections = [
  ['字体排版', ['font','size','characterSpacing','lineSpacing','bold','italic']],
  ['位置与宽度', ['x','y','width','alignment']],
  ['颜色与描边', ['color','opacity','outline','outlineWidth']],
  ['投影', ['shadowEnabled','shadowColor','shadowOpacity','shadowSoftness','shadowOffsetX','shadowOffsetY','shadowDilate']],
]

function makeLine(form, title, lineDefaults, presetLabel) {
  const group = document.createElement('fieldset')
  group.className = 'stage-subtitle-fields'
  group.setAttribute('aria-label', title)
  const nodes = new Map()
  const controls = fields.map(([name, text, type, min, max, step]) => {
    const field = document.createElement('div')
    field.className = 'lyricField'
    const caption = document.createElement('label')
    caption.textContent = text
    const input = document.createElement(Array.isArray(type) ? 'select' : 'input')
    input.id = 'lyric-' + (title === '原文' ? 'jp-' : 'zh-') + name
    caption.htmlFor = input.id
    field.append(caption)
    if (Array.isArray(type)) {
      for (const [value, option] of type) input.add(new Option(option, value))
      field.append(input)
    } else if (type === 'number') {
      Object.assign(input, { type, min, max, step:'any', required:true })
      const row = document.createElement('div')
      row.className = 'lyricStep'
      const nudge = direction => {
        const current = Number.isFinite(input.valueAsNumber) ? input.valueAsNumber : lineDefaults[name]
        input.value = String(Number(Math.min(max, Math.max(min, current + direction * step)).toFixed(6)))
        input.dispatchEvent(new Event('input', { bubbles:true }))
      }
      input.addEventListener('keydown', event => {
        if (!['ArrowUp','ArrowDown'].includes(event.key)) return
        event.preventDefault()
        nudge(event.key === 'ArrowUp' ? 1 : -1)
      })
      for (const direction of [-1,1]) {
        const button = document.createElement('button')
        button.type = 'button'
        button.textContent = direction < 0 ? '−' : '+'
        button.title = (direction < 0 ? '减少' : '增加') + text + ' ' + step
        button.setAttribute('aria-label', button.title)
        button.onclick = () => nudge(direction)
        row.append(button)
      }
      row.firstChild.after(input)
      field.append(row)
    } else {
      input.type = type
      if (type === 'color') {
        const swatch = document.createElement('label')
        swatch.className = 'lyricColor'
        const code = document.createElement('span')
        swatch.append(input, code)
        input.oninput = () => { code.textContent = input.value.toUpperCase() }
        field.append(swatch)
      } else {
        field.classList.add('lyricSwitch')
        field.append(input)
      }
    }
    nodes.set(name, field)
    return [name, input]
  })
  const panels = sections.map(([label, names], index) => {
    const panel = document.createElement('div')
    panel.className = 'lyricPanel'
    panel.dataset.section = index
    panel.append(...names.map(name => nodes.get(name)))
    group.append(panel)
    return panel
  })
  const preset = document.createElement('button')
  preset.type = 'button'
  preset.className = 'lineReset'
  preset.textContent = title === '原文' ? '恢复原文默认值' : '恢复译文默认值'
  preset.title = presetLabel
  form.append(group)
  return {
    group,
    panels,
    preset,
    load(style) {
      for (const [name, input] of controls) {
        const value = style?.[name] ?? lineDefaults[name]
        if (input.type === 'checkbox') input.checked = value
        else input.value = value
        if (input.type === 'color') input.oninput()
      }
    },
    read() {
      return Object.fromEntries(controls.map(([name, input]) => [name,
        input.type === 'checkbox' ? input.checked :
          input.type === 'number' ? input.valueAsNumber : input.value]))
    },
  }
}

export function initSubtitleStyle(button, request) {
  if (!button) return
  const dialog = document.createElement('dialog')
  dialog.className = 'stage-subtitle-dialog'
  dialog.setAttribute('aria-labelledby', 'stage-subtitle-dialog-title')
  dialog.innerHTML = `
    <div class="card-head">
      <h2 id="stage-subtitle-dialog-title">叠加歌词样式</h2>
      <button class="btn btn-outline btn-sm" type="button" data-close>关闭</button>
    </div>
    <div class="stylePreview"><div class="sample"><div class="lyricsarea"></div><span>实时预览</span></div></div>
    <form class="stage-subtitle-form styleForm">
      <div class="lyricOptions">
        <label class="switch-row muted">
          <span class="switch"><input type="checkbox" name="chineseEnabled"><span class="switch-track"></span></span>
          叠加中文译文
        </label>
        <label class="switch-row"><input type="checkbox" data-keep-overlay>切换舞台时自动叠加</label>
      </div>
    </form>
    <div class="stage-subtitle-actions">
      <span role="status"></span>
      <button class="btn btn-outline btn-sm" type="button" data-reset>撤销更改</button>
      <button class="btn btn-outline btn-sm" type="button" data-defaults>恢复初版</button>
      <button class="btn btn-primary btn-sm" type="button" data-save>保存并应用</button>
    </div>`
  document.body.append(dialog)
  const form = dialog.querySelector('form')
  const status = dialog.querySelector('[role="status"]')
  const save = dialog.querySelector('[data-save]')
  const reset = dialog.querySelector('[data-reset]')
  const restoreDefaults = dialog.querySelector('[data-defaults]')
  const chineseEnabled = form.elements.chineseEnabled
  const keepOverlay = form.querySelector('[data-keep-overlay]')
  const original = makeLine(form, '原文', defaults, '恢复原文初版样式')
  const chinese = makeLine(form, '中文译文', { ...defaults, y: 6, characterSpacing: 2 }, '恢复译文初版样式')

  const switches = form.querySelector('.lyricOptions')
  const tabs = document.createElement('div')
  tabs.className = 'seg languageChoice'
  tabs.innerHTML = '<button type="button">原文</button><button type="button">中文译文</button>'
  switches.prepend(tabs)
  const categories = document.createElement('div')
  categories.className = 'styleCategories'
  categories.setAttribute('role','group')
  categories.setAttribute('aria-label','样式分类')
  form.insertBefore(categories, original.group)
  const languages = [original,chinese]
  function choose(button, active) {
    button.classList.toggle('on', active)
    button.setAttribute('aria-pressed', String(active))
  }
  function section(index) {
    sections.forEach((_,i)=>choose(categories.children[i],i===index))
    for (const line of languages) {
      line.panels.forEach((panel,i)=>{panel.hidden=i!==index})
      line.group.scrollTop=0
    }
  }
  sections.forEach(([text],i)=>{
    const choice=document.createElement('button')
    choice.type='button'
    choice.textContent=text
    choice.onclick=()=>section(i)
    categories.append(choice)
  })
  categories.append(original.preset, chinese.preset)
  function language(index) {
    languages.forEach((line,i)=>{
      line.group.hidden=i!==index
      line.preset.hidden=i!==index
      choose(tabs.children[i], i===index)
      line.group.scrollTop=0
    })
  }
  Array.from(tabs.children).forEach((button,i)=>{button.onclick=()=>language(i)})
  function syncTranslation() {
    chinese.group.disabled = !chineseEnabled.checked
    tabs.children[1].disabled = !chineseEnabled.checked
    if (!chineseEnabled.checked) language(0)
  }
  function validate(report) {
    const invalid = form.querySelector('input:invalid')
    if (!invalid) return true
    if (report) {
      language(chinese.group.contains(invalid) ? 1 : 0)
      section(Number(invalid.closest('.lyricPanel').dataset.section))
      invalid.reportValidity()
    }
    return false
  }
  language(0)
  section(0)
  const box=dialog.querySelector('.sample .lyricsarea')
  function paint(){
    if(!dialog.open||!box.clientWidth)return
    const jp=document.getElementById('stage-subtitle-jp')
    const zh=document.getElementById('stage-subtitle-zh')
    box.replaceChildren()
    ;[original.read(),chinese.read()].forEach((s,i)=>{
      if(i&&!chineseEnabled.checked)return
      const text=document.createElement('div')
      text.textContent=i?(!zh.hidden&&zh.textContent||'中文译文示例'):(jp.textContent&&jp.textContent!=='…'?jp.textContent:'歌詞のプレビュー')
   const face=fonts.find(f=>f[0]===s.font)?.[1]
   const factor=Math.max(.29,Math.min(box.clientWidth/1300,box.clientHeight/480))
   Object.assign(text.style,{fontFamily:s.font&&s.font!=='native'?'"'+face+'",sans-serif':'inherit',fontSize:s.size*factor+'px',letterSpacing:s.characterSpacing*factor+'px',lineHeight:Math.max(1,s.size*1.35+s.lineSpacing)*factor+'px',textAlign:s.alignment,color:s.color,opacity:s.opacity/100,fontWeight:s.bold?'bold':'normal',fontStyle:s.italic?'italic':'normal',webkitTextStroke:(s.outlineWidth*3)+'px '+s.outline,paintOrder:'stroke fill',textShadow:s.shadowEnabled?[s.shadowOffsetX*7+'px',s.shadowOffsetY*7+'px',s.shadowSoftness*6+'px',s.shadowColor+Math.round(s.shadowOpacity*2.55).toString(16).padStart(2,'0')].join(' '):'none'})
   Object.assign(text.style,{position:'absolute',left:s.x+'%',bottom:s.y+'%',width:s.width+'%',transform:'translateX(-50%)',filter:s.shadowEnabled?'drop-shadow(0 0 '+(s.shadowDilate+1)+'px '+s.shadowColor+')':''})
   box.append(text)
    })
    const [top,bottom]=box.children
    if(bottom){
      const a=top.getBoundingClientRect(),b=bottom.getBoundingClientRect()
      if(a.bottom>b.top && a.top<b.bottom && a.left<b.right && a.right>b.left)
        top.style.translate='0 '+(b.top-a.bottom-3)+'px'
    }
  }
  new ResizeObserver(paint).observe(box)
  const lines=new MutationObserver(paint)
  dialog.addEventListener('close',()=>lines.disconnect())
  function load(style) {
    chineseEnabled.checked = style.chineseEnabled ?? true
    keepOverlay.checked = style.keepOverlay === true
    original.load(style.original)
    chinese.load(style.chinese)
    syncTranslation()
    paint()
  }

  function wait(busy) {
    form.inert = busy
    save.disabled = reset.disabled = restoreDefaults.disabled = busy
  }

  let savedStyle = {}
  let generation = 0
  let pending = Promise.resolve()
  let timer
  let previewed = false
  const read = () => JSON.stringify({
    chineseEnabled: chineseEnabled.checked,
    keepOverlay: keepOverlay.checked,
    original: original.read(),
    chinese: chinese.read(),
  })
  const queue = (method, params) => {
    const next = pending.then(() => request(method, params))
    pending = next.catch(() => {})
    return next
  }
  const preview = () => {
    paint()
    clearTimeout(timer)
    if (!validate(false)) return
    const current = generation
    timer = setTimeout(() => {
      previewed = true
      queue('stage.subtitleStyle.preview', { style: read() }).catch(error => {
        if (dialog.open && current === generation) status.textContent = error.message
      })
    }, 70)
  }
  dialog.addEventListener('close', () => {
    ++generation
    clearTimeout(timer)
    if (previewed) void queue('stage.subtitleStyle.cancel').catch(() => {})
    previewed = false
  })
  button.addEventListener('click', async () => {
    if (dialog.open) return
    language(0)
    section(0)
    dialog.showModal()
    lines.observe(document.getElementById('stage-subtitle-text'),{subtree:true,childList:true})
    const current = ++generation
    status.textContent = '正在读取样式…'
    wait(true)
    try {
      const style = await queue('stage.subtitleStyle.get')
      if (!dialog.open || current !== generation) return
      savedStyle = style
      load(savedStyle)
      status.textContent = ''
      wait(false)
    } catch (error) {
      if (current === generation) status.textContent = error.message
    }
  })
  chineseEnabled.addEventListener('change', syncTranslation)
  keepOverlay.addEventListener('click', async () => {
    const enabled = keepOverlay.checked
    const current = generation
    const previous = savedStyle.keepOverlay === true
    const nextStyle = { ...savedStyle, keepOverlay: enabled }

    clearTimeout(timer)
    wait(true)
    try {
      await queue('stage.subtitleStyle.save', { style: JSON.stringify(nextStyle) })
      savedStyle = nextStyle
      if (dialog.open && current === generation) {
        if (previewed) await queue('stage.subtitleStyle.preview', { style: read() })
        status.textContent = enabled ? '已开启常驻叠加歌词。' : '已关闭常驻叠加歌词。'
      }
    } catch (error) {
      if (dialog.open && current === generation) {
        keepOverlay.checked = savedStyle === nextStyle ? enabled : previous
        status.textContent = error.message
      }
    } finally {
      if (dialog.open && current === generation) wait(false)
    }
  })
  form.addEventListener('input', e=>{if(e.target!==keepOverlay)preview()})
  dialog.querySelector('[data-close]').addEventListener('click', () => dialog.close())
  original.preset.addEventListener('click', () => {
    original.load({})
    preview()
    status.textContent = '正在预览原文初版样式。'
  })
  chinese.preset.addEventListener('click', () => {
    chinese.load({})
    preview()
    status.textContent = '正在预览译文初版样式。'
  })
  reset.addEventListener('click', () => {
    load(savedStyle)
    preview()
    status.textContent = '已恢复到上次保存的样式。'
  })
  restoreDefaults.addEventListener('click', () => {
    load({ keepOverlay: keepOverlay.checked })
    preview()
    status.textContent = '正在预览初版样式。'
  })
  form.addEventListener('submit', event => event.preventDefault())
  save.addEventListener('click', async () => {
    if (!validate(true)) return
    const current = generation
    clearTimeout(timer)
    const style = read()
    wait(true)
    try {
      await queue('stage.subtitleStyle.save', { style })
      savedStyle = JSON.parse(style)
      if (current === generation) status.textContent = '已保存并应用。'
    } catch (error) {
      if (current === generation) status.textContent = error.message
    } finally {
      if (current === generation) wait(false)
    }
  })
}
