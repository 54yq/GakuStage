let menuEl = null
let activeSelect = null
let activeTrigger = null
let globalsBound = false

function ensureMenu() {
  if (!menuEl) {
    menuEl = document.createElement('div')
    menuEl.className = 'cselect-menu'
    document.body.appendChild(menuEl)
  }
  if (!globalsBound) {
    globalsBound = true
    document.addEventListener('click', closeCustomSelect)
    window.addEventListener('resize', closeCustomSelect)
    window.addEventListener('scroll', event => {
      if (menuEl && (event.target === menuEl || menuEl.contains(event.target))) return
      closeCustomSelect()
    }, true)
  }
  return menuEl
}

export function closeCustomSelect() {
  if (menuEl) menuEl.classList.remove('open')
  if (activeTrigger) activeTrigger.classList.remove('open')
  activeSelect = null
  activeTrigger = null
}

export function syncCustomSelect(sel) {
  if (!sel || !sel._cselectTrigger) return
  const trigger = sel._cselectTrigger
  trigger.disabled = Boolean(sel.disabled)
  const opt = sel.options[sel.selectedIndex]
  const label = trigger.querySelector('.cselect-label')
  if (label) label.textContent = opt ? opt.textContent : ''
  if (activeSelect === sel && sel.disabled) closeCustomSelect()
}

function openCustomSelect(sel, trigger) {
  if (sel.disabled) return
  if (activeSelect === sel) {
    closeCustomSelect()
    return
  }
  closeCustomSelect()
  const menu = ensureMenu()
  activeSelect = sel
  activeTrigger = trigger
  trigger.classList.add('open')
  menu.replaceChildren()
  Array.from(sel.options).forEach((opt, idx) => {
    const item = document.createElement('button')
    item.type = 'button'
    item.className = idx === sel.selectedIndex ? 'cselect-opt selected' : 'cselect-opt'
    item.disabled = Boolean(opt.disabled)
    if (opt.dataset.badge) {
      const label = document.createElement('span')
      label.textContent = opt.textContent
      const badge = document.createElement('span')
      badge.className = 'cselect-opt-badge'
      badge.textContent = opt.dataset.badge
      item.append(label, badge)
    } else {
      item.textContent = opt.textContent
    }
    item.addEventListener('click', event => {
      event.stopPropagation()
      if (sel.disabled || opt.disabled || sel.options[idx] !== opt) {
        closeCustomSelect()
        return
      }
      sel.selectedIndex = idx
      closeCustomSelect()
      sel.dispatchEvent(new Event('change', { bubbles: true }))
    })
    menu.appendChild(item)
  })
  const rect = trigger.getBoundingClientRect()
  menu.style.minWidth = `${Math.max(rect.width, 150)}px`
  menu.classList.add('open')
  const menuH = menu.offsetHeight
  const spaceBelow = window.innerHeight - rect.bottom
  menu.style.left = `${Math.max(8, Math.min(rect.left, window.innerWidth - menu.offsetWidth - 8))}px`
  menu.style.top = (spaceBelow < menuH + 10 && rect.top > menuH + 10)
    ? `${rect.top - menuH - 4}px`
    : `${rect.bottom + 4}px`
}

export function enhanceSelects(root = document) {
  if (!root) return
  ensureMenu()
  root.querySelectorAll('select').forEach(sel => {
    if (!sel.classList.contains('styled-select-native')) {
      sel.classList.add('styled-select-native')
      const trigger = document.createElement('button')
      trigger.type = 'button'
      trigger.className = 'cselect-trigger'
      trigger.innerHTML = '<span class="cselect-label"></span><svg class="cselect-arrow" viewBox="0 0 12 12" fill="none"><path d="M2.5 4.5L6 8L9.5 4.5" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round"/></svg>'
      sel.insertAdjacentElement('afterend', trigger)
      sel._cselectTrigger = trigger
      trigger.addEventListener('click', event => {
        event.preventDefault()
        event.stopPropagation()
        openCustomSelect(sel, trigger)
      })
      sel.addEventListener('change', () => syncCustomSelect(sel))
    }
    syncCustomSelect(sel)
  })
}
