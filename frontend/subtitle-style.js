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
  ['x', '水平位置（从左 %）', 'number', 0, 100, 0.001],
  ['y', '垂直位置（从下 %）', 'number', 0, 100, 0.5],
  ['width', '文本宽度（画面 %）', 'number', 10, 100, 0.001],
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

function makeLine(form, title, lineDefaults, presetLabel) {
  const group = document.createElement('fieldset')
  group.className = 'stage-subtitle-fields'
  const legend = document.createElement('legend')
  legend.textContent = title
  group.append(legend)
  const controls = fields.map(([name, text, type, min, max, step]) => {
    const label = document.createElement('label')
    const caption = document.createElement('span')
    caption.textContent = text
    let input
    if (Array.isArray(type)) {
      input = document.createElement('select')
      for (const [value, option] of type) input.add(new Option(option, value))
    } else {
      input = document.createElement('input')
      input.type = type
      if (type === 'number') Object.assign(input, { min, max, step, required: true })
    }
    label.append(caption, input)
    if (name === 'y' || name === 'shadowOffsetY') {
      const position = document.createElement('div')
      position.className = 'stage-subtitle-position'
      input.step = 'any'
      const nudge = direction => {
        const current = Number.isFinite(input.valueAsNumber) ? input.valueAsNumber : lineDefaults[name]
        input.value = Number(Math.min(max, Math.max(min, current + direction * step)).toFixed(6))
        input.dispatchEvent(new Event('input', { bubbles: true }))
      }
      input.addEventListener('keydown', event => {
        if (event.key !== 'ArrowUp' && event.key !== 'ArrowDown') return
        event.preventDefault()
        nudge(event.key === 'ArrowUp' ? 1 : -1)
      })
      position.append(label)
      for (const [direction, symbol, action] of [[-1, '−', '下移'], [1, '+', '上移']]) {
        const button = document.createElement('button')
        button.type = 'button'
        button.className = 'btn btn-outline btn-sm'
        button.textContent = symbol
        button.setAttribute('aria-label', `${action}${title}${text} ${step}${name === 'y' ? ' 个百分点' : ''}`)
        button.addEventListener('click', () => nudge(direction))
        position.append(button)
      }
      group.append(position)
    } else {
      group.append(label)
    }
    return [name, input]
  })
  const preset = document.createElement('button')
  preset.type = 'button'
  preset.className = 'btn btn-outline btn-sm'
  preset.textContent = presetLabel
  group.append(preset)
  form.append(group)
  return {
    group,
    preset,
    load(style) {
      for (const [name, input] of controls) {
        const value = style?.[name] ?? lineDefaults[name]
        if (input.type === 'checkbox') input.checked = value
        else input.value = value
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
      <h2 id="stage-subtitle-dialog-title">设置歌词</h2>
      <button class="btn btn-outline btn-sm" type="button" data-close>关闭</button>
    </div>
    <form class="stage-subtitle-form">
      <div class="stage-subtitle-toggles">
        <label class="switch-row muted">
          <span class="switch"><input type="checkbox" name="chineseEnabled"><span class="switch-track"></span></span>
          叠加中文译文
        </label>
        <button class="btn btn-outline btn-sm" type="button" data-keep-overlay aria-pressed="false">常驻叠加歌词</button>
      </div>
    </form>
    <div class="stage-subtitle-actions">
      <span role="status"></span>
      <button class="btn btn-outline btn-sm" type="button" data-reset>重置</button>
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

  function load(style) {
    chineseEnabled.checked = style.chineseEnabled ?? true
    keepOverlay.setAttribute('aria-pressed', String(style.keepOverlay === true))
    original.load(style.original)
    chinese.load(style.chinese)
    chinese.group.disabled = !chineseEnabled.checked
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
    keepOverlay: keepOverlay.getAttribute('aria-pressed') === 'true',
    original: original.read(),
    chinese: chinese.read(),
  })
  const queue = (method, params) => {
    const next = pending.then(() => request(method, params))
    pending = next.catch(() => {})
    return next
  }
  const preview = () => {
    clearTimeout(timer)
    if (!form.checkValidity()) return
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
    dialog.showModal()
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
  chineseEnabled.addEventListener('change', () => { chinese.group.disabled = !chineseEnabled.checked })
  keepOverlay.addEventListener('click', async () => {
    const enabled = keepOverlay.getAttribute('aria-pressed') !== 'true'
    const current = generation
    const previous = savedStyle.keepOverlay === true
    const nextStyle = { ...savedStyle, keepOverlay: enabled }
    keepOverlay.setAttribute('aria-pressed', String(enabled))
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
        keepOverlay.setAttribute('aria-pressed', String(savedStyle === nextStyle ? enabled : previous))
        status.textContent = error.message
      }
    } finally {
      if (dialog.open && current === generation) wait(false)
    }
  })
  form.addEventListener('input', preview)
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
    load({ keepOverlay: keepOverlay.getAttribute('aria-pressed') === 'true' })
    preview()
    status.textContent = '正在预览初版样式。'
  })
  form.addEventListener('submit', event => event.preventDefault())
  save.addEventListener('click', async () => {
    if (!form.reportValidity()) return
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
