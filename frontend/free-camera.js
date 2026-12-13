export function attachFreeCamera(request, onConnecting) {
  const button = document.getElementById('camera-toggle')
  const notice = document.getElementById('camera-status')
  const shortcuts = '回到游戏后用 WASD 移动，方向键转向，空格 / Ctrl 升降，Q / E 调整视野，F 切换模式。'
  if (!request) {
    button.title = '请在 GakuLoader 中打开面板。'
    return
  }

  let state
  let reading = false
  let submitting = false
  let error = ''
  let revision = 0

  function render() {
    const enabled = Boolean(state?.enabled)
    const waiting = Boolean(state?.handoffPending)
    const queued = Boolean(state?.commandQueued) || submitting
    button.setAttribute('aria-busy', String(queued || waiting))
    button.disabled = !state?.available || queued || !(state.canEnable || enabled || waiting)
    button.textContent = enabled || waiting ? '关闭自由视角' : '启用自由视角'
    button.setAttribute('aria-pressed', String(enabled || waiting))
    const connecting = !error && (!state || waiting || queued)
    onConnecting?.(connecting)
    const status = error || (connecting ? '' :
      enabled ? '自由视角已开启 · '+shortcuts : !state.available ? state.message :
      !state.canEnable && !enabled ? '当前场景的相机组件尚未就绪' :
      !enabled && state.message !== '自由视角未启用' && state.message !== '自由视角已关闭' ? state.message : '')
    notice.textContent = status
    notice.hidden = !status
    button.title = connecting ? (waiting && !queued ? '正在对接相机，点击取消' : '正在对接相机') :
      enabled ? '点击退出自由视角。' + shortcuts : status || '点击开启自由视角'
  }

  async function refresh() {
    if (reading || submitting) return
    reading = true
    const before = revision
    try {
      const current = await request('stage.camera.status')
      if (before === revision) {
        if (!state || state.enabled !== current.enabled || state.handoffPending !== current.handoffPending) error = ''
        state = current
        render()
      }
    } catch (failure) {
      if (before === revision) {
        state = null
        error = failure.message
        render()
      }
    } finally {
      reading = false
    }
  }

  button.addEventListener('click', async () => {
    if (button.disabled) return
    const enabled = !state.enabled && !state.handoffPending
    ++revision
    submitting = true
    error = ''
    render()
    try {
      state = await request('stage.camera.setEnabled', { enabled })
    } catch (failure) {
      error = failure.message
    } finally {
      submitting = false
      render()
      void refresh()
    }
  })

  render()
  void refresh()
  window.setInterval(refresh, 500)
}
