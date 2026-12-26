// The host reports the final display size relative to the imported model.
// Manual input uses the same units. Only the automatic button sends zero.
export function createModelScale(host, command) {
  const row = document.createElement('div')
  row.className = 'modelScale'
  row.hidden = true
  host.append(row)
  let current

  function bind(stage, slot, actor) {
    const label = document.createElement('label')
    label.htmlFor = 'performance-model-scale'
    const mode = document.createElement('span')
    mode.className = 'pill'
    label.append('模型大小', mode)

    const values = document.createElement('div')
    values.className = 'scaleValue'
    const range = document.createElement('input')
    range.type = 'range'
    range.id = label.htmlFor
    const number = document.createElement('input')
    number.type = 'number'
    number.id = 'performance-model-scale-percent'
    for (const input of [range, number]) {
      input.step = '0.01'
      input.setAttribute('aria-label', '模型大小（%）')
    }
    values.append(range, number, '%')

    const actions = document.createElement('div')
    actions.className = 'scaleActions'
    const original = document.createElement('button')
    const automatic = document.createElement('button')
    for (const button of [original, automatic]) {
      button.type = 'button'
      button.className = 'btn btn-outline btn-sm'
    }
    original.textContent = '原始 100%'
    automatic.textContent = '自动适配'
    actions.append(original, automatic)
    row.replaceChildren(label, values, actions)

    let state, timer, dragging = false, disposed = false
    function show(percent, manual) {
      const value = String(Number(percent.toFixed(2)))
      range.value = number.value = value
      range.setAttribute('aria-valuetext', value + '%')
      mode.textContent = manual ? '手动' : '自动'
    }
    function commit(value) {
      if (disposed) return
      clearTimeout(timer)
      timer = undefined
      dragging = false
      if (value !== 0) show(value, true)
      command('stage.performance.set', { target: 'modelScale', slot, actor, value })
    }
    range.oninput = () => {
      dragging = true
      show(range.valueAsNumber, true)
      // Coalesce into the latest position and flush immediately on release.
      timer ??= setTimeout(() => {
        timer = undefined
        if (!disposed) command('stage.performance.set',
          { target: 'modelScale', slot, actor, value: range.valueAsNumber })
      }, 50)
    }
    range.onchange = () => commit(range.valueAsNumber)
    range.onblur = () => { if (dragging) commit(range.valueAsNumber) }
    number.onchange = () => {
      if (number.validity.valid && Number.isFinite(number.valueAsNumber) && number.valueAsNumber > 0)
        commit(number.valueAsNumber)
      else show(state.percent, state.manual)
    }
    number.onkeydown = event => {
      if (event.key === 'Escape') show(state.percent, state.manual)
      if (event.key === 'Escape' || event.key === 'Enter') number.blur()
    }
    original.onclick = () => commit(100)
    automatic.onclick = () => commit(0)
    return {
      stage, slot, actor,
      dispose() { disposed = true; clearTimeout(timer) },
      update(next) {
        state = next
        // Native bounds use the unrounded model ratio. Anchor HTML steps to
        // whole hundredths so that e.g. 100.00 stays valid above 26.06693.
        const min = Math.ceil(next.min * 100) / 100
        const max = Math.floor(next.max * 100) / 100
        range.min = number.min = String(min)
        range.max = number.max = String(max)
        if (!dragging && document.activeElement !== number) show(next.percent, next.manual)
      }
    }
  }

  return (snapshot, slot, changing) => {
    const stage = snapshot?.activeStageId
    const actor = snapshot?.presetCast?.[slot]
    const scale = snapshot?.actorFineTuning?.[slot]?.modelScale
    const available = !changing && stage && actor && scale?.actor === actor &&
      Number.isFinite(scale.percent) && scale.percent > 0 && Number.isFinite(scale.min) &&
      Number.isFinite(scale.max) && scale.min > 0 && scale.max > scale.min
    if (current && (!available || current.stage !== stage || current.slot !== slot || current.actor !== actor)) {
      // Detached controls and queued drags must never carry over to a new binding.
      current.dispose()
      current = undefined
      row.replaceChildren()
    }
    row.hidden = !available
    if (available) {
      current ??= bind(stage, slot, actor)
      current.update(scale)
    }
  }
}
