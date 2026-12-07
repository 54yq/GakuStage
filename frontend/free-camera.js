export function attachFreeCamera(request) {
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
    button.textContent = waiting ? '取消开启自由视角' : enabled ? '关闭自由视角' : '开启自由视角'
    button.disabled = !state?.available || queued || !(state.canEnable || enabled || waiting)
    button.setAttribute('aria-pressed', String(enabled))
    const status = error || (!state ? '正在连接相机' :
      !state.available ? state.message :
      queued ? '正在切换自由视角…' :
      waiting ? state.message :
      !state.canEnable && !enabled ? '当前场景的相机组件尚未就绪' :
      !enabled && state.message !== '自由视角未启用' && state.message !== '自由视角已关闭' ? state.message : '')
    notice.textContent = status
    notice.hidden = !status
    button.title = enabled ? shortcuts : status || '用键盘自行控制摄影视角'
  }

  async function refresh() {
    if (reading || submitting) return
    reading = true
    const before = revision
    try {
      const current = await request('stage.camera.status')
      if (before === revision) {
        if (state?.enabled !== current.enabled || state?.handoffPending !== current.handoffPending) error = ''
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
